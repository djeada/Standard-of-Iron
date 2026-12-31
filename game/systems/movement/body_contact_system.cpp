#include "body_contact_system.h"

#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "body_profile.h"
#include "command_service.h"
#include "core/ambient_session.h"
#include "core/commander_climb.h"
#include "core/commander_flight.h"
#include "core/commander_ride.h"
#include "core/component_commander.h"
#include "core/component_core.h"
#include "core/component_economy.h"
#include "core/component_gameplay.h"
#include "core/duellist.h"
#include "core/entity.h"
#include "core/system_context.h"
#include "core/wall_walk_geometry.h"
#include "core/world.h"
#include "game/util/planar_math.h"
#include "map/terrain_service.h"
#include "systems/building_collision_registry.h"
#include "systems/combat_rules.h"
#include "systems/duel_spacing.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/walkability.h"
#include "systems/owner_registry.h"
#include "units/rigid_body.h"
#include "wildlife/wildlife_config.h"

namespace Game::Systems {

namespace {

struct ContactBody {
  Engine::Core::TransformComponent* transform{nullptr};
  Engine::Core::MovementFactsComponent* facts{nullptr};
  float radius{0.0F};
  BodyProfile profile;
  bool soft{false};
  bool one_body{false};
  bool rooted{false};
  bool movable{false};
  std::optional<Game::Wildlife::Species> animal;
  // How far its herd would have it move over, and how far it did last tick.
  QVector2D crowded;
  QVector2D last_nudge;
  bool locked_in_melee{false};

  bool yields_when_idle{false};
  float separation_remaining{0.0F};
  Engine::Core::EntityID melee_intent{0};

  bool has_travel{false};
  float travel_x{0.0F};
  float travel_z{0.0F};

  bool in_one_lane_passage{false};

  const Engine::Core::CommanderComponent* commander{nullptr};

