#include "settlement_life_system.h"

#include <QJsonArray>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "../core/ambient_session.h"
#include "../core/component_economy.h"
#include "../core/world.h"
#include "../map/map_definition.h"
#include "../map/terrain_service.h"
#include "building_collision_registry.h"
#include "combat_rules.h"
#include "game/session/deterministic_rng.h"
#include "game/util/checkpoint_values.h"
#include "owner_registry.h"
#include "systems/movement/command_service.h"
#include "systems/navigation/nav_grid.h"
#include "units/spawn_type.h"

namespace Game::Systems {
namespace {

using Engine::Core::SettlementErrand;
using Engine::Core::SettlementErrandRole;
using Engine::Core::SettlementResidentComponent;

constexpr float k_building_standoff = 1.15F;
constexpr float k_prop_standoff = 1.25F;
constexpr float k_travel_allowance_per_metre = 1.6F;
constexpr float k_min_travel_allowance = 6.0F;
constexpr int k_pick_attempts = 6;

// Longer visits leave time for a civilian idle. Only actual builder jobs
// receive tools and a construction animation.
constexpr float k_labour_chance = 0.38F;
constexpr float k_labour_dwell_bonus = 6.0F;

auto next_random(std::uint32_t& state) -> float {
  state = (state * 1664525U) + 1013904223U;
  return static_cast<float>((state >> 8U) & 0xFFFFFFU) / 16777216.0F;
}

auto random_range(std::uint32_t& state, float low, float high) -> float {
  return low + ((high - low) * next_random(state));
}

auto is_life_prop(Game::Map::WorldProp::Type type) -> bool {
  switch (type) {
  case Game::Map::WorldProp::Type::FireCamp:
  case Game::Map::WorldProp::Type::Tent:
  case Game::Map::WorldProp::Type::SupplyCart:
  case Game::Map::WorldProp::Type::WeaponRack:
  case Game::Map::WorldProp::Type::Plant:
  case Game::Map::WorldProp::Type::OliveTree:
  case Game::Map::WorldProp::Type::CypressTree:
  case Game::Map::WorldProp::Type::PalmTree:
    return true;
  default:
    return false;
  }
}

struct Errand {
  float x{0.0F};
  float z{0.0F};
  float dwell{3.0F};
  Engine::Core::EntityID focus{0};
  SettlementErrandRole role{SettlementErrandRole::Loiter};

  float focus_x{0.0F};
  float focus_z{0.0F};
};

auto roll_errand_role(std::uint32_t& rng) -> SettlementErrandRole {
  return next_random(rng) < k_labour_chance ? SettlementErrandRole::Labour
                                            : SettlementErrandRole::Loiter;
}

auto errand_at_building(const Engine::Core::World& world,
                        const Engine::Core::TransformComponent& building_transform,
                        Engine::Core::EntityID building_id,
                        std::uint32_t& rng) -> Errand {
  float half_width = 1.5F;
  float half_depth = 1.5F;
  if (const auto* footprint =
          Game::Session::services_for(world).building_collision->find_building(
              building_id);
      footprint != nullptr) {
    half_width = footprint->width * 0.5F;
    half_depth = footprint->depth * 0.5F;
  }

  float const angle = random_range(rng, 0.0F, 6.2831853F);
  float const reach_x =
      half_width + k_building_standoff + random_range(rng, 0.0F, 1.1F);
  float const reach_z =
      half_depth + k_building_standoff + random_range(rng, 0.0F, 1.1F);

  Errand errand;
  errand.x = building_transform.position.x + (std::cos(angle) * reach_x);
  errand.z = building_transform.position.z + (std::sin(angle) * reach_z);
  errand.dwell = random_range(rng, 3.5F, 8.0F);
  errand.focus = building_id;
  errand.focus_x = building_transform.position.x;
  errand.focus_z = building_transform.position.z;
  errand.role = roll_errand_role(rng);
  if (errand.role == SettlementErrandRole::Labour) {
    errand.dwell += k_labour_dwell_bonus;
  }
  return errand;
}

auto errand_at_prop(const QVector3D& prop_position, std::uint32_t& rng) -> Errand {
  float const angle = random_range(rng, 0.0F, 6.2831853F);
  float const reach = k_prop_standoff + random_range(rng, 0.0F, 0.9F);

  Errand errand;
  errand.x = prop_position.x() + (std::cos(angle) * reach);
  errand.z = prop_position.z() + (std::sin(angle) * reach);
  errand.dwell = random_range(rng, 4.0F, 9.5F);
  errand.focus_x = prop_position.x();
  errand.focus_z = prop_position.z();
  errand.role = roll_errand_role(rng);
  if (errand.role == SettlementErrandRole::Labour) {
    errand.dwell += k_labour_dwell_bonus;
  }
  return errand;
}

auto errand_on_the_street(const SettlementResidentComponent& resident,
                          std::uint32_t& rng) -> Errand {
  float const angle = random_range(rng, 0.0F, 6.2831853F);
  float const reach =
      random_range(rng, resident.roam_radius * 0.25F, resident.roam_radius * 0.85F);

  Errand errand;
  errand.x = resident.hearth_x + (std::cos(angle) * reach);
  errand.z = resident.hearth_z + (std::sin(angle) * reach);
  errand.dwell = random_range(rng, 1.8F, 4.5F);

  errand.focus_x = resident.hearth_x;
  errand.focus_z = resident.hearth_z;
  return errand;
}

struct Candidate {
  enum class Kind : std::uint8_t {
    Building,
    Prop,
    Street
  };

