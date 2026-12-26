#include "command_service.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "../navigation/wall_walk_orders.h"
#include "core/component_gameplay.h"
#include "core/world.h"
#include "formation/army_formation_march.h"
#include "formation/army_formation_planner.h"
#include "formation/army_formation_service.h"
#include "game_config.h"
#include "map/terrain_service.h"
#include "movement_orders_targets.h"
#include "movement_system.h"
#include "systems/building_collision_registry.h"
#include "systems/combat_rules.h"
#include "systems/formation_combat_geometry.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "units/spawn_type.h"
#include "units/troop_config.h"

namespace Game::Systems {

namespace {

using Engine::Core::EntityID;
using Engine::Core::MovementComponent;
using Engine::Core::TransformComponent;
using Engine::Core::World;
using Game::Formation::ArmyFormationMember;
using Game::Formation::ArmyFormationPlan;
using Game::Formation::ArmyFormationPlanner;
using Game::Formation::ArmyFormationRequest;

constexpr int k_nearest_ground_cells = 8;
constexpr int k_nearest_reachable_cells = 128;

auto stands_at(const TransformComponent& transform) -> QVector3D {
  return {transform.position.x, 0.0F, transform.position.z};
}

auto flies(const World& world, EntityID troop) -> bool {
  auto const* unit = world.try_get<Engine::Core::UnitComponent>(troop);
  return unit != nullptr && Game::Units::is_flying(unit->spawn_type);
}

// What ground one troop can get to.
class Reach {
public:
  Reach(World& world, EntityID troop) {
    auto const* transform = world.try_get<TransformComponent>(troop);
    m_here = transform != nullptr ? std::optional(stands_at(*transform)) : std::nullopt;
    if (auto const* movement = world.try_get<MovementComponent>(troop)) {
      m_passability = MovementTargeting::passability_for(*movement);
    }
  }

  [[nodiscard]] auto here() const -> const std::optional<QVector3D>& { return m_here; }

  [[nodiscard]] auto includes(const QVector3D& place) const -> bool {
    auto* grid = NavGrid::get_pathfinder();
    if (grid == nullptr || !m_here) {
      return m_here.has_value();
    }
    auto const target = grid->world_to_grid(place.x(), place.z());
    return grid->can_reach(start_on(*grid), target, m_passability) ||
           grid->find_escape_point(
               grid->world_to_grid(m_here->x(), m_here->z()), target, m_passability);
  }

  // The ground nearest to a place it cannot get to.
  [[nodiscard]] auto
  nearest_to(const QVector3D& place) const -> std::optional<QVector3D> {
    auto* grid = NavGrid::get_pathfinder();
    auto const cell = grid != nullptr && m_here
                          ? grid->find_nearest_connected_point(
                                grid->world_to_grid(place.x(), place.z()),
                                start_on(*grid),
                                k_nearest_reachable_cells,
                                m_passability)
                          : std::nullopt;
    return cell ? std::optional(grid->grid_to_world(*cell)) : std::nullopt;
  }

private:
  [[nodiscard]] auto start_on(const Pathfinding& grid) const -> Point {
    return Pathfinding::find_nearest_walkable_point(
        grid.world_to_grid(m_here->x(), m_here->z()),
        k_nearest_ground_cells,
        grid,
        m_passability);
  }

