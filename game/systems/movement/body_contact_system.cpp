#include "body_contact_system.h"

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
#include "core/component_commander.h"
#include "core/component_core.h"
#include "core/component_economy.h"
#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/system_context.h"
#include "core/world.h"
#include "game/util/planar_math.h"
#include "map/terrain_service.h"
#include "systems/building_collision_registry.h"
#include "systems/combat_rules.h"
#include "systems/duel_spacing.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/walkability.h"
#include "systems/owner_registry.h"
#include "wildlife/wildlife_config.h"

namespace Game::Systems {

namespace {

struct ContactBody {
  Engine::Core::TransformComponent* transform{nullptr};
  Engine::Core::MovementFactsComponent* facts{nullptr};
  float radius{0.0F};
  BodyProfile profile;
  bool soft{false};
  bool movable{false};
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

auto can_touch(const ContactBody& me, const ContactBody& them) -> bool {
  if (them.transform == nullptr || (me.soft && them.soft)) {
    return false;
  }
  if (!me.player_driven() && !them.player_driven()) {
    return true;
  }
  // The led body can share a horizontal position with the street below.
  auto const my_feet = Game::Commander::feet_height(me.commander, *me.transform);
  auto const their_feet = Game::Commander::feet_height(them.commander, *them.transform);
  auto const& lower = my_feet < their_feet ? me : them;
  return std::abs(my_feet - their_feet) <
         Engine::Core::Defaults::k_attack_height_tolerance * lower.transform->scale.y;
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

auto body_stands_its_ground(const Engine::Core::World& world,
                            Engine::Core::EntityID id) -> bool {
  if (world.has<Engine::Core::BuildingComponent>(id) ||
      world.has<Engine::Core::WildlifeComponent>(id)) {
    return true;
  }
  if (const auto* attack = world.try_get<Engine::Core::AttackComponent>(id);
      attack != nullptr && attack->in_melee_lock) {
    return true;
  }
  const auto* hold = world.try_get<Engine::Core::HoldModeComponent>(id);
  return hold != nullptr && hold->active;
}

auto body_yields_when_idle(const Engine::Core::World& world,
                           Engine::Core::EntityID id) -> bool {
  if (body_stands_its_ground(world, id) ||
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

auto body_is_movable(const Engine::Core::World& world,
                     Engine::Core::EntityID id,
                     const Engine::Core::MovementFactsComponent* facts) -> bool {
  if (facts == nullptr || !facts->desired.valid || body_stands_its_ground(world, id)) {
    return false;
  }
  return world.has<Engine::Core::MovementComponent>(id);
}

void slide_along_travel(const ContactBody& body,
                        float& dx,
                        float& dz,
                        bool forward_only) {
  if (!body.has_travel) {
    return;
  }
  float const along = (dx * body.travel_x) + (dz * body.travel_z);
  if (body.in_one_lane_passage || forward_only) {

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

auto try_push(ContactBody& body, float dx, float dz, bool forward_only) -> bool {
  slide_along_travel(body, dx, dz, forward_only);
  float const distance = Game::Systems::planar_length(dx, dz);
  float const step = std::min(distance, body.separation_remaining);
  if (step <= 1.0e-6F || distance <= 1.0e-6F) {
    return true;
  }
  dx *= step / distance;
  dz *= step / distance;
  QVector3D const destination(
      body.transform->position.x + dx, 0.0F, body.transform->position.z + dz);
  if (!Walkability::can_stand(destination, body.profile)) {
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

void resolve_duel_standoffs(
    Engine::Core::World& world,
    const OwnerRegistry* owners,
    const std::vector<Engine::Core::WorldSpatialIndex::Entry>& entries,
    std::vector<ContactBody>& bodies,
    const std::vector<std::size_t>& commander_slots,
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
          if (!can_touch(me, them) || (them.commander && other.id < me_entry.id) ||
              other.owner_id == me_entry.owner_id ||
              (owners != nullptr &&
               owners->are_allies(me_entry.owner_id, other.owner_id))) {
            return;
          }
          bool const me_can = me.movable || me.player_driven();
          bool const them_can = them.movable || them.player_driven();
          if (!me_can && !them_can) {
            return;
          }
          auto* them_entity = world.get_entity(other.id);
          if (them_entity == nullptr || !DuelSpacing::is_duel_body(*them_entity)) {
            return;
          }
          const float minimum =
              DuelSpacing::standoff_between(*me_entity, *them_entity).minimum;
          float const px = me.transform->position.x - them.transform->position.x;
          float const pz = me.transform->position.z - them.transform->position.z;
          float const distance = Game::Systems::planar_length(px, pz);
          if (distance >= minimum) {
            return;
          }
          float nx = 1.0F;
          float nz = 0.0F;
          if (distance > 1.0e-5F) {
            nx = px / distance;
            nz = pz / distance;
          } else if (me.transform != nullptr) {
            float const yaw = me.transform->rotation.y * 0.017453292519943295F;
            nx = -std::sin(yaw);
            nz = -std::cos(yaw);
          }
          float const overlap = minimum - distance;
          float const my_share = me_can ? (them_can ? 0.5F : 1.0F) : 0.0F;
          float const their_share = 1.0F - my_share;
          ++diagnostics.duel_standoffs_resolved;
          if (my_share > 0.0F &&
              !try_push(me, nx * overlap * my_share, nz * overlap * my_share, false)) {
            ++diagnostics.pushes_rejected;
          }
          if (their_share > 0.0F && !try_push(them,
                                              -nx * overlap * their_share,
                                              -nz * overlap * their_share,
                                              false)) {
            ++diagnostics.pushes_rejected;
          }
        });
  }
}

struct SolidFrame {
  float half_width{0.0F};
  float half_length{0.0F};
};

// How much ground the drawn frame of a large body covers, at its own scale:
// the elephant between its feet, an engine between its wheels.
auto solid_frame_of(const Engine::Core::UnitComponent& unit)
    -> std::optional<SolidFrame> {
  using Game::Units::SpawnType;
  switch (unit.spawn_type) {
  case SpawnType::Elephant:
    return SolidFrame{0.27F, 0.52F};
  case SpawnType::Catapult:
  case SpawnType::Ballista:
    return SolidFrame{0.54F, 0.44F};
  case SpawnType::Ram:
    return SolidFrame{0.52F, 1.05F};
  case SpawnType::SiegeTower:
    return SolidFrame{0.60F, 0.60F};
  case SpawnType::SupplyWagon:
    return SolidFrame{0.78F, 0.95F};
  default:
    return std::nullopt;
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
          auto const frame = unit != nullptr ? solid_frame_of(*unit) : std::nullopt;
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
          if (Walkability::can_stand(clear, man.profile)) {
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
    if (body.player_driven() &&
        world.has<Engine::Core::CommanderClimbComponent>(entry.id)) {
      continue;
    }
    body.transform = transform;
    body.facts = facts;
    if (auto const* unit = world.try_get<Engine::Core::UnitComponent>(entry.id)) {
      body.soft = has_soft_body(*unit);
    }
    body.radius = CommandService::get_unit_radii(world, entry.id).core;
    body.profile = body_profile_for(*entity);
    body.movable = body_is_movable(world, entry.id, body.facts);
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
          if (!can_touch(me, them) || (!me.movable && !them.movable)) {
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

    bool const me_pushable = me.movable || (them.movable && me.yields_when_idle);
    bool const them_pushable = them.movable || (me.movable && them.yields_when_idle);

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

    constexpr float k_idle_share = 0.35F;
    bool const friends = entries[pair.them].owner_id == entries[pair.me].owner_id;
    float my_share = 0.0F;
    float their_share = 0.0F;
    bool me_forward_only = false;
    bool them_forward_only = false;
    if (me.movable && them.movable) {
      my_share = 0.5F;
      their_share = 0.5F;
    } else if (me.movable) {
      their_share = them_pushable ? (friends ? 1.0F : k_idle_share) : 0.0F;
      my_share = 1.0F - their_share;
      me_forward_only = friends;
    } else if (them.movable) {
      my_share = me_pushable ? (friends ? 1.0F : k_idle_share) : 0.0F;
      their_share = 1.0F - my_share;
      them_forward_only = friends;
    }
    if (me.in_one_lane_passage || them.in_one_lane_passage) {

      float const me_ahead_of_them =
          me.has_travel ? (px * me.travel_x) + (pz * me.travel_z) : 0.0F;
      if (me_ahead_of_them > 0.0F) {
        my_share = 0.0F;
        their_share = them.movable ? 1.0F : 0.0F;
      } else if (me_ahead_of_them < 0.0F) {
        their_share = 0.0F;
        my_share = me.movable ? 1.0F : 0.0F;
      }
    }

    if (my_share > 0.0F &&
        !try_push(
            me, nx * overlap * my_share, nz * overlap * my_share, me_forward_only)) {
      ++m_diagnostics.pushes_rejected;
    }
    if (their_share > 0.0F && !try_push(them,
                                        -nx * overlap * their_share,
                                        -nz * overlap * their_share,
                                        them_forward_only)) {
      ++m_diagnostics.pushes_rejected;
    }
  }

  resolve_duel_standoffs(
      world, services.owners, entries, bodies, commander_slots, m_diagnostics);
  keep_led_commander_outside_frames(
      world, entries, bodies, commander_slots, delta_time);
}

auto BodyContactSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<UnitComponent,
                                     CommanderComponent,
                                     CommanderClimbComponent,
                                     ElephantComponent,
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
