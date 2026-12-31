#include "ai_snapshot_builder.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "../../core/ambient_session.h"
#include "../../core/component_combat.h"
#include "../../core/component_commander.h"
#include "../../core/component_economy.h"
#include "../../core/duellist.h"
#include "../../core/world.h"
#include "../../game_config.h"
#include "../../map/terrain_service.h"
#include "../../session/session_context.h"
#include "../../units/squad.h"
#include "../combat_system/target_rules.h"
#include "../economy/nation_economy_system.h"
#include "../nation_registry.h"
#include "../navigation/gate_service.h"
#include "../navigation/nav_grid.h"
#include "../navigation/navigation_service.h"
#include "../navigation/pathfinding.h"
#include "../owner_queries.h"
#include "../owner_registry.h"
#include "../player_resource_registry.h"
#include "../undead_awakening_system.h"
#include "ai_utils.h"
#include "systems/ai_system/ai_types.h"

namespace {

constexpr std::size_t k_sealed_search_cells = 6000U;
constexpr int k_sealed_seed_reach = 3;

struct VisionSource {
  float x = 0.0F;
  float y = 0.0F;
  float z = 0.0F;
  float radius_sq = 0.0F;
};

constexpr float k_min_building_vision_range = 18.0F;

class GarrisonOwners {
public:
  explicit GarrisonOwners(const Game::Systems::NationRegistry& nations)
      : m_nations(&nations) {}

  [[nodiscard]] auto holds_ground(int owner_id) -> bool {
    auto known = m_resolved.find(owner_id);
    if (known != m_resolved.end()) {
      return known->second;
    }
    const auto* nation = m_nations->get_nation_for_player(owner_id);
    const bool garrison = nation != nullptr && !nation->has_economy;
    m_resolved.emplace(owner_id, garrison);
    return garrison;
  }

private:
  const Game::Systems::NationRegistry* m_nations;
  std::unordered_map<int, bool> m_resolved;
};

void collect_ally_calls(const Engine::Core::World& world,
                        const std::vector<Engine::Core::Entity*>& allied_units,
                        Game::Systems::AI::AISnapshot& snapshot) {
  using Game::Systems::AI::AllyCall;
  struct Seat {
    float x;
    float z;
  };
  std::unordered_map<int, std::vector<Seat>> seats;
  for (auto* entity : allied_units) {
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(entity->get_id());
    const auto* transform =
        world.try_get<Engine::Core::TransformComponent>(entity->get_id());
    if (unit != nullptr && transform != nullptr &&
        unit->spawn_type == Game::Units::SpawnType::Barracks) {
      seats[unit->owner_id].push_back({transform->position.x, transform->position.z});
    }
  }

  const float threat_sq = Game::Systems::AI::k_ally_base_threat_radius *
                          Game::Systems::AI::k_ally_base_threat_radius;
  for (const auto& [owner, owner_seats] : seats) {
    for (const auto& seat : owner_seats) {
      int threat = 0;
      for (const auto& enemy : snapshot.visible_enemies) {
        if (enemy.is_building || enemy.health <= 0 ||
            !Game::Systems::AI::is_war_contact(enemy)) {
          continue;
        }
        const float dx = enemy.pos_x - seat.x;
        const float dz = enemy.pos_z - seat.z;
        if (dx * dx + dz * dz <= threat_sq) {
          ++threat;
        }
      }
      if (threat >= Game::Systems::AI::k_ally_base_threat_minimum) {
        snapshot.allies_under_attack.push_back(AllyCall{owner, seat.x, seat.z, threat});
      }
    }
  }

  struct Front {
    float x = 0.0F;
    float z = 0.0F;
    int count = 0;
  };
  std::unordered_map<int, Front> fronts;
  const float home_sq = Game::Systems::AI::k_ally_front_from_home *
                        Game::Systems::AI::k_ally_front_from_home;
  for (auto* entity : allied_units) {
    const auto id = entity->get_id();
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    const auto* transform = world.try_get<Engine::Core::TransformComponent>(id);
    const auto* attack = world.try_get<Engine::Core::AttackTargetComponent>(id);
    if (unit == nullptr || transform == nullptr || attack == nullptr ||
        attack->target_id == 0 || Game::Units::is_building_spawn(unit->spawn_type) ||
        Game::Units::combat_role(unit->spawn_type) ==
            Game::Units::CombatRole::Noncombatant) {
      continue;
    }
    bool near_home = false;
    if (const auto it = seats.find(unit->owner_id); it != seats.end()) {
      for (const auto& seat : it->second) {
        const float dx = transform->position.x - seat.x;
        const float dz = transform->position.z - seat.z;
        near_home = near_home || dx * dx + dz * dz <= home_sq;
      }
    }
    if (near_home) {
      continue;
    }
    auto& front = fronts[unit->owner_id];
    front.x += transform->position.x;
    front.z += transform->position.z;
    ++front.count;
  }
  for (const auto& [owner, front] : fronts) {
    if (front.count < Game::Systems::AI::k_ally_front_minimum) {
      continue;
    }
    const float inv = 1.0F / static_cast<float>(front.count);
    snapshot.ally_attacks.push_back(
        AllyCall{owner, front.x * inv, front.z * inv, front.count});
  }
}

auto collect_vision_sources(const std::vector<Engine::Core::Entity*>& entities)
    -> std::vector<VisionSource> {
  std::vector<VisionSource> sources;
  sources.reserve(entities.size());

  for (auto* entity : entities) {
    if (entity == nullptr) {
      continue;
    }

    auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    if ((unit == nullptr) || (transform == nullptr) || unit->health <= 0) {
      continue;
    }

    float vision_range = unit->vision_range;
    if (entity->has_component<Engine::Core::BuildingComponent>()) {
      vision_range = std::max(vision_range, k_min_building_vision_range);
    }

    if (vision_range <= 0.0F) {
      continue;
    }

    sources.push_back({transform->position.x,
                       0.0F,
                       transform->position.z,
                       vision_range * vision_range});
  }

  return sources;
}

class PointGrid {
public:
  explicit PointGrid(float cell_size)
      : m_cell(std::max(cell_size, 1.0F)) {}