  std::optional<QVector3D> m_here;
  Pathfinding::Passability m_passability{Pathfinding::Passability::Light};
};

// The spot itself, or the ground nearest to it that the company can get to.
auto spot_in_reach(World& world,
                   const std::vector<EntityID>& company,
                   const QVector3D& target) -> QVector3D {
  QVector3D const spot =
      NavGrid::is_world_position_walkable(target)
          ? target
          : NavGrid::snap_to_walkable_ground(target, k_nearest_ground_cells);
  bool const reached = std::ranges::any_of(
      company, [&](EntityID troop) { return Reach(world, troop).includes(spot); });
  return reached ? spot : Reach(world, company.front()).nearest_to(spot).value_or(spot);
}

using OthersGround = std::vector<Game::Formation::HeldGround>;

// Where others of their side stand, or will once they have got there. One troop alone
// goes right where it is sent, whoever is there.
auto ground_of_others(World& world, std::vector<EntityID> movers) -> OthersGround {
  OthersGround held;
  if (movers.size() == 1U) {
    return held;
  }
  std::ranges::sort(movers);
  auto const* own = world.try_get<Engine::Core::UnitComponent>(movers.front());
  for (auto [id, unit, transform, movement] :
       world.view<const Engine::Core::UnitComponent,
                  const TransformComponent,
                  const MovementComponent>()) {
    if (own != nullptr && unit.owner_id == own->owner_id && unit.health > 0 &&
        !Game::Units::is_flying(unit.spawn_type) &&
        !std::ranges::binary_search(movers, id)) {
      held.push_back(
          {movement.get_has_target()
               ? QVector3D(movement.get_goal_x(), 0.0F, movement.get_goal_y())
               : stands_at(transform),
           CommandService::get_unit_radius(world, id)});
    }
  }
  return held;
}

// Everybody by where he stands and how much ground he takes. What he fights with
// does not matter to a company on a walk.
auto walkers_of(World& world, const std::vector<EntityID>& company)
    -> std::vector<ArmyFormationMember> {
  std::vector<ArmyFormationMember> walkers;
  for (auto const troop : company) {
    auto const* unit = world.try_get<Engine::Core::UnitComponent>(troop);
    auto const* transform = world.try_get<TransformComponent>(troop);
    auto const* movement = world.try_get<MovementComponent>(troop);
    if (unit == nullptr || transform == nullptr) {
      continue;
    }
    ArmyFormationMember walker;
    walker.entity_id = troop;
    walker.troop_type = Game::Units::spawn_typeToTroopType(unit->spawn_type)
                            .value_or(walker.troop_type);
    walker.current_position = stands_at(*transform);
    walker.footprint = CommandService::get_unit_radius(world, troop);
    walker.heavy = movement != nullptr && !movement->get_can_enter_forest();
    walkers.push_back(std::move(walker));
  }
  return walkers;
}

auto places_around(World& world,
                   const std::vector<EntityID>& company,
                   const QVector3D& spot,
                   CommandService::Standing standing,
                   bool airborne,
                   OthersGround others) -> ArmyFormationPlan {
  using Standing = CommandService::Standing;
  ArmyFormationRequest request;
  request.members = company;
  request.anchor = spot;
  request.resolve_terrain = !airborne;
  request.spacing = Game::GameConfig::instance().gameplay().formation_spacing_default;
  if (!airborne) {
    request.held_by_others = std::move(others);
  }
  request.facing =
      standing == Standing::AnyOrder
          ? 0.0F
          : Game::Formation::ArmyFormationService::auto_facing(world, company, spot);

  auto troops = walkers_of(world, company);
  ArmyFormationPlan plan;
  if (standing == Standing::BattleLine) {
    troops = ArmyFormationPlanner::collect_members(world, company);
    plan = ArmyFormationPlanner::plan(troops, request);
  } else if (standing == Standing::AsTheyStand) {
    plan = ArmyFormationPlanner::place(
        ArmyFormationPlanner::present_layout(troops, request.facing), request);
  }
  if (!plan.valid || plan.blocked_count > 0) {
    troops = walkers_of(world, company);
    plan = ArmyFormationPlanner::place(ArmyFormationPlanner::scatter_layout(troops),
                                       request);
  }
  plan.bend_to_ground();
  static_cast<void>(Game::Formation::March::assemble(
      plan, troops, std::nullopt, standing == Standing::AsTheyStand));
  return plan;
}

// The places in the order the company was named in. Whoever cannot get to his goes
// as near as he can, and stays where he is if that is nowhere.
auto places_in_order(World& world,
                     const std::vector<EntityID>& company,
                     const ArmyFormationPlan& plan)
    -> std::vector<CommandService::GroupSlot> {
  std::vector<CommandService::GroupSlot> places;
  for (auto const troop : company) {
    CommandService::GroupSlot place{
        .member = troop, .position = plan.anchor, .facing_angle = plan.facing};
    if (auto const* drawn = plan.slot_for(troop)) {
      place.position = drawn->world_position;
      place.stable_slot_id = drawn->id;
      place.facing_angle = drawn->facing;
      place.placement = drawn->status == CommandService::SlotPlacement::Valid
                            ? CommandService::SlotPlacement::Valid
                            : CommandService::SlotPlacement::Adjusted;
    }
    Reach const reach(world, troop);
    if (flies(world, troop)) {
      place.position = MovementTargeting::resolve_flight_target(place.position);
    } else if (!reach.includes(place.position)) {
      auto const nearest = reach.nearest_to(place.position);
      place.placement = nearest ? CommandService::SlotPlacement::Adjusted
                                : CommandService::SlotPlacement::Blocked;
      place.position = nearest.value_or(reach.here().value_or(place.position));
    }
    places.push_back(place);
  }
  return places;
}

auto places_for(World& world,
                const std::vector<EntityID>& units,
                const QVector3D& target,
                CommandService::Standing standing,
                OthersGround others) -> CommandService::GroundMovePlan {
  // The same company finds the same places in whatever order it was picked.
  auto company = units;
  std::ranges::sort(company);
  CommandService::GroundMovePlan plan;
  bool const airborne = std::ranges::all_of(
      company, [&](EntityID troop) { return flies(world, troop); });
  plan.resolved_target = airborne ? MovementTargeting::resolve_flight_target(target)
                                  : spot_in_reach(world, company, target);
  plan.member_slots = places_in_order(
      world,
      units,
      places_around(
          world, company, plan.resolved_target, standing, airborne, std::move(others)));
  plan.preserve_formation_mode = standing == CommandService::Standing::AsTheyStand;
  if (units.size() == 1U) {
    plan.resolved_target = plan.member_slots.front().position;
  }
  return plan;
}

} // namespace

auto CommandService::GroundMovePlan::matches_members(
    const std::vector<Engine::Core::EntityID>& units) const -> bool {
  if (member_slots.size() != units.size()) {
    return false;
  }
  for (std::size_t index = 0; index < units.size(); ++index) {
    if (member_slots[index].member != units[index]) {
      return false;
    }
  }
  return true;
}

auto CommandService::GroundMovePlan::fully_placeable_for(
    const std::vector<Engine::Core::EntityID>& units) const -> bool {
  return matches_members(units) &&
         std::none_of(member_slots.begin(), member_slots.end(), [](auto const& slot) {
           return slot.placement == SlotPlacement::Blocked;
         });
}

auto CommandService::GroundMovePlan::anyone_can_move() const -> bool {
  return std::any_of(member_slots.begin(), member_slots.end(), [](auto const& slot) {
    return slot.placement != SlotPlacement::Blocked;
  });
}

auto CommandService::GroundMovePlan::target_positions() const
    -> std::vector<QVector3D> {
  std::vector<QVector3D> positions;
  positions.reserve(member_slots.size());
  for (auto const& slot : member_slots) {
    positions.push_back(slot.position);
  }
  return positions;
}

auto CommandService::GroundMovePlan::facing_angles() const -> std::vector<float> {
  std::vector<float> angles;
  angles.reserve(member_slots.size());
  for (auto const& slot : member_slots) {
    angles.push_back(slot.facing_angle);
  }
  return angles;
}

auto CommandService::plan_wall_walk(Engine::Core::World& world,
                                    const std::vector<Engine::Core::EntityID>& units,
                                    const QVector3D& target,
                                    GroundMovePlan& plan) -> bool {
  PlanarPoint const at{.x = target.x(), .z = target.z()};
  auto const* first = world.try_get<Engine::Core::UnitComponent>(units.front());
  auto const order = first != nullptr
                         ? WallWalk::wall_walk_order_at(world, first->owner_id, at)
                         : std::nullopt;
  auto const climbs = [&world](Engine::Core::EntityID id) {
    auto const* unit = world.try_get<Engine::Core::UnitComponent>(id);
    return unit != nullptr && WallWalk::can_climb_walls(unit->spawn_type);
  };
  auto const climbers = static_cast<std::size_t>(std::ranges::count_if(units, climbs));
  if (!order || climbers == 0U) {
    return false;
  }
  auto const posts =
      WallWalk::wall_walk_posts(world, first->owner_id, at, climbers, units);
  plan.wall_climbing = posts.size();
  plan.wall_full = climbers - posts.size();
  plan.wall_cannot_climb = units.size() - climbers;
  plan.resolved_target = QVector3D(order->at.x, target.y(), order->at.z);

  // Whoever cannot go up - mounted men, engines, or companies the wall has no
  // room left for - waits at its foot, not wherever the click happened to land
  // below the planks.
  std::vector<Engine::Core::EntityID> below;
  auto post = posts.begin();
  for (auto const id : units) {
    GroupSlot slot;
    slot.member = id;
    if (climbs(id) && post != posts.end()) {
      slot.position = QVector3D(post->at.x, target.y(), post->at.z);
      ++post;
    } else {
      below.push_back(id);
    }
    plan.member_slots.push_back(slot);
  }
  if (below.empty()) {
    return true;
  }
  auto const foot = WallWalk::foot_of_wall(world, first->owner_id, *order);
  auto const ground = places_for(world,
                                 below,
                                 {foot.x, 0.0F, foot.z},
                                 Standing::BattleLine,
                                 ground_of_others(world, units));
  for (std::size_t i = 0; i < below.size(); ++i) {
    *std::ranges::find(plan.member_slots, below[i], &GroupSlot::member) =
        ground.member_slots[i];
  }
  return true;
}

auto CommandService::plan_places(Engine::Core::World& world,
                                 const std::vector<Engine::Core::EntityID>& units,
                                 const QVector3D& target,
                                 Standing standing) -> GroundMovePlan {
  return units.empty()
             ? GroundMovePlan{}
             : places_for(
                   world, units, target, standing, ground_of_others(world, units));
}

auto CommandService::plan_ground_move(Engine::Core::World& world,
                                      const std::vector<Engine::Core::EntityID>& units,
                                      const QVector3D& target,
                                      Standing standing) -> GroundMovePlan {
  GroundMovePlan climb;
  return !units.empty() && plan_wall_walk(world, units, target, climb)
             ? climb
             : plan_places(world, units, target, standing);
}

void CommandService::send_company(Engine::Core::World& world,
                                  const std::vector<Engine::Core::EntityID>& units,
                                  const QVector3D& spot,
                                  MoveOrderKind kind) {
  auto const plan = plan_ground_move(world, units, spot, standing_after(kind));
  MoveOptions options;
  options.kind = kind;
  options.prefer_own_routes = kind != MoveOrderKind::AttackMove;
  // Those who climb a wall have been given the planks to stand on.
  options.company_spot =
      plan.wall_climbing == 0U ? std::optional(plan.resolved_target) : std::nullopt;
  move_units(world, units, plan.target_positions(), options);
}

void CommandService::march_into_formation(
    Engine::Core::World& world,
    const std::vector<Engine::Core::EntityID>& units,
    const Game::Formation::ArmyFormationResult& result,
    MoveOrderKind kind) {
  // A formation steers its own troops from here on; this only takes them off
  // whatever they were at. A lone troop walks to its place by itself.
  bool const in_formation = result.group_id != Game::Formation::k_invalid_group;
  auto targets = result.positions;
  for (std::size_t i = 0; i < units.size(); ++i) {
    auto* entity = world.get_entity(units[i]);
    if (entity == nullptr) {
      continue;
    }
    if (auto* transform = entity->get_component<Engine::Core::TransformComponent>()) {
      transform->desired_yaw =
          i < result.facing_angles.size() ? result.facing_angles[i] : 0.0F;
      transform->has_desired_yaw = true;
      if (in_formation && i < targets.size()) {
        targets[i] = stands_at(*transform);
      }
    }
    if (auto* unit = entity->get_component<Engine::Core::UnitComponent>();
        unit != nullptr && i < result.unit_files.size()) {
      unit->formation_files_override = result.unit_files[i];
    }
  }
  if (targets.size() != units.size()) {
    return;
  }
  std::vector<MoveIntent> intents;
  intents.reserve(units.size());
  for (std::size_t i = 0; i < units.size(); ++i) {
    if (auto* movement = world.try_get<Engine::Core::MovementComponent>(units[i])) {
      movement->begin_order();
    }
    intents.push_back({.unit_id = units[i],
                       .target = targets[i],
                       .facing_angle = result.facing_angles[i]});
  }
  move_units(world,
             intents,
             {.kind = kind,
              .preserve_formation_mode = result.used_army_formation,
              .follow_formation_slots = in_formation,
              .prefer_own_routes = true});
}

void CommandService::issue_ground_move(Engine::Core::World& world,
                                       const std::vector<Engine::Core::EntityID>& units,
                                       const GroundMovePlan& plan) {

  if (units.empty() || !plan.matches_members(units) || !plan.anyone_can_move()) {
    return;
  }

  std::vector<MoveIntent> intents;
  intents.reserve(units.size());
  for (std::size_t index = 0; index < units.size(); ++index) {
    intents.push_back({.unit_id = units[index],
                       .target = plan.member_slots[index].position,
                       .facing_angle = plan.member_slots[index].facing_angle});
  }

  MoveOptions opts;
  opts.kind = MoveOrderKind::FormationMove;
  opts.preserve_formation_mode = plan.preserve_formation_mode;
  opts.prefer_own_routes = true;
  move_units(world, intents, opts);
}

auto CommandService::structure_work_position(const QVector3D& worker_position,
                                             const QVector3D& structure_position,
                                             const std::string& structure_key,
                                             float unit_radius) -> QVector3D {
  const auto size = BuildingCollisionRegistry::get_building_size(structure_key);
  float dir_x = worker_position.x() - structure_position.x();
  float dir_z = worker_position.z() - structure_position.z();
  const float len_sq = dir_x * dir_x + dir_z * dir_z;
  if (len_sq < 0.0001F) {
    dir_x = 1.0F;
    dir_z = 0.0F;
  } else {
    const float len = std::sqrt(len_sq);
    dir_x /= len;
    dir_z /= len;
  }

  const float clearance =
      BuildingCollisionRegistry::get_grid_padding() + unit_radius + 0.25F;
  const float half_width = size.width * 0.5F;
  const float half_depth = size.depth * 0.5F;
  const float abs_x = std::fabs(dir_x);
  const float abs_z = std::fabs(dir_z);
  const float sx = abs_x > 0.0001F ? (half_width + clearance) / abs_x
                                   : std::numeric_limits<float>::infinity();
  const float sz = abs_z > 0.0001F ? (half_depth + clearance) / abs_z
                                   : std::numeric_limits<float>::infinity();
  const float scale = std::min(sx, sz);
  const float fallback_scale = std::max(half_width, half_depth) + clearance;
  const float final_scale =
      std::isfinite(scale) && scale > 0.0F ? scale : fallback_scale;

  return NavGrid::snap_to_walkable_ground(
      QVector3D(structure_position.x() + dir_x * final_scale,
                0.0F,
                structure_position.z() + dir_z * final_scale));
}

auto CommandService::world_prop_work_position(Game::Map::TerrainService& terrain,
                                              const QVector3D& worker_position,
                                              std::uint64_t world_prop_id)
    -> QVector3D {
  const auto& props = terrain.world_props();
  const auto found = std::find_if(
      props.begin(), props.end(), [world_prop_id](const Game::Map::WorldProp& prop) {
        return prop.id == world_prop_id;
      });
  if (found == props.end()) {
    return worker_position;
  }

  return terrain.world_prop_world_position(*found);
}

auto CommandService::get_unit_radii(Engine::Core::World& world,
                                    Engine::Core::EntityID entity_id) -> UnitRadii {
  UnitRadii radii;
  auto* entity = world.get_entity(entity_id);
  if (entity == nullptr) {
    return radii;
  }

  auto* unit_comp = entity->get_component<Engine::Core::UnitComponent>();
  if (unit_comp == nullptr) {
    return radii;
  }

  auto const extents = FormationCombat::formation_extents(*entity);
  radii.core = std::max(extents.body_radius, k_unit_radius_threshold);
  radii.envelope = std::max(radii.core, extents.live_envelope);
  return radii;
}

auto CommandService::get_unit_radius(Engine::Core::World& world,
                                     Engine::Core::EntityID entity_id) -> float {
  return get_unit_radii(world, entity_id).envelope;
}

auto CommandService::arrival_radius(Engine::Core::World& world,
                                    Engine::Core::EntityID entity_id) -> float {
  return std::clamp(get_unit_radius(world, entity_id) * 1.1F, 0.25F, 0.9F);
}

void CommandService::move_unit(Engine::Core::World& world,
                               Engine::Core::EntityID unit_id,
                               const QVector3D& target) {
  MovementSystem::issue_move(world, unit_id, target);
}

void CommandService::move_unit(Engine::Core::World& world,
                               Engine::Core::EntityID unit_id,
                               const QVector3D& target,
                               const MoveOptions& options) {
  MovementSystem::issue_move(world, unit_id, target, options);
}

void CommandService::move_units(Engine::Core::World& world,
                                const std::vector<Engine::Core::EntityID>& units,
                                const std::vector<QVector3D>& targets) {
  MovementSystem::issue_move_units(world, units, targets);
}

void CommandService::move_units(Engine::Core::World& world,
                                const std::vector<Engine::Core::EntityID>& units,
                                const std::vector<QVector3D>& targets,
                                const MoveOptions& options) {
  MovementSystem::issue_move_units(world, units, targets, options);
}

void CommandService::move_units(Engine::Core::World& world,
                                const std::vector<MoveIntent>& intents) {
  MovementSystem::issue_move_units(world, intents);
}

void CommandService::move_units(Engine::Core::World& world,
                                const std::vector<MoveIntent>& intents,
                                const MoveOptions& options) {
  MovementSystem::issue_move_units(world, intents, options);
}

void CommandService::attack_target(Engine::Core::World& world,
                                   const std::vector<Engine::Core::EntityID>& units,
                                   Engine::Core::EntityID target_id,
                                   bool should_chase) {
  if (target_id == 0) {
    return;
  }
  for (auto unit_id : units) {
    auto* e = world.get_entity(unit_id);
    if (e == nullptr) {
      continue;
    }

    auto* atk = e->get_component<Engine::Core::AttackComponent>();
    if (atk != nullptr && atk->in_melee_lock &&
        atk->melee_lock_target_id != target_id &&
        CombatRules::participates_in_rts_melee_lock(e)) {
      auto* locked_target = world.get_entity(atk->melee_lock_target_id);
      auto const* locked_unit =
          locked_target != nullptr
              ? locked_target->get_component<Engine::Core::UnitComponent>()
              : nullptr;
      bool const locked_opponent_alive =
          locked_unit != nullptr && locked_unit->health > 0 &&
          !locked_target->has_component<Engine::Core::PendingRemovalComponent>();

      bool const leaves_structure =
          locked_target != nullptr &&
          locked_target->has_component<Engine::Core::BuildingComponent>();

      if (locked_opponent_alive && !leaves_structure) {
        continue;
      }
      CombatRules::clear_rts_melee_lock(e);
    }

    OrderService::prepare_for_attack(e);

    auto* attack_target =
        Engine::Core::get_or_add_component<Engine::Core::AttackTargetComponent>(e);
    if (attack_target == nullptr) {
      continue;
    }

    if (auto* action = e->get_component<Engine::Core::RpgCommanderActionComponent>();
        action != nullptr && action->action_running && action->active_target_id != 0 &&
        action->active_target_id != target_id) {
      action->action_running = false;
      action->action_completed = true;
    }

    attack_target->target_id = target_id;
    attack_target->should_chase = should_chase;
    attack_target->is_player_command = true;
  }
}

} // namespace Game::Systems