  [[nodiscard]] auto player_driven() const -> bool {
    return CombatRules::is_player_driven(commander);
  }
};

// Friends walk through each other and their men make way man by man. Only two that
// are both one body, like elephants or beasts, keep apart, and not even those in a
// gateway or on a bridge, where there is no way round.
auto friends_pass(const ContactBody& me, const ContactBody& them) -> bool {
  return !me.one_body || !them.one_body || me.in_one_lane_passage ||
         them.in_one_lane_passage;
}

// The led body can share a horizontal position with the street below.
auto on_one_level(const ContactBody& me, const ContactBody& them) -> bool {
  if (!me.player_driven() && !them.player_driven()) {
    return true;
  }
  auto const my_feet = Game::Commander::feet_height(me.commander, *me.transform);
  auto const their_feet = Game::Commander::feet_height(them.commander, *them.transform);
  auto const& lower = my_feet < their_feet ? me : them;
  return std::abs(my_feet - their_feet) <
         Engine::Core::Defaults::k_attack_height_tolerance * lower.transform->scale.y;
}

auto can_touch(const ContactBody& me, const ContactBody& them) -> bool {
  return them.transform != nullptr && !(me.soft && them.soft) && on_one_level(me, them);
}

// The way of a champion who is coming in through his gate.
auto way_in_of(const Engine::Core::World& world,
               Engine::Core::EntityID id,
               const ContactBody& body) -> std::optional<QVector2D> {
  auto const* champion = world.try_get<Engine::Core::DuellistComponent>(id);
  if (champion == nullptr || body.transform == nullptr ||
      champion->stance != Engine::Core::DuelStance::Entrance) {
    return std::nullopt;
  }
  auto const& at = body.transform->position;
  QVector2D const way(champion->mark_x - at.x, champion->mark_z - at.z);
  return way.length() > 0.1F ? std::optional(way.normalized()) : std::nullopt;
}

// Men walk through each other, but not two who fight: they have to see each other's
// blows coming. Only a leap takes one past the other, and not even that in a gateway a
// champion comes through.
auto stand_off(const Engine::Core::World& world,
               const ContactBody& commander,
               const ContactBody& foe,
               const Engine::Core::Entity& foe_entity,
               bool in_his_gateway) -> bool {
  auto const leaps = [](const ContactBody& body) {
    return body.commander != nullptr && body.commander->dodge_active;
  };
  return foe.transform != nullptr && on_one_level(commander, foe) &&
         (in_his_gateway || (!leaps(commander) && !leaps(foe))) &&
         DuelSpacing::is_duel_body(foe_entity) &&
         (foe.commander != nullptr ||
          CombatRules::fights_in_the_ring(world, foe_entity));
}

auto melee_intent_of(const Engine::Core::World& world,
                     Engine::Core::EntityID id) -> Engine::Core::EntityID {
  if (const auto* wildlife = world.try_get<Engine::Core::WildlifeComponent>(id);
      wildlife != nullptr && wildlife->behavior == Game::Wildlife::Behavior::Stalk) {
    return wildlife->focus_id;
  }
  const auto* attack = world.try_get<Engine::Core::AttackComponent>(id);
  if (attack == nullptr ||
      attack->current_mode != Engine::Core::AttackComponent::CombatMode::Melee) {
    return 0;
  }
  if (attack->in_melee_lock && attack->melee_lock_target_id != 0) {
    return attack->melee_lock_target_id;
  }
  const auto* target = world.try_get<Engine::Core::AttackTargetComponent>(id);
  return target != nullptr ? target->target_id : 0;
}

// People go round an animal. It steps aside for its own kind only, so that nothing
// moves a wolf off the sheep it is after.
auto gives_way_to(const ContactBody& me, const ContactBody& them) -> bool {
  return me.movable && (!me.animal || me.animal == them.animal);
}

// An animal goes where its rider takes it, and he goes with it.
auto is_rooted(const Engine::Core::World& world, Engine::Core::EntityID id) -> bool {
  auto const& registry = world.registry();
  const auto* hold = world.try_get<Engine::Core::HoldModeComponent>(id);
  return world.has<Engine::Core::BuildingComponent>(id) ||
         Engine::Core::mount_under(registry, id) ||
         Engine::Core::rider_of(registry, id) != 0 || (hold != nullptr && hold->active);
}

auto body_stands_its_ground(const Engine::Core::World& world,
                            Engine::Core::EntityID id) -> bool {
  const auto* attack = world.try_get<Engine::Core::AttackComponent>(id);
  const auto* wildlife = world.try_get<Engine::Core::WildlifeComponent>(id);
  return is_rooted(world, id) || (attack != nullptr && attack->in_melee_lock) ||
         (wildlife != nullptr && wildlife->bite_timer > 0.0F);
}

auto body_yields_when_idle(const Engine::Core::World& world,
                           Engine::Core::EntityID id) -> bool {
  if (body_stands_its_ground(world, id) ||
      world.has<Engine::Core::WildlifeComponent>(id) ||
      world.has<Engine::Core::BuilderProductionComponent>(id)) {
    return false;
  }
  if (const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
      unit != nullptr && Game::Units::is_siege_engine_spawn(unit->spawn_type)) {
    return false;
  }
  const auto* movement = world.try_get<Engine::Core::MovementComponent>(id);
  return movement != nullptr && !movement->get_has_target();
}

// On a wall, on his way up an animal or down from it, or up in a howdah he is in
// nobody's way.
auto is_off_the_ground(const Engine::Core::World& world,
                       Engine::Core::EntityID id) -> bool {
  using Ride = Engine::Core::CommanderRideComponent;
  auto const* ride = world.try_get<Ride>(id);
  if (ride == nullptr || ride->stage == Ride::Stage::WalkingUp) {
    return world.has<Engine::Core::CommanderClimbComponent>(id);
  }
  return !Engine::Core::is_on_horseback(world.registry(), id);
}

auto body_is_movable(const Engine::Core::World& world,
                     Engine::Core::EntityID id,
                     const Engine::Core::MovementFactsComponent* facts) -> bool {
  if (facts == nullptr || !facts->desired.valid || body_stands_its_ground(world, id)) {
    return false;
  }
  return world.has<Engine::Core::MovementComponent>(id);
}

void slide_along_travel(const ContactBody& body, float& dx, float& dz) {
  // A herd leans; it has no lane to keep.
  if (!body.has_travel || body.animal) {
    return;
  }
  float const along = (dx * body.travel_x) + (dz * body.travel_z);
  if (body.in_one_lane_passage) {
    float const forward = std::max(along, 0.0F);
    dx = body.travel_x * forward;
    dz = body.travel_z * forward;
    return;
  }
  if (along >= 0.0F) {
    return;
  }

  float const perpendicular_x = -body.travel_z;
  float const perpendicular_z = body.travel_x;
  float lateral = (dx * perpendicular_x) + (dz * perpendicular_z);
  float const side = lateral >= 0.0F ? 1.0F : -1.0F;
  lateral += side * -along;

  dx = perpendicular_x * lateral;
  dz = perpendicular_z * lateral;
}

auto can_push_to(const ContactBody& body, const QVector3D& to) -> bool {
  auto const& at = body.transform->position;
  return Walkability::can_stand(to, body.profile) &&
         Walkability::clears_buildings({at.x, 0.0F, at.z}, to, body.profile);
}

auto try_push(ContactBody& body, float dx, float dz) -> bool {
  slide_along_travel(body, dx, dz);
  float const distance = Game::Systems::planar_length(dx, dz);
  float const step = std::min(distance, body.separation_remaining);
  if (step <= 1.0e-6F || distance <= 1.0e-6F) {
    return true;
  }
  dx *= step / distance;
  dz *= step / distance;
  QVector3D const destination(
      body.transform->position.x + dx, 0.0F, body.transform->position.z + dz);
  if (!can_push_to(body, destination)) {
    return false;
  }
  body.transform->position.x = destination.x();
  body.transform->position.z = destination.z();
  body.separation_remaining -= step;
  if (body.facts != nullptr) {
    body.facts->steering.contact_push_x += dx;
    body.facts->steering.contact_push_z += dz;
  }
  return true;
}

// Two commanders who fight keep a sword's length between them. Neither the lane of a
// gateway nor the wall behind one of them changes that.
class Standoff {
public:
  Standoff(ContactBody& me, ContactBody& them, QVector2D away, float delta_time)
      : m_me(me)
      , m_them(them)
      , m_away(away)
      , m_delta_time(delta_time) {}