  void insert(float x, float z, std::size_t index) {
    m_cells[pack(cell_of(x), cell_of(z))].push_back(index);
  }

  template <typename Fn>
  auto any_near(float x, float z, Fn&& fn) const -> bool {
    const int center_x = cell_of(x);
    const int center_z = cell_of(z);
    for (int dz = -1; dz <= 1; ++dz) {
      for (int dx = -1; dx <= 1; ++dx) {
        const auto found = m_cells.find(pack(center_x + dx, center_z + dz));
        if (found == m_cells.end()) {
          continue;
        }
        for (const std::size_t index : found->second) {
          if (fn(index)) {
            return true;
          }
        }
      }
    }
    return false;
  }

private:
  [[nodiscard]] auto cell_of(float value) const -> int {
    return static_cast<int>(std::floor(value / m_cell));
  }
  static auto pack(int x, int z) -> std::int64_t {
    return (static_cast<std::int64_t>(x) << 32) ^ static_cast<std::uint32_t>(z);
  }

  float m_cell;
  std::unordered_map<std::int64_t, std::vector<std::size_t>> m_cells;
};

auto build_vision_grid(const std::vector<VisionSource>& sources) -> PointGrid {
  float widest = 1.0F;
  for (const auto& source : sources) {
    widest = std::max(widest, std::sqrt(source.radius_sq));
  }
  PointGrid grid(widest);
  for (std::size_t index = 0; index < sources.size(); ++index) {
    grid.insert(sources[index].x, sources[index].z, index);
  }
  return grid;
}

auto is_visible_to_sources(const Engine::Core::TransformComponent& transform,
                           const std::vector<VisionSource>& sources,
                           const PointGrid& grid) -> bool {
  const float x = transform.position.x;
  const float z = transform.position.z;
  return grid.any_near(x, z, [&](std::size_t index) {
    const VisionSource& source = sources[index];
    const float dx = x - source.x;
    const float dz = z - source.z;
    return (dx * dx + dz * dz) <= source.radius_sq;
  });
}

struct HostileGate {
  float x{0.0F};
  float z{0.0F};
  Game::Systems::GateService::GateExtent extent;
};

auto hostile_gates(const Engine::Core::World& world,
                   const Game::Systems::AI::AISnapshot& snapshot)
    -> std::vector<HostileGate> {
  std::vector<HostileGate> gates;
  auto collect = [&](const Game::Systems::AI::ContactSnapshot& contact) {
    if (contact.spawn_type != Game::Units::SpawnType::WallGate) {
      return;
    }
    const auto* transform = world.try_get<Engine::Core::TransformComponent>(contact.id);
    const float rotation = transform != nullptr ? transform->rotation.y : 0.0F;
    gates.push_back({contact.pos_x,
                     contact.pos_z,
                     Game::Systems::GateService::structure_extent(rotation)});
  };
  std::for_each(
      snapshot.visible_enemies.begin(), snapshot.visible_enemies.end(), collect);
  std::for_each(snapshot.strategic_objectives.begin(),
                snapshot.strategic_objectives.end(),
                collect);
  return gates;
}

auto objective_is_sealed(Game::Systems::Pathfinding& pathfinder,
                         const std::vector<HostileGate>& gates,
                         float from_x,
                         float from_z,
                         float objective_x,
                         float objective_z,
                         int origin_reach = 1) -> bool {
  using Game::Systems::Point;
  auto const origin = pathfinder.world_to_grid(from_x, from_z);
  auto const target = pathfinder.world_to_grid(objective_x, objective_z);
  auto const open = [&](const Point& cell) {
    if (!pathfinder.is_walkable(cell.x, cell.y)) {
      return false;
    }
    QVector3D const world = pathfinder.grid_to_world(cell);
    return std::none_of(gates.begin(), gates.end(), [&](const HostileGate& gate) {
      return std::abs(world.x() - gate.x) <= gate.extent.half_x &&
             std::abs(world.z() - gate.z) <= gate.extent.half_z;
    });
  };

  std::vector<Point> frontier;
  std::unordered_set<std::uint64_t> seen;
  auto const key = [](const Point& cell) {
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(cell.x)) << 32U) |
           static_cast<std::uint32_t>(cell.y);
  };
  for (int dz = -k_sealed_seed_reach; dz <= k_sealed_seed_reach; ++dz) {
    for (int dx = -k_sealed_seed_reach; dx <= k_sealed_seed_reach; ++dx) {
      Point const cell{target.x + dx, target.y + dz};
      if (open(cell) && seen.insert(key(cell)).second) {
        frontier.push_back(cell);
      }
    }
  }
  while (!frontier.empty()) {
    if (seen.size() > k_sealed_search_cells) {
      return false;
    }
    Point const cell = frontier.back();
    frontier.pop_back();
    if (std::abs(cell.x - origin.x) <= origin_reach &&
        std::abs(cell.y - origin.y) <= origin_reach) {
      return false;
    }
    for (auto const& step : {Point{1, 0}, Point{-1, 0}, Point{0, 1}, Point{0, -1}}) {
      Point const next{cell.x + step.x, cell.y + step.y};
      if (open(next) && seen.insert(key(next)).second) {
        frontier.push_back(next);
      }
    }
  }
  return !seen.empty();
}

} // namespace