  Kind kind{Kind::Street};
  Engine::Core::EntityID entity_id{0};
  QVector3D position;
};

void collect_settlement_candidates(Engine::Core::World& world,
                                   const SettlementResidentComponent& resident,
                                   int owner_id,
                                   std::vector<Candidate>& out) {
  out.clear();

  float const radius_sq = resident.roam_radius * resident.roam_radius;
  for (auto [entity_id, building, unit, transform] :
       world.view<Engine::Core::BuildingComponent,
                  Engine::Core::UnitComponent,
                  Engine::Core::TransformComponent>()) {
    (void)building;
    if (unit.health <= 0 || unit.owner_id != owner_id) {
      continue;
    }
    if (Game::Units::is_wall_network_spawn(unit.spawn_type)) {
      continue;
    }
    float const dx = transform.position.x - resident.hearth_x;
    float const dz = transform.position.z - resident.hearth_z;
    if ((dx * dx) + (dz * dz) > radius_sq) {
      continue;
    }
    out.push_back({Candidate::Kind::Building, entity_id, {}});
  }

  auto const& terrain = *Game::Session::services_for(world).terrain;
  for (auto const& prop : terrain.world_props()) {
    if (!is_life_prop(prop.type)) {
      continue;
    }
    auto const [prop_x, prop_z] = terrain.world_prop_world_xz(prop);
    float const dx = prop_x - resident.hearth_x;
    float const dz = prop_z - resident.hearth_z;
    if ((dx * dx) + (dz * dz) > radius_sq) {
      continue;
    }
    out.push_back({Candidate::Kind::Prop, 0, {prop_x, 0.0F, prop_z}});
  }
}

void face(Engine::Core::TransformComponent& transform, float x, float z) {
  float const dx = x - transform.position.x;
  float const dz = z - transform.position.z;
  if (((dx * dx) + (dz * dz)) < 0.04F) {
    return;
  }

  transform.desired_yaw = std::atan2(dx, dz) * 180.0F / 3.14159265F;
  transform.has_desired_yaw = true;
}

auto find_settlement_anchor(Engine::Core::World& world,
                            int owner_id,
                            float from_x,
                            float from_z,
                            float search_radius) -> std::optional<QVector3D> {
  std::optional<QVector3D> nearest;
  float nearest_distance_sq = search_radius * search_radius;

  for (auto [entity_id, building, unit, transform] :
       world.view<Engine::Core::BuildingComponent,
                  Engine::Core::UnitComponent,
                  Engine::Core::TransformComponent>()) {
    (void)building;
    (void)entity_id;
    if (unit.health <= 0 || unit.owner_id != owner_id ||
        Game::Units::is_wall_network_spawn(unit.spawn_type)) {
      continue;
    }
    float const dx = transform.position.x - from_x;
    float const dz = transform.position.z - from_z;
    float const distance_sq = (dx * dx) + (dz * dz);
    if (distance_sq > nearest_distance_sq) {
      continue;
    }
    nearest_distance_sq = distance_sq;
    nearest = QVector3D(transform.position.x, 0.0F, transform.position.z);
  }

  return nearest;
}

auto is_unclaimed_by_the_player(const Engine::Core::Entity& entity) -> bool {
  if (entity.has_component<Engine::Core::CivilianDeliveryComponent>() ||
      entity.has_component<Engine::Core::PlayerOrderIntentComponent>() ||
      entity.has_component<Engine::Core::AttackTargetComponent>()) {
    return false;
  }
  // A destination nobody is walking to is no errand: a townsman posted half a
  // pace from where he cannot quite stand would otherwise wait there for ever.
  const auto* movement = entity.get_component<Engine::Core::MovementComponent>();
  return movement != nullptr &&
         (!movement->get_has_target() ||
          (movement->get_vx() == 0.0F && movement->get_vz() == 0.0F));
}

// Two neighbours stopping within speaking distance acknowledge one another.
// Only change their facing, leaving both routes and departure times intact.
void look_around_on_arrival(Engine::Core::World& world,
                            const Engine::Core::Entity& entity,
                            int owner,
                            Engine::Core::TransformComponent& transform,
                            const SettlementResidentComponent& resident) {
  auto const& here = transform.position;
  Engine::Core::TransformComponent* neighbour = nullptr;
  constexpr float k_speaking_distance = 2.8F;
  float nearest = k_speaking_distance * k_speaking_distance;
  if (!resident.is_labouring()) {
    world.spatial_index().for_each_in_radius(
        here.x, here.z, k_speaking_distance, [&](auto const& entry) {
          if (entry.id == entity.get_id() || entry.owner_id != owner ||
              entry.health <= 0 ||
              entry.is(Engine::Core::WorldSpatialIndex::k_pending_removal)) {
            return;
          }
          auto const* person = world.get_entity(entry.id);
          auto const* other = world.try_get<SettlementResidentComponent>(entry.id);
          if (other == nullptr || other->released ||
              other->errand != SettlementErrand::Working || other->is_labouring() ||
              person == nullptr || !is_unclaimed_by_the_player(*person)) {
            return;
          }
          const float dx = entry.x - here.x;
          const float dz = entry.z - here.z;
          const float distance = dx * dx + dz * dz;
          if (distance < nearest && distance > 0.36F) {
            neighbour = world.try_get<Engine::Core::TransformComponent>(entry.id);
            nearest = distance;
          }
        });
  }
  if (neighbour != nullptr) {
    face(transform, neighbour->position.x, neighbour->position.z);
    face(*neighbour, here.x, here.z);
  } else {
    face(transform, resident.focus_x, resident.focus_z);
  }
}

auto endangers_residents(Game::Units::SpawnType type) -> bool {
  if (type == Game::Units::SpawnType::Wolf) {
    return true;
  }
  return Game::Units::is_combatant_spawn(type);
}

// Bare steel swung in the street clears it, even in their own general's hand.
// Only a led commander: drilling troops and a shifting elephant are the
// ordinary noise of the town.
constexpr float k_startle_radius = 4.0F;

auto swinging_a_blade(const Engine::Core::World& world,
                      Engine::Core::EntityID id) -> bool {
  auto const* action = world.try_get<Engine::Core::RpgCommanderActionComponent>(id);
  return action != nullptr && action->action_running &&
         CombatRules::is_player_driven(
             world.try_get<Engine::Core::CommanderComponent>(id));
}

auto nearest_danger(const Engine::Core::World& world,
                    int resident_owner_id,
                    float x,
                    float z,
                    float radius) -> std::optional<QVector3D> {
  auto const& owners = *Game::Session::services_for(world).owners;
  std::optional<QVector3D> nearest;
  float nearest_distance_sq = radius * radius;
  world.spatial_index().for_each_in_radius(
      x, z, radius, [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
        float const dx = entry.x - x;
        float const dz = entry.z - z;
        float const distance_sq = (dx * dx) + (dz * dz);
        auto const* unit = world.try_get<Engine::Core::UnitComponent>(entry.id);
        if (distance_sq > nearest_distance_sq || unit == nullptr || unit->health <= 0) {
          return;
        }
        bool const hostile = endangers_residents(unit->spawn_type) &&
                             owners.are_enemies(resident_owner_id, unit->owner_id);
        if (!hostile && (distance_sq > k_startle_radius * k_startle_radius ||
                         !swinging_a_blade(world, entry.id))) {
          return;
        }
        nearest_distance_sq = distance_sq;
        nearest = QVector3D(entry.x, 0.0F, entry.z);
      });
  return nearest;
}

void rest_briefly(SettlementResidentComponent& resident) {
  resident.errand = SettlementErrand::Working;
  resident.role = SettlementErrandRole::Loiter;
  resident.work_elapsed = 0.0F;
  resident.errand_remaining = random_range(resident.rng_state, 1.0F, 3.0F);
}

void run_from(Engine::Core::World& world,
              Engine::Core::Entity& entity,
              const Engine::Core::TransformComponent& transform,
              SettlementResidentComponent& resident,
              const QVector3D& danger) {
  float away_x = transform.position.x - danger.x();
  float away_z = transform.position.z - danger.z();
  float const length_sq = (away_x * away_x) + (away_z * away_z);
  if (length_sq < 0.01F) {
    away_x = 1.0F;
    away_z = 0.0F;
  } else {
    float const length = std::sqrt(length_sq);
    away_x /= length;
    away_z /= length;
  }

  float const hearth_dx = resident.hearth_x - transform.position.x;
  float const hearth_dz = resident.hearth_z - transform.position.z;
  float const hearth_length =
      std::sqrt((hearth_dx * hearth_dx) + (hearth_dz * hearth_dz));

  if (hearth_length > 1.0F && (((hearth_dx / hearth_length) * away_x) +
                               ((hearth_dz / hearth_length) * away_z)) > 0.0F) {

    away_x = ((away_x + (hearth_dx / hearth_length)) * 0.5F);
    away_z = ((away_z + (hearth_dz / hearth_length)) * 0.5F);
    float const blended = std::sqrt((away_x * away_x) + (away_z * away_z));
    if (blended > 0.01F) {
      away_x /= blended;
      away_z /= blended;
    }
  }

  QVector3D const destination = NavGrid::snap_to_walkable_ground(QVector3D(
      transform.position.x + (away_x * SettlementLifeSystem::k_flee_distance),
      0.0F,
      transform.position.z + (away_z * SettlementLifeSystem::k_flee_distance)));

  resident.errand = SettlementErrand::Fleeing;
  resident.errand_x = destination.x();
  resident.errand_z = destination.z();
  resident.errand_remaining = SettlementLifeSystem::k_flee_leg_seconds;

  CommandService::MoveOptions options;
  options.kind = MoveOrderKind::ScriptedMove;
  CommandService::move_unit(world, entity.get_id(), destination, options);
}

void adopt_idle_civilians(Engine::Core::World& world) {
  for (auto [entity, unit_ref, transform_ref] :
       world.entity_view<Engine::Core::UnitComponent,
                         Engine::Core::TransformComponent>()) {
    auto const* unit = &unit_ref;
    auto const* transform = &transform_ref;
    if (unit->spawn_type != Game::Units::SpawnType::Civilian || unit->health <= 0) {
      continue;
    }
    if (entity.has_component<SettlementResidentComponent>()) {
      continue;
    }
    if (!is_unclaimed_by_the_player(entity)) {
      continue;
    }

    auto const anchor = find_settlement_anchor(world,
                                               unit->owner_id,
                                               transform->position.x,
                                               transform->position.z,
                                               SettlementLifeSystem::k_adoption_radius);
    if (!anchor.has_value()) {
      continue;
    }

    auto* resident = entity.add_component<SettlementResidentComponent>();
    if (resident == nullptr) {
      continue;
    }
    resident->hearth_x = anchor->x();
    resident->hearth_z = anchor->z();
    resident->hearth_assigned = true;
    resident->roam_radius = SettlementLifeSystem::k_adopted_roam_radius;
  }
}

} // namespace

auto SettlementLifeSystem::capture_checkpoint() const -> QJsonArray {
  return Game::CheckpointValues::write(m_adoption_cooldown, m_alarm_cooldown);
}

auto SettlementLifeSystem::restore_checkpoint(const QJsonArray& state) -> bool {
  return Game::CheckpointValues::read(state, m_adoption_cooldown, m_alarm_cooldown);
}

void SettlementLifeSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }

  m_adoption_cooldown -= delta_time;
  if (m_adoption_cooldown <= 0.0F) {
    m_adoption_cooldown = k_adoption_interval;
    adopt_idle_civilians(*world);
  }

  if (world->entities_with<SettlementResidentComponent>().empty()) {
    return;
  }

  m_alarm_cooldown -= delta_time;
  bool const alarm_due = m_alarm_cooldown <= 0.0F;
  if (alarm_due) {
    m_alarm_cooldown = k_alarm_interval;
    world->spatial_index().refresh(*world);
  }

  std::vector<Candidate> candidates;
  // Reserve destinations lazily on ticks when somebody picks a new errand.
  // Counting walkers too keeps a whole crowd from choosing the same spot.
  std::set<std::pair<int, int>> stops;
  bool stops_listed = false;
  const auto claim_stop = [&](const QVector3D& place) {
    if (!stops_listed) {
      for (auto [id, other] : world->view<const SettlementResidentComponent>()) {
        (void)id;
        if (!other.released && (other.errand == SettlementErrand::WalkingTo ||
                                other.errand == SettlementErrand::Working)) {
          auto const cell = NavGrid::world_to_grid(other.errand_x, other.errand_z);
          stops.emplace(cell.x, cell.y);
        }
      }
      stops_listed = true;
    }
    auto const cell = NavGrid::world_to_grid(place.x(), place.z());
    return stops.emplace(cell.x, cell.y).second;
  };

  for (auto [entity_ref, resident_ref, unit_ref, transform_ref, movement_ref] :
       world->entity_view<SettlementResidentComponent,
                          Engine::Core::UnitComponent,
                          Engine::Core::TransformComponent,
                          Engine::Core::MovementComponent>()) {
    Engine::Core::Entity* entity = &entity_ref;
    auto* resident = &resident_ref;
    auto* unit = &unit_ref;
    auto* transform = &transform_ref;
    auto* movement = &movement_ref;

    if (unit->health <= 0) {

      resident->errand = SettlementErrand::Settling;
      resident->role = SettlementErrandRole::Loiter;
      resident->work_elapsed = 0.0F;
      resident->focus_id = 0;
      continue;
    }

    if (resident->released) {
      continue;
    }

    bool const claimed_by_the_player =
        entity->has_component<Engine::Core::CivilianDeliveryComponent>() ||
        entity->has_component<Engine::Core::PlayerOrderIntentComponent>();
    if (claimed_by_the_player) {
      resident->errand = SettlementErrand::Settling;
      resident->role = SettlementErrandRole::Loiter;
      resident->focus_id = 0;
      resident->work_elapsed = 0.0F;

      resident->hearth_assigned = false;

      if (alarm_due) {
        auto const danger = nearest_danger(*world,
                                           unit->owner_id,
                                           transform->position.x,
                                           transform->position.z,
                                           k_alarm_radius);
        if (danger.has_value()) {
          run_from(*world, *entity, *transform, *resident, *danger);
        }
      }
      continue;
    }

    if (resident->rng_state == 0U) {
      auto seed = entity->get_id();
      resident->rng_state =
          static_cast<std::uint32_t>(Game::Session::splitmix64(seed)) | 1U;
      resident->think_cooldown = random_range(resident->rng_state, 0.2F, 5.0F);
    }

    if (!resident->hearth_assigned) {
      auto const anchor = find_settlement_anchor(*world,
                                                 unit->owner_id,
                                                 transform->position.x,
                                                 transform->position.z,
                                                 k_adoption_radius);
      resident->hearth_x = anchor.has_value() ? anchor->x() : transform->position.x;
      resident->hearth_z = anchor.has_value() ? anchor->z() : transform->position.z;
      resident->hearth_assigned = true;
    }

    auto const* attack_target =
        entity->get_component<Engine::Core::AttackTargetComponent>();
    bool const fighting = (attack_target != nullptr) && attack_target->target_id != 0;

    if (alarm_due && !fighting) {
      bool const already_fleeing = resident->errand == SettlementErrand::Fleeing;
      auto const danger =
          nearest_danger(*world,
                         unit->owner_id,
                         transform->position.x,
                         transform->position.z,
                         already_fleeing ? k_all_clear_radius : k_alarm_radius);

      if (already_fleeing) {
        resident->errand_remaining -= k_alarm_interval;
      }
      if (danger.has_value()) {
        resident->role = SettlementErrandRole::Loiter;
        resident->work_elapsed = 0.0F;
        resident->focus_id = 0;

        if (!already_fleeing || resident->errand_remaining <= 0.0F ||
            !movement->get_has_target()) {
          run_from(*world, *entity, *transform, *resident, *danger);
        }
        continue;
      }

      // A fright outlasts the blow that gave it: he runs his leg to the end.
      if (already_fleeing && resident->errand_remaining <= 0.0F) {
        resident->errand = SettlementErrand::Settling;
        resident->think_cooldown = 0.0F;
      }
    }

    if (fighting) {
      resident->errand = SettlementErrand::Settling;
      resident->role = SettlementErrandRole::Loiter;
      resident->focus_id = 0;
      resident->work_elapsed = 0.0F;
      continue;
    }

    if (resident->errand == SettlementErrand::Fleeing) {
      continue;
    }

    if (resident->is_labouring()) {
      resident->work_elapsed += delta_time;
    }

    resident->think_cooldown -= delta_time;
    if (resident->think_cooldown > 0.0F) {
      continue;
    }
    resident->think_cooldown = k_think_interval;

    float const dx = resident->errand_x - transform->position.x;
    float const dz = resident->errand_z - transform->position.z;
    float const distance_sq = (dx * dx) + (dz * dz);

    bool pick_new_errand = false;
    switch (resident->errand) {
    case SettlementErrand::Settling:
      pick_new_errand = true;
      break;
    case SettlementErrand::WalkingTo:
      resident->errand_remaining -= k_think_interval;
      if (distance_sq <= k_arrival_radius * k_arrival_radius) {
        movement->stop();
        resident->errand = SettlementErrand::Working;
        resident->errand_remaining = resident->planned_dwell;
        resident->work_elapsed = 0.0F;
        look_around_on_arrival(*world, *entity, unit->owner_id, *transform, *resident);
      } else if (!movement->get_has_target()) {
        rest_briefly(*resident);
      } else if (resident->errand_remaining <= 0.0F) {
        pick_new_errand = true;
      }
      break;
    case SettlementErrand::Working:
      resident->errand_remaining -= k_think_interval;
      if (resident->errand_remaining <= 0.0F) {
        pick_new_errand = true;
      }
      break;
    case SettlementErrand::Fleeing:
      break;
    }

    if (!pick_new_errand) {
      continue;
    }

    collect_settlement_candidates(*world, *resident, unit->owner_id, candidates);

    Errand chosen;
    QVector3D destination;
    bool has_choice = false;
    for (int attempt = 0; attempt < k_pick_attempts && !has_choice; ++attempt) {

      bool const use_candidate =
          !candidates.empty() && next_random(resident->rng_state) < 0.7F;
      Errand proposal;
      if (use_candidate) {
        auto const index = static_cast<std::size_t>(
            next_random(resident->rng_state) * static_cast<float>(candidates.size()));
        auto const& candidate = candidates[std::min(index, candidates.size() - 1)];
        if (candidate.kind == Candidate::Kind::Building) {
          if (candidate.entity_id == resident->focus_id) {
            continue;
          }
          auto* building = world->get_entity(candidate.entity_id);
          auto* building_transform =
              building != nullptr
                  ? building->get_component<Engine::Core::TransformComponent>()
                  : nullptr;
          if (building_transform == nullptr) {
            continue;
          }
          proposal = errand_at_building(
              *world, *building_transform, candidate.entity_id, resident->rng_state);
        } else {
          proposal = errand_at_prop(candidate.position, resident->rng_state);
        }
      } else {
        proposal = errand_on_the_street(*resident, resident->rng_state);
      }

      destination =
          NavGrid::snap_to_walkable_ground(QVector3D(proposal.x, 0.0F, proposal.z));
      float const step_x = destination.x() - transform->position.x;
      float const step_z = destination.z() - transform->position.z;
      if ((step_x * step_x) + (step_z * step_z) <
              k_min_errand_distance * k_min_errand_distance ||
          !claim_stop(destination)) {
        continue;
      }
      chosen = proposal;
      has_choice = true;
    }

    if (!has_choice) {
      rest_briefly(*resident);
      continue;
    }

    resident->errand = SettlementErrand::WalkingTo;
    resident->role = chosen.role;
    resident->focus_id = chosen.focus;
    resident->errand_x = destination.x();
    resident->errand_z = destination.z();
    resident->focus_x = chosen.focus_x;
    resident->focus_z = chosen.focus_z;
    resident->planned_dwell = chosen.dwell;
    resident->work_elapsed = 0.0F;

    float const travel_x = destination.x() - transform->position.x;
    float const travel_z = destination.z() - transform->position.z;
    float const travel_distance =
        std::sqrt((travel_x * travel_x) + (travel_z * travel_z));
    resident->errand_remaining = std::max(
        k_min_travel_allowance, travel_distance * k_travel_allowance_per_metre);

    CommandService::MoveOptions options;
    options.kind = MoveOrderKind::ScriptedMove;
    CommandService::move_unit(*world, entity->get_id(), destination, options);
  }
}

} // namespace Game::Systems