  // Each gives his share of the ground. What one has no room for the other gives, and
  // two with their backs to walls make their way along them.
  void hold(float overlap, float my_share) const {
    // Faster than a man can run into another. Those a leap has left in each other
    // still come apart over a few ticks.
    constexpr float k_give_speed = 2.0F;
    constexpr float k_give_rate = 30.0F;
    constexpr float k_give_speed_max = 10.0F;
    float left =
        std::min(overlap,
                 std::min(k_give_speed + (k_give_rate * overlap), k_give_speed_max) *
                     m_delta_time);
    QVector2D const along(-m_away.y(), m_away.x());
    float const mine = left * my_share;
    left -= step(m_me, m_away, mine) + step(m_them, -m_away, left - mine);
    left -= step(m_me, m_away, left);
    left -= step(m_them, -m_away, left);
    left -= step(m_me, along, left);
    (void)step(m_me, -along, left);
  }

private:
  static auto step(ContactBody& body, const QVector2D& way, float length) -> float {
    auto& at = body.transform->position;
    QVector3D const to(at.x + (way.x() * length), 0.0F, at.z + (way.y() * length));
    if (length <= 1.0e-5F || body.rooted || !can_push_to(body, to)) {
      return 0.0F;
    }
    at.x = to.x();
    at.z = to.z();
    return length;
  }