namespace Game::Systems::AI {

void AISnapshotBuilder::attach_nation(AISnapshot& snapshot,
                                      int ai_owner_id,
                                      const Game::Systems::NationRegistry& nations) {
  const auto* nation = nations.get_nation_for_player(ai_owner_id);
  if (nation != nullptr) {
    snapshot.nation = std::make_shared<const Game::Systems::Nation>(*nation);
  }
}

auto AISnapshotBuilder::build(const Engine::Core::World& world,
                              int ai_owner_id,
                              KnownObjectives* known) -> AISnapshot {
  auto& session = Game::Session::session_for(world);
  AISnapshot snapshot;
  snapshot.player_id = ai_owner_id;
  snapshot.skirmish = session.rules().mode == Game::Session::MatchMode::Skirmish;
  snapshot.resources = session.economy().get_all(ai_owner_id);
  snapshot.has_resource_snapshot = true;

  const auto* nation = session.nations().get_nation_for_player(ai_owner_id);
  const bool collect_defense_anchors = nation != nullptr && !nation->has_economy;
  std::vector<QVector3D> vein_sites;

  auto& terrain_service = session.terrain();
  for (const auto& prop : terrain_service.world_props()) {
    if (Game::Map::is_harvestable_world_prop_type(prop.type)) {
      const QVector3D position = terrain_service.world_prop_world_position(prop);
      snapshot.resource_nodes.push_back(
          {prop.id,
           prop.type,
           position.x(),
           position.z(),
           terrain_service.is_world_prop_reserved(prop.id),
           prop.scale});
    } else if (prop.type == Game::Map::WorldProp::Type::CursedGoldVein) {
      vein_sites.push_back(terrain_service.world_prop_world_position(prop));
    } else if (collect_defense_anchors &&
               (prop.type == Game::Map::WorldProp::Type::Ruins ||
                prop.type == Game::Map::WorldProp::Type::MagicShrine)) {
      ContactSnapshot anchor;
      anchor.id = static_cast<Engine::Core::EntityID>(prop.id);
      anchor.pos_x = prop.x;
      anchor.pos_y = 0.0F;
      anchor.pos_z = prop.z;
      anchor.health = 1;
      anchor.max_health = 1;
      snapshot.defense_anchors.push_back(std::move(anchor));
    }
  }

  auto friendlies = world.get_units_owned_by(ai_owner_id);
  GarrisonOwners garrison_owners(session.nations());
  attach_nation(snapshot, ai_owner_id, session.nations());
  snapshot.max_troops_per_player =
      Game::GameConfig::instance().get_max_troops_per_player();
  snapshot.troop_count =
      Game::Systems::authoritative_troop_count_for(world, ai_owner_id);
  if (const auto* height_map =
          terrain_service.is_initialized() ? terrain_service.get_height_map() : nullptr;
      height_map != nullptr && height_map->get_width() > 0 &&
      height_map->get_height() > 0) {
    const float tile = height_map->get_tile_size();
    const float half_w = static_cast<float>(height_map->get_width()) * 0.5F - 0.5F;
    const float half_h = static_cast<float>(height_map->get_height()) * 0.5F - 0.5F;
    snapshot.has_map_bounds = true;
    snapshot.map_min_x = -half_w * tile;
    snapshot.map_max_x = half_w * tile;
    snapshot.map_min_z = -half_h * tile;
    snapshot.map_max_z = half_h * tile;
  }
  std::vector<Engine::Core::Entity*> allied_units;
  for (auto* entity : world.get_units_not_owned_by(ai_owner_id)) {
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(entity->get_id());
    if (unit != nullptr && unit->health > 0 &&
        session.owners().are_allies(ai_owner_id, unit->owner_id)) {
      allied_units.push_back(entity);
    }
  }
  std::vector<Engine::Core::Entity*> sighted_by = friendlies;
  sighted_by.insert(sighted_by.end(), allied_units.begin(), allied_units.end());
  const auto vision_sources = collect_vision_sources(sighted_by);
  const PointGrid vision_grid = build_vision_grid(vision_sources);
  snapshot.friendly_units.reserve(friendlies.size());

  for (auto* entity : friendlies) {
    if (!world.has<Engine::Core::AIControlledComponent>(entity->get_id())) {
      continue;
    }

    const auto* guard_mode =
        world.try_get<Engine::Core::GuardModeComponent>(entity->get_id());
    if ((guard_mode != nullptr) && guard_mode->active && guard_mode->has_guard_target) {
      continue;
    }

    const auto* patrol = world.try_get<Engine::Core::PatrolComponent>(entity->get_id());
    if ((patrol != nullptr) && patrol->patrolling) {
      continue;
    }

    const auto* hold_mode =
        world.try_get<Engine::Core::HoldModeComponent>(entity->get_id());
    if ((hold_mode != nullptr) && hold_mode->active) {
      continue;
    }

    if (world.has<Engine::Core::WallWalkerComponent>(entity->get_id())) {
      if (const auto* place =
              world.try_get<Engine::Core::TransformComponent>(entity->get_id())) {
        snapshot.wall_garrison.push_back({place->position.x, place->position.z});
      }
      continue;
    }

    auto* unit = world.try_get<Engine::Core::UnitComponent>(entity->get_id());
    if (unit == nullptr) {
      continue;
    }

    const auto* assault_wave =
        world.try_get<Engine::Core::AssaultWaveComponent>(entity->get_id());
    const bool is_assault = (assault_wave != nullptr) && assault_wave->active;

    // A champion in the arena fights his own fight. He is no part of an army.
    if (unit->health <= 0 ||
        world.has<Engine::Core::DuellistComponent>(entity->get_id())) {
      continue;
    }

    EntitySnapshot data;
    if (const auto* attack =
            world.try_get<Engine::Core::AttackTargetComponent>(entity->get_id())) {
      data.attack_target_id = attack->target_id;
    }
    data.id = entity->get_id();
    data.spawn_type = unit->spawn_type;
    data.owner_id = unit->owner_id;
    data.health = unit->health;
    data.max_health = unit->max_health;
    data.is_building = world.has<Engine::Core::BuildingComponent>(entity->get_id());
    data.is_commander = world.has<Engine::Core::CommanderComponent>(entity->get_id());
    data.squad_strength = Game::Units::squad_strength(*unit);
    data.squad_establishment = Game::Units::squad_establishment(unit->spawn_type);
    data.is_assault = is_assault;
    data.has_delivery_order =
        world.has<Engine::Core::CivilianDeliveryComponent>(data.id);
    if (const auto* contract =
            world.try_get<Engine::Core::MercenaryContractComponent>(data.id)) {
      data.upkeep_per_minute = contract->upkeep_per_minute;
    }
    if (const auto* crop = world.try_get<Engine::Core::FarmComponent>(data.id);
        crop != nullptr) {
      data.crop_is_ripe =
          crop->ripe() && !world.has<Engine::Core::DismantleSiteComponent>(data.id);
    }
    if (is_assault) {
      data.has_march_target = assault_wave->has_march_target;
      data.march_target_x = assault_wave->march_target_x;
      data.march_target_z = assault_wave->march_target_z;
    }

    if (auto* transform =
            world.try_get<Engine::Core::TransformComponent>(entity->get_id())) {
      data.pos_x = transform->position.x;
      data.pos_y = 0.0F;
      data.pos_z = transform->position.z;
    }

    if (const auto* attack = world.try_get<Engine::Core::AttackComponent>(data.id)) {
      data.fighting_troops = attack->in_melee_lock;
      data.ranged_reach = attack->can_ranged ? attack->range : 0.0F;
    }
    if (const auto* attack_target =
            world.try_get<Engine::Core::AttackTargetComponent>(data.id);
        attack_target != nullptr && attack_target->target_id != 0) {
      const auto* prey =
          world.try_get<Engine::Core::UnitComponent>(attack_target->target_id);
      data.fighting_troops =
          data.fighting_troops ||
          (prey != nullptr && prey->health > 0 &&
           !world.has<Engine::Core::BuildingComponent>(attack_target->target_id));
    }

    if (auto* movement =
            world.try_get<Engine::Core::MovementComponent>(entity->get_id())) {
      data.movement.has_component = true;
      data.movement.has_target = movement->get_has_target();
      auto const& sent_to = movement->get_sent_to();
      data.movement.has_objective = sent_to.has_value();
      data.movement.objective_x = sent_to ? sent_to->x : 0.0F;
      data.movement.objective_z = sent_to ? sent_to->z : 0.0F;
    }

    if (auto* facts =
            world.try_get<Engine::Core::MovementFactsComponent>(entity->get_id())) {
      const auto& stall = facts->progress.stall;
      data.movement.stalled =
          data.movement.has_target &&
          facts->progress.stuck_after(Engine::Core::MovementRecoveryRung::Replan);
      data.movement.objective_abandoned = stall.abandoned();
      data.movement.abandon_count = static_cast<int>(stall.abandon_count);
    }

    if (auto* production =
            world.try_get<Engine::Core::ProductionComponent>(entity->get_id())) {
      data.production.has_component = true;
      data.production.in_progress = production->in_progress;
      data.production.build_time = production->build_time;
      data.production.time_remaining = production->time_remaining;
      data.production.produced_count = production->produced_count;
      data.production.max_units = production->manpower_limit();
      data.production.manpower_available = production->manpower_available;
      data.production.product_type = production->product_type;
      data.production.rally_set = production->rally_set;
      data.production.rally_x = production->rally_x;
      data.production.rally_z = production->rally_z;
      data.production.queue_size =
          static_cast<int>(production->production_queue.size());
      data.production.queued = production->production_queue;
    }

    if (auto* builder_prod =
            world.try_get<Engine::Core::BuilderProductionComponent>(entity->get_id())) {
      data.builder_production.has_component = true;
      data.builder_production.has_construction_site =
          builder_prod->has_construction_site;
      data.builder_production.in_progress = builder_prod->in_progress;
      data.builder_production.at_construction_site = builder_prod->at_construction_site;
      data.builder_production.has_task_target =
          builder_prod->has_task_target || builder_prod->structure_task_entity_id != 0;

      if (builder_prod->structure_task_entity_id != 0) {
        data.builder_production.task_target_id = builder_prod->structure_task_entity_id;
      } else if (builder_prod->has_task_target) {
        data.builder_production.task_target_id = builder_prod->task_target_id;
      }
      if (const auto* carry =
              world.try_get<Engine::Core::ResourceCarryComponent>(data.id);
          carry != nullptr && !carry->empty()) {
        data.builder_production.carrying_load = true;
      }
      data.builder_production.auto_gather = builder_prod->auto_gather;
      data.builder_production.construction_site_x = builder_prod->construction_site_x;
      data.builder_production.construction_site_z = builder_prod->construction_site_z;

      if (builder_prod->has_construction_site) {
        if (const auto raising =
                Game::Units::spawn_typeFromString(builder_prod->product_type);
            raising.has_value() && (Game::Units::is_building_spawn(*raising) ||
                                    Game::Units::is_siege_engine_spawn(*raising))) {
          data.builder_production.raising_a_building = true;
          data.builder_production.building_under_way = *raising;
        }
      }
      if (!builder_prod->has_construction_site && builder_prod->has_active_fault() &&
          builder_prod->fault == Engine::Core::BuilderTaskFault::Unreachable) {
        if (const auto abandoned =
                Game::Units::spawn_typeFromString(builder_prod->product_type);
            abandoned.has_value() && (Game::Units::is_building_spawn(*abandoned) ||
                                      Game::Units::is_siege_engine_spawn(*abandoned))) {
          data.builder_production.gave_up_site_unreachable = true;
        }
      }
    }

    snapshot.friendly_units.push_back(std::move(data));
  }

  // Where his men can stand on a wall.
  const auto& walks = Game::Session::services_for(world).navigation->wall_walks();
  for (const auto& place : walks.places()) {
    if (place.owner_id == ai_owner_id && walks.has_access(place)) {
      const auto lane = place.lane();
      snapshot.wall_posts.push_back({lane.x, lane.z});
    }
  }
  {
    constexpr int k_least_walls_for_a_ward = 8;
    float min_x = std::numeric_limits<float>::max();
    float max_x = std::numeric_limits<float>::lowest();
    float min_z = std::numeric_limits<float>::max();
    float max_z = std::numeric_limits<float>::lowest();
    int walls = 0;
    for (auto [id, unit] : world.view<const Engine::Core::UnitComponent>()) {
      if (unit.owner_id != ai_owner_id || unit.health <= 0 ||
          unit.spawn_type != Game::Units::SpawnType::WallSegment ||
          world.has<Engine::Core::PendingRemovalComponent>(id)) {
        continue;
      }
      if (const auto* at = world.try_get<Engine::Core::TransformComponent>(id)) {
        min_x = std::min(min_x, at->position.x);
        max_x = std::max(max_x, at->position.x);
        min_z = std::min(min_z, at->position.z);
        max_z = std::max(max_z, at->position.z);
        ++walls;
      }
    }
    if (walls >= k_least_walls_for_a_ward) {
      snapshot.has_ward = true;
      snapshot.ward.x = 0.5F * (min_x + max_x);
      snapshot.ward.z = 0.5F * (min_z + max_z);
      snapshot.ward.wall_half_x = 0.5F * (max_x - min_x);
      snapshot.ward.wall_half_z = 0.5F * (max_z - min_z);
    }
  }

  auto enemies = Game::Systems::Combat::collect_hostile_contacts(world, ai_owner_id);
  snapshot.visible_enemies.reserve(enemies.size());
  snapshot.strategic_objectives.reserve(enemies.size());
  if (const auto* undead = world.get_system<Game::Systems::UndeadAwakeningSystem>()) {
    snapshot.sepulcher_expansion_enabled = undead->expansion_enabled();
    snapshot.sepulcher_dragon_reserved =
        nation != nullptr && nation->id == Game::Systems::NationID::IronSepulcher &&
        undead->reserves_iron_dragon(ai_owner_id);
  }

  if (!vein_sites.empty()) {
    constexpr float k_anchor_reach = 3.0F;
    auto note_vein = [&](Engine::Core::Entity* entity) {
      const auto* unit = world.try_get<Engine::Core::UnitComponent>(entity->get_id());
      const auto* transform =
          world.try_get<Engine::Core::TransformComponent>(entity->get_id());
      if (unit == nullptr || transform == nullptr || unit->health <= 0 ||
          unit->spawn_type != Game::Units::SpawnType::Barracks) {
        return;
      }
      for (const auto& site : vein_sites) {
        if (distance_squared(transform->position.x,
                             0.0F,
                             transform->position.z,
                             site.x(),
                             0.0F,
                             site.z()) <= k_anchor_reach * k_anchor_reach) {
          snapshot.gold_veins.push_back({.anchor_id = entity->get_id(),
                                         .owner_id = unit->owner_id,
                                         .pos_x = transform->position.x,
                                         .pos_z = transform->position.z});
          return;
        }
      }
    };
    for (auto* entity : friendlies) {
      note_vein(entity);
    }
    for (auto* entity : enemies) {
      note_vein(entity);
    }
  }

  std::unordered_set<Engine::Core::EntityID> hostile_now;
  if (known != nullptr) {
    hostile_now.reserve(enemies.size());
  }

  for (auto* entity : enemies) {
    auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    if ((unit == nullptr) || unit->health <= 0) {
      continue;
    }

    auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    if (transform == nullptr) {
      continue;
    }

    const bool is_building = entity->has_component<Engine::Core::BuildingComponent>();
    const bool is_commander = entity->has_component<Engine::Core::CommanderComponent>();
    const auto* cover = entity->get_component<Engine::Core::ForestCoverComponent>();
    const bool visible =
        is_visible_to_sources(*transform, vision_sources, vision_grid) &&
        (cover == nullptr || !cover->hidden_from(ai_owner_id));

    if (is_building || is_commander) {
      if (known != nullptr) {
        hostile_now.insert(entity->get_id());
      }

      if (visible) {
        ContactSnapshot objective;
        objective.id = entity->get_id();
        objective.owner_id = unit->owner_id;
        objective.is_building = is_building;
        objective.pos_x = transform->position.x;
        objective.pos_y = 0.0F;
        objective.pos_z = transform->position.z;
        objective.health = unit->health;
        objective.max_health = unit->max_health;
        objective.spawn_type = unit->spawn_type;
        objective.holds_ground = garrison_owners.holds_ground(unit->owner_id);
        if (known != nullptr) {
          (*known)[objective.id] = objective;
        }
        snapshot.strategic_objectives.push_back(std::move(objective));
      } else if (known != nullptr) {

        const auto remembered = known->find(entity->get_id());
        if (remembered != known->end()) {
          snapshot.strategic_objectives.push_back(remembered->second);
        }
      }
    }

    if (!visible) {
      continue;
    }

    ContactSnapshot contact;
    contact.id = entity->get_id();
    contact.owner_id = unit->owner_id;
    contact.is_building = is_building;
    contact.pos_x = transform->position.x;
    contact.pos_y = 0.0F;
    contact.pos_z = transform->position.z;

    contact.health = unit->health;
    contact.max_health = unit->max_health;
    contact.spawn_type = unit->spawn_type;
    bool unit_holds_ground = garrison_owners.holds_ground(unit->owner_id);
    if (unit_holds_ground && !is_building) {
      const auto eid = entity->get_id();
      const auto* guard = world.try_get<Engine::Core::GuardModeComponent>(eid);
      const bool on_guard =
          guard != nullptr && guard->active && guard->has_guard_target;
      const auto* atk = world.try_get<Engine::Core::AttackTargetComponent>(eid);
      const auto* mv = world.try_get<Engine::Core::MovementComponent>(eid);
      if (!on_guard && ((atk != nullptr && atk->target_id != 0) ||
                        (mv != nullptr && mv->get_has_target()))) {
        unit_holds_ground = false;
      }
    }
    contact.holds_ground = unit_holds_ground;
    if (auto const* commander =
            world.try_get<Engine::Core::CommanderComponent>(contact.id)) {
      contact.player_driven = commander->fpv_controlled;
    }

    snapshot.visible_enemies.push_back(std::move(contact));
  }

  if (known != nullptr) {
    std::erase_if(*known, [&hostile_now](const auto& entry) {
      return !hostile_now.contains(entry.first);
    });
  }

  const float engaged_radius_sq =
      Game::Systems::AI::k_engaged_radius * Game::Systems::AI::k_engaged_radius;
  PointGrid engagement_grid(Game::Systems::AI::k_engaged_radius);
  for (std::size_t index = 0; index < snapshot.visible_enemies.size(); ++index) {
    const auto& enemy = snapshot.visible_enemies[index];
    if (enemy.is_building) {
      continue;
    }
    engagement_grid.insert(enemy.pos_x, enemy.pos_z, index);
  }
  if (auto* pathfinder = Game::Systems::NavGrid::get_pathfinder()) {
    snapshot.navigation_revision = pathfinder->navigation_revision();
    std::vector<HostileGate> gates;
    bool gates_collected = false;
    for (auto& friendly : snapshot.friendly_units) {
      if (!friendly.has_march_target) {
        continue;
      }
      if (!gates_collected) {
        gates = hostile_gates(world, snapshot);
        gates_collected = true;
      }
      friendly.march_target_reachable = !objective_is_sealed(*pathfinder,
                                                             gates,
                                                             friendly.pos_x,
                                                             friendly.pos_z,
                                                             friendly.march_target_x,
                                                             friendly.march_target_z);
    }
  }
  if (nation != nullptr && nation->id == Game::Systems::NationID::IronSepulcher &&
      snapshot.sepulcher_expansion_enabled) {
    std::vector<std::pair<float, float>> shrine_positions;
    for (const auto& friendly : snapshot.friendly_units) {
      if (friendly.is_building &&
          friendly.spawn_type == Game::Units::SpawnType::Barracks) {
        shrine_positions.emplace_back(friendly.pos_x, friendly.pos_z);
      }
    }
    auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
    std::vector<HostileGate> gates;
    bool gates_collected = false;
    constexpr float k_defender_scan_radius_sq = 18.0F * 18.0F;

    for (auto [id, unit, transform, building] :
         world.view<const Engine::Core::UnitComponent,
                    const Engine::Core::TransformComponent,
                    const Engine::Core::BuildingComponent>()) {
      (void)building;
      if (unit.health <= 0 || unit.spawn_type != Game::Units::SpawnType::Barracks ||
          unit.owner_id == ai_owner_id ||
          world.has<Engine::Core::PendingRemovalComponent>(id) ||
          world.has<Engine::Core::DismantleSiteComponent>(id) ||
          is_gold_vein_anchor(snapshot, id)) {
        continue;
      }
      const bool is_neutral = Game::Core::is_neutral_owner(unit.owner_id);
      if (!is_neutral && !session.owners().are_enemies(ai_owner_id, unit.owner_id)) {
        continue;
      }

      CapturableBarracksSnapshot target;
      target.id = id;
      target.owner_id = unit.owner_id;
      target.pos_x = transform.position.x;
      target.pos_z = transform.position.z;
      target.is_neutral = is_neutral;
      if (const auto* cap = world.try_get<Engine::Core::CaptureComponent>(id)) {
        target.capture_blocked = cap->capture_blocked;
      }

      for (const auto* foe : enemies) {
        const auto* foe_unit =
            world.try_get<Engine::Core::UnitComponent>(foe->get_id());
        const auto* foe_tr =
            world.try_get<Engine::Core::TransformComponent>(foe->get_id());
        if (foe_unit == nullptr || foe_tr == nullptr || foe_unit->health <= 0) {
          continue;
        }
        const bool is_combat_defender =
            Game::Units::is_combatant_spawn(foe_unit->spawn_type) ||
            foe_unit->spawn_type == Game::Units::SpawnType::DefenseTower;
        if (!is_combat_defender) {
          continue;
        }
        if (distance_squared(foe_tr->position.x,
                             0.0F,
                             foe_tr->position.z,
                             target.pos_x,
                             0.0F,
                             target.pos_z) <= k_defender_scan_radius_sq) {
          ++target.nearby_hostile_defenders;
        }
      }

      if (pathfinder != nullptr && !shrine_positions.empty()) {
        float best_shrine_x = shrine_positions.front().first;
        float best_shrine_z = shrine_positions.front().second;
        float best_dist_sq = std::numeric_limits<float>::infinity();
        for (const auto& [sx, sz] : shrine_positions) {
          const float d2 =
              distance_squared(sx, 0.0F, sz, target.pos_x, 0.0F, target.pos_z);
          if (d2 < best_dist_sq) {
            best_dist_sq = d2;
            best_shrine_x = sx;
            best_shrine_z = sz;
          }
        }
        if (!gates_collected) {
          gates = hostile_gates(world, snapshot);
          gates_collected = true;
        }
        // Both endpoints are buildings. The expedition leaves the shrine's
        // perimeter, since the shrine blocks its own centre and adjacent tiles.
        target.reachable = !objective_is_sealed(*pathfinder,
                                                gates,
                                                best_shrine_x,
                                                best_shrine_z,
                                                target.pos_x,
                                                target.pos_z,
                                                k_sealed_seed_reach);
      }

      snapshot.capturable_barracks.push_back(target);
    }
    std::sort(snapshot.capturable_barracks.begin(),
              snapshot.capturable_barracks.end(),
              [](const CapturableBarracksSnapshot& a,
                 const CapturableBarracksSnapshot& b) { return a.id < b.id; });
  }

  // Checkpoint locations and allegiance are public map objectives. Only
  // count defenders seen by this seat, never troops hidden by fog.
  if (const auto* economy = world.get_system<NationEconomySystem>();
      snapshot.skirmish && economy != nullptr && economy->has_checkpoints() &&
      !collect_defense_anchors) {
    snapshot.domination = economy->is_domination();
    for (auto [id, unit, position] :
         world.view<const Engine::Core::UnitComponent,
                    const Engine::Core::TransformComponent>()) {
      if (unit.spawn_type != Game::Units::SpawnType::Barracks || unit.health <= 0 ||
          !economy->is_checkpoint(id) ||
          are_friends(&session.owners(), ai_owner_id, unit.owner_id)) {
        continue;
      }
      const auto* cap = world.try_get<Engine::Core::CaptureComponent>(id);
      if (cap != nullptr && cap->capture_blocked) {
        continue;
      }
      CapturableBarracksSnapshot site;
      site.id = id;
      site.owner_id = unit.owner_id;
      site.is_neutral = Game::Core::is_neutral_owner(unit.owner_id);
      site.pos_x = position.position.x;
      site.pos_z = position.position.z;
      for (const auto& enemy : snapshot.visible_enemies) {
        if (enemy.health > 0 && !enemy.is_building && is_war_contact(enemy) &&
            distance_squared(
                enemy.pos_x, 0.0F, enemy.pos_z, site.pos_x, 0.0F, site.pos_z) <=
                144.0F) {
          ++site.nearby_hostile_defenders;
        }
      }
      snapshot.checkpoints.push_back(site);
    }
  }

  collect_ally_calls(world, allied_units, snapshot);

  for (auto& friendly : snapshot.friendly_units) {
    friendly.engagement_resolved = true;
    friendly.engaged = friendly.fighting_troops ||
                       engagement_grid.any_near(
                           friendly.pos_x, friendly.pos_z, [&](std::size_t index) {
                             const auto& enemy = snapshot.visible_enemies[index];
                             const float dx = enemy.pos_x - friendly.pos_x;
                             const float dy = enemy.pos_y - friendly.pos_y;
                             const float dz = enemy.pos_z - friendly.pos_z;
                             return (dx * dx + dy * dy + dz * dz) <= engaged_radius_sq;
                           });
  }

  return snapshot;
}

} // namespace Game::Systems::AI
