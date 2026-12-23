#include "army_formation_march.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "../core/component_combat.h"
#include "../core/component_commander.h"
#include "../core/component_core.h"
#include "../core/component_gameplay.h"
#include "../core/world.h"
#include "../systems/building_collision_registry.h"
#include "../systems/navigation/nav_grid.h"
#include "../systems/navigation/pathfinding.h"
#include "../systems/navigation/route_corridor_planner.h"
#include "../util/planar_math.h"
#include "army_formation_manoeuvre.h"
#include "army_formation_planner.h"
#include "army_formation_tuning.h"
#include "formation_frame.h"

namespace Game::Formation::March {

namespace {

using Game::Systems::NavGrid;
using Game::Systems::Pathfinding;

constexpr int k_snap_radius = 16;

// With this share of the army fighting, the shape goes where the fight goes.
constexpr float k_engaged_share = 0.34F;

// Troops steer for where their place will be this much later.
constexpr float k_lead_seconds = 1.0F;

// A troop with more than a shuffle to go over its next few seconds turns and
// walks there face first, unless that is close to its front anyway; it faces
// the front again once it is nearly in its place. Its own body facing says
// which of the two it is doing, so a troop at either edge does not twitch
// between them. The sweep of a wheel does not count: a troop in its place
// keeps the front of the army.
constexpr float k_horizon_seconds = 3.0F;
constexpr float k_turn_to_walk_metres = 2.5F;
constexpr float k_face_front_metres = 1.0F;
constexpr float k_turn_to_walk_degrees = 30.0F;
constexpr float k_keep_walking_degrees = 15.0F;

constexpr float k_least_pace = 0.05F;

struct Marcher {
  const FormationSlot* slot{nullptr};
  QVector3D offset;
  QVector3D position;
  float yaw{0.0F};
  float walking_speed{0.0F};
  float speed{0.0F};
  bool fighting{false};
  bool free{false};
  // Its place lies over a wall from the rest of the army.
  bool cut_off{false};
};

auto flat_length(const QVector3D& v) -> float {
  return std::hypot(v.x(), v.z());
}

auto is_fighting(Engine::Core::World& world, EntityID troop) -> bool {
  const auto* target = world.try_get<Engine::Core::AttackTargetComponent>(troop);
  const auto* attack = world.try_get<Engine::Core::AttackComponent>(troop);
  return (target != nullptr && target->target_id != 0U) ||
         (attack != nullptr && attack->in_melee_lock);
}

// Building, holding, guarding, led by the player's own hand or sent elsewhere.
auto has_other_duty(Engine::Core::World& world, EntityID troop) -> bool {
  const auto* builder = world.try_get<Engine::Core::BuilderProductionComponent>(troop);
  const auto* hold = world.try_get<Engine::Core::HoldModeComponent>(troop);
  const auto* guard = world.try_get<Engine::Core::GuardModeComponent>(troop);
  const auto* commander = world.try_get<Engine::Core::CommanderComponent>(troop);
  const auto* movement = world.try_get<Engine::Core::MovementComponent>(troop);
  return (builder != nullptr &&
          (builder->has_construction_site || builder->in_progress)) ||
         (hold != nullptr && hold->active) || (guard != nullptr && guard->active) ||
         (commander != nullptr && commander->fpv_controlled) ||
         (movement != nullptr && movement->get_has_target() &&
          !movement->get_following_formation_slot());
}

// A place over water or inside a house is taken up on the nearest ground.
auto on_ground(const QVector3D& place) -> QVector3D {
  return NavGrid::get_pathfinder() == nullptr ||
                 NavGrid::is_world_position_walkable(place)
             ? place
             : NavGrid::snap_to_walkable_ground(place, k_snap_radius);
}

// Once an army has gone through a gate, half of its places are still outside. In
// the gateway itself it is on both sides of the wall.
auto is_cut_off(const ArmyFormation& formation, const QVector3D& offset) -> bool {
  auto const& anchor = formation.anchor;
  auto const place = Frame{anchor, formation.facing}.place(offset);
  auto const& walls = Pathfinding::building_collisions();
  return !formation.route.empty() &&
         !walls.point_in_navigation_passage(anchor.x(), anchor.z()) &&
         walls.segment_crosses_wall(anchor.x(), anchor.z(), place.x(), place.z());
}

auto marchers_of(Engine::Core::World& world,
                 const ArmyFormation& formation) -> std::vector<Marcher> {
  auto const manoeuvres = Manoeuvre::slot_manoeuvres(formation);
  std::vector<Marcher> marchers;
  for (std::size_t i = 0; i < formation.slot_list.size(); ++i) {
    const auto& slot = formation.slot_list[i];
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(slot.occupant);
    const auto* transform =
        world.try_get<Engine::Core::TransformComponent>(slot.occupant);
    if (unit == nullptr || transform == nullptr || unit->health <= 0 ||
        unit->speed <= 0.0F) {
      continue;
    }
    const auto* stamina = world.try_get<Engine::Core::StaminaComponent>(slot.occupant);
    bool const running = stamina != nullptr && stamina->is_running;
    bool const fighting = is_fighting(world, slot.occupant);
    QVector3D const offset = slot.local_offset + manoeuvres[i].offset;
    marchers.push_back(
        {.slot = &slot,
         .offset = offset,
         .position = {transform->position.x, 0.0F, transform->position.z},
         .yaw = transform->rotation.y,
         .walking_speed = unit->speed,
         .speed =
             unit->speed *
             (running ? Engine::Core::StaminaComponent::k_run_speed_multiplier : 1.0F),
         .fighting = fighting,
         .free = !fighting && !has_other_duty(world, slot.occupant),
         .cut_off = is_cut_off(formation, offset)});
  }
  return marchers;
}

auto is_engaged(const std::vector<Marcher>& marchers) -> bool {
  auto const fighting = std::ranges::count_if(marchers, &Marcher::fighting);
  return static_cast<float>(fighting) >=
         std::max(1.0F, static_cast<float>(marchers.size()) * k_engaged_share);
}

auto target_in(const Course& course,
               const Marcher& marcher,
               const QVector3D& heading) -> QVector3D {
  // Whoever is cut off goes ahead to the goal and joins the others on the way.
  if (marcher.cut_off && !course.route.empty()) {
    return course.route.back();
  }
  return on_ground(waiting_place(on_ground(course.frame.place(marcher.offset)),
                                 marcher.position,
                                 heading,
                                 waiting_room(course)));
}

auto course_of(const ArmyFormation& formation) -> Course {
  return {.frame = {formation.anchor, formation.facing},
          .route = formation.route,
          .goal_facing = formation.goal_facing};
}

auto motion_of(const Course& course, const std::vector<Marcher>& marchers) -> Motion {
  auto const motion = route_ahead(course.frame.anchor, course.route);
  Readiness readiness{.slowest = std::numeric_limits<float>::max(),
                      .turn_left = Game::Systems::signed_yaw_delta(course.frame.facing,
                                                                   course.goal_facing)};
  bool anyone = false;
  for (const auto& marcher : marchers) {
    if (!marcher.free || !marcher.slot->is_placeable()) {
      continue;
    }
    anyone = true;
    // Nobody waits for those who go ahead on their own.
    auto const place =
        marcher.cut_off ? marcher.position : target_in(course, marcher, motion.heading);
    readiness.slowest = std::min(readiness.slowest, marcher.speed);
    readiness.worst_lag =
        std::max(readiness.worst_lag, flat_length(place - marcher.position));
    readiness.seconds_per_radian = std::max(
        readiness.seconds_per_radian, flat_length(marcher.offset) / marcher.speed);
  }
  return anyone && !is_engaged(marchers) ? with_pace(motion, readiness) : Motion{};
}

auto facing_on_the_way(const QVector3D& way, float front, float body) -> float {
  using Game::Systems::signed_yaw_delta;
  float const walking = Game::Systems::yaw_degrees_from_direction(way.x(), way.z());
  bool const walks_face_first =
      std::abs(signed_yaw_delta(body, walking)) < k_turn_to_walk_degrees &&
      std::abs(signed_yaw_delta(body, front)) > k_turn_to_walk_degrees * 0.5F;
  float const far_enough =
      walks_face_first ? k_face_front_metres : k_turn_to_walk_metres;
  float const off_front =
      walks_face_first ? k_keep_walking_degrees : k_turn_to_walk_degrees;
  bool const turns = flat_length(way) > far_enough &&
                     std::abs(signed_yaw_delta(front, walking)) > off_front;
  return turns ? walking : front;
}

// The whole army goes where its widest and heaviest troop can go.
auto traveller_of(Engine::Core::World& world,
                  const std::vector<EntityID>& members) -> Game::Systems::Traveller {
  Game::Systems::Traveller army;
  for (auto const member : members) {
    if (const auto* unit = world.try_get<Engine::Core::UnitComponent>(member)) {
      army.doors_of = unit->owner_id;
    }
    if (const auto* movement = world.try_get<Engine::Core::MovementComponent>(member)) {
      army.clearance = std::max(army.clearance, movement->get_navigation_clearance());
      army.passability = movement->get_can_enter_forest()
                             ? army.passability
                             : Pathfinding::Passability::Heavy;
    }
  }
  army.clearance = Pathfinding::routing_clearance(army.clearance);
  return army;
}

auto plan_route(Engine::Core::World& world,
                const std::vector<EntityID>& members,
                const QVector3D& start,
                const QVector3D& destination) -> std::vector<QVector3D> {
  auto* ground = NavGrid::get_pathfinder();
  auto const army = traveller_of(world, members);
  if (ground == nullptr || ground->is_world_segment_walkable(
                               start, destination, army.passability, army.clearance)) {
    return {destination};
  }
  auto const corridor = Game::Systems::RouteCorridorPlanner::plan(
      *ground, on_ground(start), on_ground(destination), army);
  return corridor.reachable() ? corridor.centerline
                              : std::vector<QVector3D>{destination};
}

} // namespace

auto assemble(ArmyFormationPlan& plan,
              const std::vector<ArmyFormationMember>& troops,
              std::optional<float> facing_now,
              bool keep_order) -> Frame {
  MusterRequest request{
      .goal_facing = plan.facing, .facing_now = facing_now, .keep_order = keep_order};
  std::vector<EntityID> occupants;
  for (const auto& slot : plan.slot_list) {
    auto const troop =
        std::ranges::find(troops, slot.occupant, &ArmyFormationMember::entity_id);
    bool const known = troop != troops.end();
    occupants.push_back(slot.occupant);
    request.offsets.push_back(slot.local_offset);
    request.troops.push_back(known ? troop->current_position : slot.world_position);
    request.kinds.push_back(known ? ArmyFormationPlanner::kind_of(*troop) : 0U);
  }
  auto const mustered = muster(request);
  for (std::size_t i = 0; i < occupants.size(); ++i) {
    plan.slot_list[mustered.place_of[i]].occupant = occupants[i];
  }
  return {
      QVector3D(mustered.frame.anchor.x(), plan.anchor.y(), mustered.frame.anchor.z()),
      mustered.frame.facing};
}

auto is_arriving(const ArmyFormation& formation) -> bool {
  return route_ahead(formation.anchor, formation.route).remaining <=
         Tuning::arrival_metres(formation.members.size());
}

void set_out(Engine::Core::World& world,
             ArmyFormation& formation,
             const Frame& start,
             std::vector<QVector3D> via) {
  auto const last_leg = plan_route(world,
                                   formation.members,
                                   via.empty() ? start.anchor : via.back(),
                                   formation.anchor);
  via.insert(via.end(), last_leg.begin(), last_leg.end());
  formation.route = std::move(via);
  formation.goal_facing = formation.facing;
  formation.anchor = start.anchor;
  formation.facing = start.facing;
  formation.seat();
}

void advance(Engine::Core::World& world, ArmyFormation& formation, float delta_time) {
  auto const marchers = marchers_of(world, formation);
  auto const now = course_of(formation);
  auto next = after(now, motion_of(now, marchers), delta_time);
  if (is_engaged(marchers) && !is_battle_order_intent(formation.intent)) {
    std::vector<QVector3D> troops;
    std::vector<QVector3D> offsets;
    for (const auto& marcher : marchers) {
      troops.push_back(marcher.position);
      offsets.push_back(marcher.offset);
    }
    next.frame = frame_under(troops, offsets, formation.facing);
  }
  formation.anchor = next.frame.anchor;
  formation.facing = next.frame.facing;
  formation.route = std::move(next.route);
  formation.seat();
}

auto steps(Engine::Core::World& world,
           const ArmyFormation& formation) -> std::vector<Step> {
  auto const marchers = marchers_of(world, formation);
  auto const now = course_of(formation);
  auto const motion = motion_of(now, marchers);
  auto const ahead = after(now, motion, k_lead_seconds);
  auto further = after(now, motion, k_horizon_seconds);
  further.frame.facing = formation.facing;

  std::vector<Step> result;
  for (const auto& marcher : marchers) {
    if (!marcher.free) {
      continue;
    }
    auto const target = target_in(ahead, marcher, motion.heading);
    QVector3D const way = target - marcher.position;
    // Where it will really walk, waiting for the army to come up included:
    // a troop ahead of its place only steps aside into its file.
    QVector3D const coming =
        target_in(further, marcher, motion.heading) - marcher.position;
    float const wanted = flat_length(way) / k_lead_seconds;
    result.push_back({.troop = marcher.slot->occupant,
                      .target = target,
                      .facing = facing_on_the_way(
                          coming,
                          marcher.slot->facing + ahead.frame.facing - formation.facing,
                          marcher.yaw),
                      .pace = std::max(k_least_pace,
                                       marcher.walking_speed *
                                           std::min(1.0F, wanted / marcher.speed)),
                      .distance = flat_length(way)});
  }
  return result;
}

} // namespace Game::Formation::March