  ContactBody& m_me;
  ContactBody& m_them;
  QVector2D m_away;
  float m_delta_time;
};

// Wool gives. Men in contact come to a stop at once, but a flock in flight is all
// contact, and hard stops would make every sheep in it tremble. So each hears what all
// its neighbours want of it together, and leans that way without haste.
void ease_herds_apart(std::vector<ContactBody>& bodies,
                      float delta_time,
                      BodyContactDiagnostics& diagnostics) {
  constexpr float k_apart_seconds = 0.80F;
  constexpr float k_lean_seconds = 0.18F;
  float const lean = delta_time / (delta_time + k_lean_seconds);
  for (auto& body : bodies) {
    if (!body.animal || !body.movable) {
      continue;
    }
    QVector2D const wanted = body.crowded * (delta_time / k_apart_seconds);
    QVector2D const nudge = body.last_nudge + (wanted - body.last_nudge) * lean;
    if (!try_push(body, nudge.x(), nudge.y())) {
      ++diagnostics.pushes_rejected;
    }
  }
}

// Which way the first is driven from the second, and how deep they stand in each other.
struct Overlap {
  QVector2D away{1.0F, 0.0F};
  float depth{0.0F};
};

auto overlap_in_the_open(const ContactBody& me,
                         const ContactBody& them,
                         float minimum) -> Overlap {
  QVector2D const between(me.transform->position.x - them.transform->position.x,
                          me.transform->position.z - them.transform->position.z);
  float const distance = between.length();
  if (distance > 1.0e-5F) {
    return {.away = between / distance, .depth = minimum - distance};
  }
  float const yaw = me.transform->rotation.y * 0.017453292519943295F;
  return {.away = {-std::sin(yaw), -std::cos(yaw)}, .depth = minimum};
}

// He fills it from wall to wall and walks on: whoever stands before him is driven out,
// and nobody gets by.
auto overlap_in_a_gateway(const ContactBody& comes,
                          const QVector2D& way,
                          const ContactBody& other,
                          float minimum) -> float {
  QVector2D const between(other.transform->position.x - comes.transform->position.x,
                          other.transform->position.z - comes.transform->position.z);
  float const ahead = QVector2D::dotProduct(between, way);
  float const aside = std::abs((between.x() * way.y()) - (between.y() * way.x()));
  bool const in_the_gateway = aside < WallWalk::k_gatehouse.passage_half;
  return in_the_gateway && ahead > 0.0F ? minimum - ahead : 0.0F;
}

void resolve_duel_standoffs(
    Engine::Core::World& world,
    const OwnerRegistry* owners,
    const std::vector<Engine::Core::WorldSpatialIndex::Entry>& entries,
    std::vector<ContactBody>& bodies,
    const std::vector<std::size_t>& commander_slots,
    float delta_time,
    BodyContactDiagnostics& diagnostics) {

  const auto& index = world.spatial_index();
  const Engine::Core::WorldSpatialIndex::Entry* const first = entries.data();
  for (std::size_t const slot : commander_slots) {
    ContactBody& me = bodies[slot];
    const auto& me_entry = entries[slot];
    auto* me_entity = world.get_entity(me_entry.id);
    if (me.transform == nullptr || me_entity == nullptr ||
        !DuelSpacing::is_duel_body(*me_entity)) {
      continue;
    }
    index.for_each_in_radius(
        me.transform->position.x,
        me.transform->position.z,
        BodyContactSystem::k_duel_scan_radius,
        [&](const auto& other) {
          if (other.id == me_entry.id) {
            return;
          }
          const auto other_slot = static_cast<std::size_t>(&other - first);
          ContactBody& them = bodies[other_slot];
          if ((them.commander && other.id < me_entry.id) ||
              are_friends(owners, me_entry.owner_id, other.owner_id)) {
            return;
          }
          bool const me_can = me.movable || me.player_driven();
          bool const them_can = them.movable || them.player_driven();
          if (!me_can && !them_can) {
            return;
          }
          auto const my_way_in = way_in_of(world, me_entry.id, me);
          auto const their_way_in = way_in_of(world, other.id, them);
          auto* them_entity = world.get_entity(other.id);
          if (them_entity == nullptr ||
              !stand_off(world, me, them, *them_entity, my_way_in || their_way_in)) {
            return;
          }
          const float minimum =
              DuelSpacing::standoff_between(*me_entity, *them_entity).minimum;
          auto const [away, overlap] =
              my_way_in ? Overlap{-*my_way_in,
                                  overlap_in_a_gateway(me, *my_way_in, them, minimum)}
              : their_way_in
                  ? Overlap{*their_way_in,
                            overlap_in_a_gateway(them, *their_way_in, me, minimum)}
                  : overlap_in_the_open(me, them, minimum);
          if (overlap <= 0.0F) {
            return;
          }
          bool const i_give = me_can && !my_way_in;
          bool const they_give = them_can && !their_way_in;
          float const my_share = i_give ? (they_give ? 0.5F : 1.0F) : 0.0F;
          float const their_share = 1.0F - my_share;
          ++diagnostics.duel_standoffs_resolved;
          if (them.commander != nullptr) {
            Standoff(me, them, away, delta_time).hold(overlap, my_share);
            return;
          }
          QVector2D const mine = away * (overlap * my_share);
          if (my_share > 0.0F && !try_push(me, mine.x(), mine.y())) {
            ++diagnostics.pushes_rejected;
          }
          QVector2D const theirs = away * (-overlap * their_share);
          if (their_share > 0.0F && !try_push(them, theirs.x(), theirs.y())) {
            ++diagnostics.pushes_rejected;
          }
        });
  }
}

// The man the player leads stops at the flank of an elephant or an engine, as
// drawn, instead of fighting from between its legs. The big body never gives
// way to him, and he slides along it.
void keep_led_commander_outside_frames(
    Engine::Core::World& world,
    const std::vector<Engine::Core::WorldSpatialIndex::Entry>& entries,
    std::vector<ContactBody>& bodies,
    const std::vector<std::size_t>& commander_slots,
    float delta_time) {
  constexpr float k_scan_radius = 4.0F;
  constexpr float k_shoulder = 0.24F;
  constexpr float k_push_speed = 7.0F;
  const Engine::Core::WorldSpatialIndex::Entry* const first = entries.data();
  for (std::size_t const slot : commander_slots) {
    ContactBody& man = bodies[slot];
    if (man.transform == nullptr || !man.player_driven()) {
      continue;
    }
    world.spatial_index().for_each_in_radius(
        man.transform->position.x,
        man.transform->position.z,
        k_scan_radius,
        [&](const auto& other) {
          ContactBody const& big = bodies[static_cast<std::size_t>(&other - first)];
          auto const* unit = world.try_get<Engine::Core::UnitComponent>(other.id);
          auto const frame = unit != nullptr
                                 ? Game::Units::standing_frame(unit->spawn_type)
                                 : std::nullopt;
          if (!frame || !can_touch(man, big)) {
            return;
          }
          float const yaw = big.transform->rotation.y * 0.017453292519943295F;
          float const sine = std::sin(yaw);
          float const cosine = std::cos(yaw);
          float const dx = man.transform->position.x - big.transform->position.x;
          float const dz = man.transform->position.z - big.transform->position.z;
          float const side = (dx * cosine) - (dz * sine);
          float const along = (dx * sine) + (dz * cosine);
          float const side_gap = (frame->half_width * big.transform->scale.x) +
                                 k_shoulder - std::abs(side);
          float const along_gap = (frame->half_length * big.transform->scale.z) +
                                  k_shoulder - std::abs(along);
          if (side_gap <= 0.0F || along_gap <= 0.0F) {
            return;
          }
          bool const by_the_side = side_gap < along_gap;
          float const limit = k_push_speed * delta_time;
          float const out_side =
              by_the_side ? std::copysign(std::min(side_gap, limit), side) : 0.0F;
          float const out_along =
              by_the_side ? 0.0F : std::copysign(std::min(along_gap, limit), along);
          QVector3D const clear(
              man.transform->position.x + (out_side * cosine) + (out_along * sine),
              0.0F,
              man.transform->position.z - (out_side * sine) + (out_along * cosine));
          if (can_push_to(man, clear)) {
            man.transform->position.x = clear.x();
            man.transform->position.z = clear.z();
          }
        });
  }
}

} // namespace

void BodyContactSystem::run(Engine::Core::SystemContext& context) {
  const float delta_time = context.delta_time();
  if (delta_time <= 0.0F) {
    return;
  }

  m_diagnostics = {};

  auto& world = context.world();
  auto& index = world.spatial_index();
  index.refresh(world);
  const auto& entries = index.entries();
  if (entries.size() < 2U) {
    return;
  }
  const auto& services = Game::Session::services_for(world);
  const auto& terrain = *services.terrain;
  const auto& buildings = *services.building_collision;

  std::vector<ContactBody> bodies(entries.size());
  std::vector<std::size_t> commander_slots;
  float widest_radius = 0.0F;
  for (std::size_t slot = 0; slot < entries.size(); ++slot) {
    const auto& entry = entries[slot];
    // Cleared before the filters: a body that has just died would otherwise
    // report its last contact until it is removed.
    auto* facts = world.try_get<Engine::Core::MovementFactsComponent>(entry.id);
    if (facts != nullptr) {
      bodies[slot].last_nudge = {facts->steering.contact_push_x,
                                 facts->steering.contact_push_z};
      facts->steering.contact_push_x = 0.0F;
      facts->steering.contact_push_z = 0.0F;
      facts->steering.body_overlap = 0.0F;
    }
    if (!entry.is(Engine::Core::WorldSpatialIndex::k_alive) ||
        entry.is(Engine::Core::WorldSpatialIndex::k_building) ||
        entry.is(Engine::Core::WorldSpatialIndex::k_pending_removal)) {
      continue;
    }
    auto* entity = world.get_entity(entry.id);
    if (entity == nullptr) {
      continue;
    }
    auto* transform = world.try_get<Engine::Core::TransformComponent>(entity->get_id());
    if (transform == nullptr) {
      continue;
    }

    ContactBody& body = bodies[slot];
    body.commander = world.try_get<Engine::Core::CommanderComponent>(entry.id);
    if (body.player_driven() && is_off_the_ground(world, entry.id)) {
      continue;
    }
    if (auto const* unit = world.try_get<Engine::Core::UnitComponent>(entry.id)) {
      if (Game::Units::is_flying(unit->spawn_type)) {
        continue;
      }
      body.soft = has_soft_body(*unit);
      body.one_body = is_one_body(*unit);
    }
    body.transform = transform;
    body.facts = facts;
    body.radius = CommandService::get_unit_radii(world, entry.id).core;
    body.profile = body_profile_for(*entity);
    body.rooted = is_rooted(world, entry.id);
    body.movable = body_is_movable(world, entry.id, body.facts);
    if (const auto* wildlife =
            world.try_get<Engine::Core::WildlifeComponent>(entry.id)) {
      body.animal = wildlife->species;
    }
    if (const auto* attack = world.try_get<Engine::Core::AttackComponent>(entry.id)) {
      body.locked_in_melee = attack->in_melee_lock;
    }
    body.yields_when_idle = !body.movable && body_yields_when_idle(world, entry.id);
    if (body.facts != nullptr && body.facts->desired.valid) {
      float const speed = Game::Systems::planar_length(body.facts->desired.velocity_x,
                                                       body.facts->desired.velocity_z);
      if (speed > 1.0e-4F) {
        body.has_travel = true;
        body.travel_x = body.facts->desired.velocity_x / speed;
        body.travel_z = body.facts->desired.velocity_z / speed;
      }
    }
    body.separation_remaining =
        std::min(k_separation_speed * delta_time, k_max_separation_step);
    {
      auto const cell =
          NavGrid::world_to_grid(transform->position.x, transform->position.z);
      body.in_one_lane_passage =
          terrain.is_on_bridge(transform->position.x, transform->position.z) ||
          terrain.is_hill_entrance(cell.x, cell.y) ||
          buildings.point_in_navigation_passage(transform->position.x,
                                                transform->position.z);
    }
    body.melee_intent = melee_intent_of(world, entry.id);
    if (body.commander != nullptr) {
      commander_slots.push_back(slot);
    }
    widest_radius = std::max(widest_radius, body.radius);
  }

  const Engine::Core::WorldSpatialIndex::Entry* const first = entries.data();

  const float stale_margin =
      k_stale_position_margin + (k_stale_position_speed_allowance * delta_time);

  struct Pair {
    std::size_t me;
    std::size_t them;
    float overlap;
  };
  std::vector<Pair> pairs;
  for (std::size_t slot = 0; slot < entries.size(); ++slot) {
    ContactBody& me = bodies[slot];
    if (me.transform == nullptr) {
      continue;
    }
    const auto me_id = entries[slot].id;
    const float query_radius = me.radius + widest_radius + stale_margin;

    index.for_each_in_radius(
        me.transform->position.x,
        me.transform->position.z,
        query_radius,
        [&](const auto& other) {
          if (other.id <= me_id) {
            return;
          }
          const auto other_slot = static_cast<std::size_t>(&other - first);
          ContactBody& them = bodies[other_slot];
          if (!can_touch(me, them) ||
              (!gives_way_to(me, them) && !gives_way_to(them, me)) ||
              (are_friends(services.owners, entries[slot].owner_id, other.owner_id) &&
               friends_pass(me, them))) {
            return;
          }
          const float combined = me.radius + them.radius;
          if (combined <= 1.0e-4F) {
            return;
          }
          const float distance = Game::Systems::planar_length(
              me.transform->position.x - them.transform->position.x,
              me.transform->position.z - them.transform->position.z);
          if (distance >= combined) {
            return;
          }
          pairs.push_back({slot, other_slot, combined - distance});
        });
  }
  std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& lhs, const Pair& rhs) {
    return lhs.overlap > rhs.overlap;
  });

  for (const auto& pair : pairs) {
    ContactBody& me = bodies[pair.me];
    ContactBody& them = bodies[pair.them];
    const Engine::Core::EntityID me_id = entries[pair.me].id;
    const Engine::Core::EntityID them_id = entries[pair.them].id;

    const float combined = me.radius + them.radius;
    float px = me.transform->position.x - them.transform->position.x;
    float pz = me.transform->position.z - them.transform->position.z;
    float distance = Game::Systems::planar_length(px, pz);
    if (distance >= combined) {
      continue;
    }
    if (me.melee_intent == them_id || them.melee_intent == me_id) {
      continue;
    }

    float nx = 0.0F;
    float nz = 0.0F;
    if (distance > 1.0e-5F) {
      nx = px / distance;
      nz = pz / distance;
    } else {
      nx = 1.0F;
      distance = 0.0F;
    }

    const float overlap = combined - distance;

    bool const combat_press =
        me.locked_in_melee || them.locked_in_melee ||
        (me.melee_intent != 0 && them.melee_intent != 0) ||
        (entries[pair.them].owner_id != entries[pair.me].owner_id &&
         (me.melee_intent != 0 || them.melee_intent != 0));
    m_diagnostics.deepest_overlap = std::max(m_diagnostics.deepest_overlap, overlap);
    ++m_diagnostics.pairs_resolved;
    if (me.facts != nullptr && !combat_press) {
      me.facts->steering.body_overlap =
          std::max(me.facts->steering.body_overlap, overlap);
    }
    if (them.facts != nullptr && !combat_press) {
      them.facts->steering.body_overlap =
          std::max(them.facts->steering.body_overlap, overlap);
    }

    // Whoever is in the other's way without going anywhere gives a little.
    constexpr float k_idle_share = 0.35F;
    float my_share = 0.5F;
    if (!gives_way_to(them, me)) {
      my_share = them.yields_when_idle ? 1.0F - k_idle_share : 1.0F;
    } else if (!gives_way_to(me, them)) {
      my_share = me.yields_when_idle ? k_idle_share : 0.0F;
    }
    float const their_share = 1.0F - my_share;
    if (me.animal && them.animal) {
      me.crowded += QVector2D(nx, nz) * (overlap * my_share);
      them.crowded -= QVector2D(nx, nz) * (overlap * their_share);
      continue;
    }

    if (my_share > 0.0F &&
        !try_push(me, nx * overlap * my_share, nz * overlap * my_share)) {
      ++m_diagnostics.pushes_rejected;
    }
    if (their_share > 0.0F &&
        !try_push(them, -nx * overlap * their_share, -nz * overlap * their_share)) {
      ++m_diagnostics.pushes_rejected;
    }
  }

  ease_herds_apart(bodies, delta_time, m_diagnostics);
  resolve_duel_standoffs(world,
                         services.owners,
                         entries,
                         bodies,
                         commander_slots,
                         delta_time,
                         m_diagnostics);
  keep_led_commander_outside_frames(
      world, entries, bodies, commander_slots, delta_time);
}

auto BodyContactSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<UnitComponent,
                                     CommanderComponent,
                                     CommanderClimbComponent,
                                     CommanderRideComponent,
                                     SaddleHorseComponent,
                                     ElephantComponent,
                                     DuellistComponent,
                                     BuildingComponent,
                                     AttackComponent,
                                     AttackTargetComponent,
                                     WildlifeComponent,
                                     HoldModeComponent,
                                     MovementComponent,
                                     PendingRemovalComponent>{},
                               Writes<TransformComponent, MovementFactsComponent>{});
}

} // namespace Game::Systems
