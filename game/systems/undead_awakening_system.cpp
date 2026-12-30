#include "undead_awakening_system.h"

#include <QCoreApplication>
#include <QDebug>
#include <QJsonArray>
#include <QJsonObject>
#include <QQuaternion>
#include <QVector3D>

#include <algorithm>
#include <bit>
#include <cmath>
#include <span>
#include <utility>

#include "core/ambient_session.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/component_structures.h"
#include "core/death_sequence.h"
#include "core/entity.h"
#include "core/event_manager.h"
#include "core/ownership_constants.h"
#include "core/world.h"
#include "core/world_spatial_index.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/systems/commander_loot_system.h"
#include "game/systems/cursed_gold_vein_system.h"
#include "game/systems/movement/dark_portal_system.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/undead_zone_persistence.h"
#include "game/util/checkpoint_values.h"
#include "units/factory.h"
#include "units/spawn_type.h"
#include "units/unit.h"

namespace Game::Systems {

namespace {

constexpr float k_announced_wave_delay_seconds = 5.0F;
constexpr float k_min_wave_multiplier = 0.1F;
constexpr float k_max_wave_multiplier = 8.0F;
constexpr float k_anchor_match_distance = 3.5F;
// Portals open where the guardians keep their posts, and never in the shrine itself.
constexpr float k_gate_ring_fraction = 0.5F;
constexpr float k_min_gate_ring = 5.0F;

constexpr const char* k_awakening_cue = "alert.undead_awakening";
constexpr const char* k_toll_cue = "city.temple_bell";
constexpr const char* k_conversion_spell_cue = "combat.spell_cast";
constexpr const char* k_purify_cue = "combat.heal";
constexpr float k_default_shrine_corruption_radius = 16.0F;
// A shrine with no zone of its own, such as a converted stronghold.
constexpr int k_stronghold_hoard_gold = 60;
constexpr int k_stronghold_hoard_iron = 40;
constexpr float k_min_shrine_corruption_radius = 12.0F;
constexpr float k_max_shrine_corruption_radius = 24.0F;
constexpr float k_shrine_pulse_duration = 2.6F;
constexpr float k_existing_shrine_prop_match = 3.2F;

[[nodiscard]] auto
shrine_seed_for(Engine::Core::EntityID id, float x, float z) -> std::uint32_t {
  const auto qx = static_cast<std::uint32_t>(std::lround(x * 10.0F) + 100000);
  const auto qz = static_cast<std::uint32_t>(std::lround(z * 10.0F) + 100000);
  return static_cast<std::uint32_t>((id * 2654435761ULL) ^ (qx * 73856093U) ^
                                    (qz * 19349663U));
}

[[nodiscard]] auto is_spot_visible_to_human(const Engine::Core::World& world,
                                            const OwnerRegistry& owners,
                                            float world_x,
                                            float world_z) -> std::vector<int> {
  std::vector<int> viewers;
  const auto* services = Game::Session::services_for_or_null(world);
  const auto humans = owners.get_player_owner_ids();
  for (int const human_id : humans) {
    if (services != nullptr && services->simulation_visibility != nullptr) {
      if (const auto* grid =
              std::as_const(*services->simulation_visibility).grid_for(human_id);
          grid != nullptr && grid->is_initialized()) {
        if (grid->is_visible_world(world_x, world_z)) {
          viewers.push_back(human_id);
        }
        continue;
      }
    }
    if (services != nullptr && services->visibility != nullptr &&
        services->visibility->is_initialized()) {
      if (services->visibility->is_visible_world(world_x, world_z)) {
        viewers.push_back(human_id);
      }
    }
  }
  return viewers;
}

auto should_trigger_on_mission_start(const QString& trigger) -> bool {
  return trigger == QStringLiteral("mission_start") ||
         trigger == QStringLiteral("initial");
}

auto should_trigger_on_unit_entry(const QString& trigger) -> bool {
  return trigger == QStringLiteral("unit_enters_radius") ||
         trigger == QStringLiteral("player_enters_radius");
}

auto is_initial_wave_trigger(const QString& trigger) -> bool {
  return trigger.isEmpty() || trigger == QStringLiteral("initial") ||
         trigger == QStringLiteral("awaken") ||
         trigger == QStringLiteral("mission_start");
}

auto is_timed_wave_trigger(const QString& trigger) -> bool {
  return trigger == QStringLiteral("next_wave") ||
         trigger == QStringLiteral("after_timeout") ||
         trigger == QStringLiteral("timed");
}

auto is_followup_wave_trigger(const QString& trigger) -> bool {
  return trigger == QStringLiteral("after_clear") ||
         trigger == QStringLiteral("on_clear") || is_timed_wave_trigger(trigger);
}

} // namespace

UndeadAwakeningSystem::UndeadAwakeningSystem(Services services)
    : m_services(services)
    , m_shrine(services.terrain,
               services.owners,
               services.nations,
               services.stats,
               services.match_seed)
    , m_guardians(services.terrain)
    , m_music(services.owners) {
}

UndeadAwakeningSystem::~UndeadAwakeningSystem() = default;

void UndeadAwakeningSystem::ensure_factory_registry() {
  if (m_factory_registry) {
    return;
  }
  m_factory_registry = std::make_shared<Game::Units::UnitFactoryRegistry>();
  Game::Units::register_built_in_units(*m_factory_registry);
}

void UndeadAwakeningSystem::match_anchor_prop(UndeadRuntimeZone& zone) const {
  auto const& terrain_service = m_services.terrain;
  float best_distance_sq = k_anchor_match_distance * k_anchor_match_distance;
  for (const auto& prop : terrain_service.world_props()) {
    if (prop.type != zone.definition.anchor_type) {
      continue;
    }
    QVector3D const prop_pos =
        terrain_service.world_prop_world_position(prop, k_undead_spawn_y_offset);
    float const dx = prop_pos.x() - zone.center_world.x();
    float const dz = prop_pos.z() - zone.center_world.z();
    float const distance_sq = dx * dx + dz * dz;
    if (distance_sq > best_distance_sq) {
      continue;
    }
    zone.anchor_world_prop_id = prop.id;
    zone.anchor_world = prop_pos;
    best_distance_sq = distance_sq;
  }
}

auto UndeadAwakeningSystem::build_zone(
    const Game::Map::MapDefinition& map_definition,
    const Game::Map::UndeadZone& zone_definition,
    Game::Map::UndeadShrineExclusions& shrine_exclusions) -> UndeadRuntimeZone {
  auto const& terrain_service = m_services.terrain;
  UndeadRuntimeZone zone;
  zone.definition = zone_definition;
  if (zone.definition.waves.empty()) {
    zone.definition.waves = Game::Map::default_undead_waves();
  }
  zone.authored_waves = zone.definition.waves;
  apply_wave_multiplier(zone);
  zone.center_world =
      Game::Map::undead_zone_center_world(map_definition, zone_definition);
  zone.center_world.setY(terrain_service.resolve_surface_world_y(
      zone.center_world.x(), zone.center_world.z(), k_undead_spawn_y_offset));
  zone.anchor_world = zone.center_world;

  match_anchor_prop(zone);

  m_shrine.place(map_definition, zone, shrine_exclusions);
  if (zone.anchor_world_prop_id == 0 && zone.shrine_placed) {
    zone.anchor_world = zone.shrine_world;
  }
  zone.anchor_pending = zone.shrine_placed;

  m_shrine.register_zone_owner(zone);
  return zone;
}

void UndeadAwakeningSystem::configure(const Game::Map::MapDefinition& map_definition) {
  ensure_factory_registry();

  m_zones.clear();
  m_zone_index.clear();
  m_active_shrines.clear();
  m_pulses.clear();
  m_purified_shrines.clear();
  m_just_purified.clear();
  m_shrines_seeded = false;
  m_expansion_enabled = true;
  m_zones.reserve(map_definition.undead_zones.size());

  Game::Map::UndeadShrineExclusions shrine_exclusions;
  for (const auto& zone_definition : map_definition.undead_zones) {
    UndeadRuntimeZone zone =
        build_zone(map_definition, zone_definition, shrine_exclusions);
    m_zone_index.insert(zone.definition.id, static_cast<int>(m_zones.size()));
    m_zones.push_back(std::move(zone));
  }

  m_allow_mission_start_trigger = true;
}

void UndeadAwakeningSystem::set_expansion_enabled(bool enabled) {
  m_expansion_enabled = enabled;
}

void UndeadAwakeningSystem::set_expansion_enabled(Engine::Core::World& world,
                                                  bool enabled) {
  m_expansion_enabled = enabled;
  for (const auto& zone : m_zones) {
    m_shrine.sync_anchor_production(world, zone, m_expansion_enabled);
  }
}

void UndeadAwakeningSystem::set_wave_multiplier(float multiplier) {
  m_wave_multiplier =
      std::clamp(multiplier, k_min_wave_multiplier, k_max_wave_multiplier);
  for (auto& zone : m_zones) {
    apply_wave_multiplier(zone);
  }
}

void UndeadAwakeningSystem::apply_wave_multiplier(UndeadRuntimeZone& zone) const {
  zone.definition.waves = zone.authored_waves;
  for (auto& wave : zone.definition.waves) {
    for (auto& unit_spawn : wave.units) {
      // As in mission waves, difficulty strengthens the escort around the
      // dragon without duplicating the dragon itself.
      if (unit_spawn.count <= 0 ||
          unit_spawn.type == Game::Units::SpawnType::IronDragon) {
        continue;
      }
      unit_spawn.count =
          std::max(1,
                   static_cast<int>(std::lround(static_cast<float>(unit_spawn.count) *
                                                m_wave_multiplier)));
    }
  }
}

auto UndeadAwakeningSystem::break_burial_stone(const QString& zone_id,
                                                unsigned index) -> bool {
  auto* zone = find_zone_mutable(zone_id);
  if (!zone || zone_id != QStringLiteral("ruins_guard") || index >= 2U ||
      zone->next_wave_index != 1 ||
      zone->completed_waves != 1 || zone->respawn_delay_remaining <= 0.0F ||
      zone->garrison_broken || undead_waves_exhausted(*zone) ||
      (zone->broken_stones & (1U << index)) != 0U) {
    return false;
  }
  zone->broken_stones |= 1U << index;
  return true;
}

auto UndeadAwakeningSystem::available_squads(
    const Game::Map::UndeadWaveUnitSpawn& spawn, unsigned broken_stones) const -> int {
  if (!spawn.source_zone.isEmpty() && is_shrine_purified(spawn.source_zone)) {
    return 0;
  }
  const int sealed = spawn.type == Game::Units::SpawnType::SkeletonSwordsman
                         ? std::popcount(broken_stones)
                         : 0;
  return std::max(0, spawn.count - sealed);
}

auto UndeadAwakeningSystem::wave_squad_count(const QString& zone_id,
                                             int wave_index) const -> int {
  const UndeadRuntimeZone* zone = find_zone(zone_id);
  if (zone == nullptr || wave_index < 0 ||
      wave_index >= static_cast<int>(zone->definition.waves.size())) {
    return 0;
  }
  int total = 0;
  for (const auto& unit_spawn : zone->definition.waves[wave_index].units) {
    total += available_squads(unit_spawn, wave_index == 1 ? zone->broken_stones : 0U);
  }
  return total;
}

auto UndeadAwakeningSystem::reserves_iron_dragon(int owner_id) const -> bool {
  for (const auto& zone : m_zones) {
    if (zone.garrison_broken || zone.definition.owner_id != owner_id) {
      continue;
    }
    // Include the current rising. Shrine guardians stand guard and so are
    // deliberately absent from the field army in the AI snapshot.
    const auto& waves = zone.definition.waves;
    for (auto i = static_cast<std::size_t>(zone.completed_waves); i < waves.size();
         ++i) {
      for (const auto& group : waves[i].units) {
        if (group.type == Game::Units::SpawnType::IronDragon &&
            available_squads(group) > 0) {
          return true;
        }
      }
    }
  }
  return false;
}

auto UndeadAwakeningSystem::dragon_shrine(const Engine::Core::World& world,
                                           int owner_id) const -> QString {
  for (const auto& zone : m_zones) {
    if (zone.garrison_broken || zone.completed_waves < 1 ||
        zone.definition.owner_id != owner_id) {
      continue;
    }
    for (const auto id : zone.active_spawn_ids) {
      const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
      if (unit && unit->health > 0 && unit->owner_id == owner_id &&
          unit->spawn_type == Game::Units::SpawnType::IronDragon &&
          !world.has<Engine::Core::PendingRemovalComponent>(id)) {
        return zone.definition.id;
      }
    }
  }
  return {};
}

auto UndeadAwakeningSystem::recall_guardians(Engine::Core::World& world,
                                              int owner_id) -> bool {
  using namespace Engine::Core;
  using Game::Units::SpawnType;
  auto* zone = find_zone_mutable(dragon_shrine(world, owner_id));
  if (!zone || !m_factory_registry || zone->definition.waves.empty()) {
    return false;
  }
  // Bring back at most two of the defeated first rank at half strength.
  // Never bring back archers or priests cut off by a side shrine.
  int fallen = 0;
  for (const auto& group : zone->definition.waves.front().units) {
    if (group.type == SpawnType::SkeletonSwordsman) {
      fallen += available_squads(group);
    }
  }
  int const count = std::min(2, fallen);
  std::vector<EntityID> raised;
  for (int i = 0; i < count; ++i) {
    Game::Units::SpawnParams params;
    params.position = m_guardians.spawn_position_for_index(*zone, i, count);
    params.player_id = owner_id;
    params.spawn_type = SpawnType::SkeletonSwordsman;
    params.ai_controlled = true;
    params.nation_id = NationID::IronSepulcher;
    params.is_initial_spawn = false;
    auto unit = m_factory_registry->create(params.spawn_type, world, params);
    if (!unit) {
      continue;
    }
    auto const id = unit->id();
    auto* body = world.try_get<UnitComponent>(id);
    auto* undead = world.try_get<UndeadComponent>(id);
    if (!body || !undead) {
      world.destroy_entity(id);
      continue;
    }
    body->health = std::max(1, body->max_health / 2);
    undead->raised_by_priest = true;
    zone->active_spawn_ids.push_back(id);
    raised.push_back(id);
  }
  if (raised.empty()) {
    return false;
  }
  auto const origin = undead_zone_origin(*zone);
  auto const gate = m_guardians.spawn_position_for_index(*zone, 0, 1);
  march_in_through_portals(world, {.position = gate, .towards = origin}, raised);
  int const total = static_cast<int>(zone->active_spawn_ids.size());
  int index = total - static_cast<int>(raised.size());
  for (const auto id : raised) {
    m_guardians.station_guardian(world, *zone, id, index++, total, true);
  }
  EventManager::instance().publish(AudioCueEvent(k_awakening_cue));
  return true;
}

auto UndeadAwakeningSystem::would_wake_a_zone(float world_x,
                                              float world_z,
                                              float body_radius) const -> bool {
  return std::any_of(
      m_zones.begin(), m_zones.end(), [&](const UndeadRuntimeZone& zone) {
        if (zone.awakened || zone.garrison_broken) {
          return false;
        }
        const float reach = zone.definition.radius + std::max(0.0F, body_radius);
        const float dx = world_x - zone.center_world.x();
        const float dz = world_z - zone.center_world.z();
        return (dx * dx) + (dz * dz) < reach * reach;
      });
}

void UndeadAwakeningSystem::restore_state(const QJsonArray& state) {
  for (const auto value : state) {
    auto const obj = value.toObject();
    UndeadRuntimeZone* zone =
        find_zone_mutable(obj.value(QStringLiteral("id")).toString());
    if (zone == nullptr) {
      continue;
    }
    restore_undead_zone(*zone, obj);
  }

  m_allow_mission_start_trigger = false;
}

auto UndeadAwakeningSystem::serialize_state() const -> QJsonArray {
  QJsonArray array;
  for (const auto& zone : m_zones) {
    array.append(serialize_undead_zone(zone));
  }
  return array;
}

auto UndeadAwakeningSystem::serialize_expansion_state() const -> QJsonObject {
  QJsonArray shrines;
  for (const auto& shrine : m_active_shrines) {
    QJsonObject entry;
    entry[QStringLiteral("entity_id")] = static_cast<qint64>(shrine.entity_id);
    entry[QStringLiteral("x")] = static_cast<double>(shrine.position.x());
    entry[QStringLiteral("y")] = static_cast<double>(shrine.position.y());
    entry[QStringLiteral("z")] = static_cast<double>(shrine.position.z());
    entry[QStringLiteral("radius")] = static_cast<double>(shrine.radius);
    entry[QStringLiteral("conversion_prop_id")] =
        static_cast<qint64>(shrine.conversion_prop_id);
    entry[QStringLiteral("original_sepulcher")] = shrine.original_sepulcher_shrine;
    entry[QStringLiteral("seed")] = static_cast<qint64>(shrine.seed);
    shrines.append(entry);
  }
  QJsonArray pulses;
  for (const auto& pulse : m_pulses) {
    QJsonObject entry;
    entry[QStringLiteral("x")] = static_cast<double>(pulse.position.x());
    entry[QStringLiteral("y")] = static_cast<double>(pulse.position.y());
    entry[QStringLiteral("z")] = static_cast<double>(pulse.position.z());
    entry[QStringLiteral("radius")] = static_cast<double>(pulse.radius);
    entry[QStringLiteral("elapsed")] = static_cast<double>(pulse.elapsed);
    entry[QStringLiteral("duration")] = static_cast<double>(pulse.duration);
    entry[QStringLiteral("purifying")] = pulse.purifying;
    entry[QStringLiteral("seed")] = static_cast<qint64>(pulse.seed);
    pulses.append(entry);
  }
  QJsonObject obj;
  obj[QStringLiteral("expansion_enabled")] = m_expansion_enabled;
  obj[QStringLiteral("shrines_seeded")] = m_shrines_seeded;
  obj[QStringLiteral("active_shrines")] = shrines;
  obj[QStringLiteral("pulses")] = pulses;
  QJsonArray purified;
  for (Engine::Core::EntityID const id : m_purified_shrines) {
    purified.append(static_cast<qint64>(id));
  }
  obj[QStringLiteral("purified")] = purified;
  return obj;
}

void UndeadAwakeningSystem::restore_expansion_state(const QJsonObject& state) {
  if (state.isEmpty()) {
    return;
  }
  m_expansion_enabled =
      state.value(QStringLiteral("expansion_enabled")).toBool(m_expansion_enabled);
  m_shrines_seeded =
      state.value(QStringLiteral("shrines_seeded")).toBool(m_shrines_seeded);
  m_active_shrines.clear();
  for (const auto val : state.value(QStringLiteral("active_shrines")).toArray()) {
    const auto entry = val.toObject();
    ActiveShrineRecord rec;
    rec.entity_id = static_cast<Engine::Core::EntityID>(
        entry.value(QStringLiteral("entity_id")).toVariant().toULongLong());
    rec.position =
        QVector3D(static_cast<float>(entry.value(QStringLiteral("x")).toDouble()),
                  static_cast<float>(entry.value(QStringLiteral("y")).toDouble()),
                  static_cast<float>(entry.value(QStringLiteral("z")).toDouble()));
    rec.radius = static_cast<float>(entry.value(QStringLiteral("radius"))
                                        .toDouble(k_default_shrine_corruption_radius));
    rec.conversion_prop_id =
        entry.value(QStringLiteral("conversion_prop_id")).toVariant().toULongLong();
    rec.original_sepulcher_shrine =
        entry.value(QStringLiteral("original_sepulcher")).toBool(false);
    rec.seed = static_cast<std::uint32_t>(
        entry.value(QStringLiteral("seed")).toVariant().toULongLong());
    if (rec.entity_id != 0) {
      m_active_shrines.push_back(rec);
    }
  }
  m_purified_shrines.clear();
  for (const auto val : state.value(QStringLiteral("purified")).toArray()) {
    m_purified_shrines.insert(
        static_cast<Engine::Core::EntityID>(val.toVariant().toULongLong()));
  }
  m_pulses.clear();
  for (const auto val : state.value(QStringLiteral("pulses")).toArray()) {
    const auto entry = val.toObject();
    ActiveShrinePulse pulse;
    pulse.position =
        QVector3D(static_cast<float>(entry.value(QStringLiteral("x")).toDouble()),
                  static_cast<float>(entry.value(QStringLiteral("y")).toDouble()),
                  static_cast<float>(entry.value(QStringLiteral("z")).toDouble()));
    pulse.radius =
        static_cast<float>(entry.value(QStringLiteral("radius"))
                               .toDouble(k_default_shrine_corruption_radius));
    pulse.elapsed =
        static_cast<float>(entry.value(QStringLiteral("elapsed")).toDouble());
    pulse.duration = std::max(
        0.1F,
        static_cast<float>(
            entry.value(QStringLiteral("duration")).toDouble(k_shrine_pulse_duration)));
    pulse.purifying = entry.value(QStringLiteral("purifying")).toBool(true);
    pulse.seed = static_cast<std::uint32_t>(
        entry.value(QStringLiteral("seed")).toVariant().toULongLong());
    m_pulses.push_back(pulse);
  }
}

auto UndeadAwakeningSystem::capture_checkpoint() const -> QJsonObject {
  QJsonObject zones;
  for (const auto& zone : m_zones) {
    zones[zone.definition.id] =
        Game::CheckpointValues::write(zone.post_ring_phase_degrees,
                                      zone.awakened_by_owner_id,
                                      zone.anchor_pending,
                                      zone.announced_awakening,
                                      zone.announced_defeat);
  }
  return {{"timing",
           Game::CheckpointValues::write(m_guardians.m_leash_poll,
                                         m_allow_mission_start_trigger,
                                         m_wave_multiplier)},
          {"zones", zones},
          {"expansion", serialize_expansion_state()}};
}

auto UndeadAwakeningSystem::restore_checkpoint(const QJsonObject& state) -> bool {
  float multiplier = 0.0F;
  if (!Game::CheckpointValues::read(state.value("timing"),
                                    m_guardians.m_leash_poll,
                                    m_allow_mission_start_trigger,
                                    multiplier) ||
      multiplier < k_min_wave_multiplier || multiplier > k_max_wave_multiplier ||
      !state.value("zones").isObject()) {
    return false;
  }
  const auto zones = state.value("zones").toObject();
  for (auto& zone : m_zones) {
    if (!Game::CheckpointValues::read(zones.value(zone.definition.id),
                                      zone.post_ring_phase_degrees,
                                      zone.awakened_by_owner_id,
                                      zone.anchor_pending,
                                      zone.announced_awakening,
                                      zone.announced_defeat)) {
      return false;
    }
  }
  set_wave_multiplier(multiplier);
  if (state.contains("expansion") && state.value("expansion").isObject()) {
    restore_expansion_state(state.value("expansion").toObject());
  }
  return true;
}

void UndeadAwakeningSystem::refresh_active_spawns(Engine::Core::World& world,
                                                  UndeadRuntimeZone& zone) const {
  zone.active_spawn_ids.erase(
      std::remove_if(zone.active_spawn_ids.begin(),
                     zone.active_spawn_ids.end(),
                     [&world](Engine::Core::EntityID id) {
                       auto* entity = world.get_entity(id);
                       auto* unit = entity != nullptr
                                        ? world.try_get<Engine::Core::UnitComponent>(
                                              entity->get_id())
                                        : nullptr;
                       return unit == nullptr || unit->health <= 0;
                     }),
      zone.active_spawn_ids.end());

  if (zone.awakened && zone.active_spawn_ids.empty() &&
      zone.completed_waves < zone.next_wave_index) {
    zone.completed_waves = zone.next_wave_index;
    begin_wave_interval(zone);
  }
}

void UndeadAwakeningSystem::begin_wave_interval(UndeadRuntimeZone& zone) const {
  zone.respawn_delay_remaining = std::max(0.0F, zone.definition.wave_delay_seconds);
  if (zone.next_wave_index >= static_cast<int>(zone.definition.waves.size()) ||
      zone.garrison_broken) {
    return;
  }
  Engine::Core::EventManager::instance().publish(
      Engine::Core::UndeadZonePhaseEvent(zone.definition.id,
                                         Engine::Core::UndeadZonePhase::Stirring,
                                         zone.definition.owner_id,
                                         zone.respawn_delay_remaining));
  if (zone.respawn_delay_remaining < k_announced_wave_delay_seconds) {
    return;
  }
  Engine::Core::EventManager::instance().publish(
      Engine::Core::MissionAnnouncementEvent(QCoreApplication::translate(
          "UndeadAwakeningSystem",
          "The ground is moving under the dead. More are coming up.")));
}

auto UndeadAwakeningSystem::should_awaken_zone(Engine::Core::World& world,
                                               const UndeadRuntimeZone& zone) const
    -> std::optional<int> {
  auto const& owners = m_services.owners;

  for (const auto& raw_trigger : zone.definition.awaken_on) {
    QString const trigger = raw_trigger.trimmed().toLower();
    if (should_trigger_on_mission_start(trigger)) {
      if (m_allow_mission_start_trigger) {
        return 0;
      }
      continue;
    }

    if (!should_trigger_on_unit_entry(trigger)) {
      continue;
    }

    std::optional<int> entered;
    world.spatial_index().for_each_in_radius(
        zone.center_world.x(),
        zone.center_world.z(),
        zone.definition.radius,
        [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
          if (entered.has_value() || entry.health <= 0 ||
              entry.owner_id == zone.definition.owner_id ||
              !owners.are_enemies(zone.definition.owner_id, entry.owner_id)) {
            return;
          }
          const auto* unit = world.try_get<Engine::Core::UnitComponent>(entry.id);
          if (unit == nullptr || !Game::Units::is_troop_spawn(unit->spawn_type)) {
            return;
          }
          entered = entry.owner_id;
        });
    if (entered.has_value()) {
      return entered;
    }
  }

  return std::nullopt;
}

auto UndeadAwakeningSystem::can_spawn_wave(const UndeadRuntimeZone& zone) const
    -> bool {
  if (zone.next_wave_index >= static_cast<int>(zone.definition.waves.size())) {
    return false;
  }
  if (!zone.awakened || zone.garrison_broken) {
    return false;
  }

  QString const trigger =
      zone.definition.waves[zone.next_wave_index].trigger.trimmed().toLower();
  if (zone.next_wave_index == 0) {
    return is_initial_wave_trigger(trigger);
  }
  if (!is_followup_wave_trigger(trigger)) {
    return false;
  }

  bool const wave_cleared = zone.active_spawn_ids.empty();
  if (wave_cleared) {
    return zone.respawn_delay_remaining <= 0.0F;
  }

  return is_timed_wave_trigger(trigger) &&
         zone.definition.wave_timeout_seconds > 0.0F &&
         zone.current_wave_elapsed >= zone.definition.wave_timeout_seconds;
}

void UndeadAwakeningSystem::awaken_zone(Engine::Core::World& world,
                                        UndeadRuntimeZone& zone,
                                        int woken_by) {
  zone.awakened = true;
  zone.awakened_by_owner_id = woken_by;
  zone.respawn_delay_remaining = 0.0F;
  m_shrine.register_zone_owner(zone);
  zone.announced_awakening = true;
  zone.current_wave_elapsed = 0.0F;

  try_spawn_next_wave(world, zone);

  QVector3D const origin = undead_zone_origin(zone);
  Engine::Core::EventManager::instance().publish(Engine::Core::UndeadZoneAwakenedEvent(
      zone.definition.id, origin.x(), origin.z(), zone.definition.owner_id, woken_by));
}

void UndeadAwakeningSystem::spawn_wave_units(Engine::Core::World& world,
                                             UndeadRuntimeZone& zone,
                                             const Game::Map::UndeadWave& wave) {
  // Resolve the links when the wave rises. Taking a shrine during the
  // interval cuts off its reinforcements without despawning living enemies.
  const int wave_size = wave_squad_count(zone.definition.id, zone.next_wave_index);
  int spawn_index = 0;
  std::vector<Engine::Core::EntityID> risen;
  for (const auto& unit_spawn : wave.units) {
    const int count = available_squads(
        unit_spawn, zone.next_wave_index == 1 ? zone.broken_stones : 0U);
    for (int i = 0; i < count; ++i) {
      Game::Units::SpawnParams params;
      params.position =
          m_guardians.spawn_position_for_index(zone, spawn_index++, wave_size);
      params.player_id = zone.definition.owner_id;
      params.spawn_type = unit_spawn.type;
      params.ai_controlled = true;
      params.nation_id = Game::Systems::NationID::IronSepulcher;
      params.is_initial_spawn = false;
      auto unit = m_factory_registry->create(unit_spawn.type, world, params);
      if (!unit) {
        continue;
      }

      zone.active_spawn_ids.push_back(unit->id());
      risen.push_back(unit->id());
    }
  }

  if (risen.empty()) {
    return;
  }
  // The gates stand evenly round the shrine and the dead march out of them, away from
  // it.
  std::size_t const gates =
      (risen.size() + k_companies_per_gate - 1) / k_companies_per_gate;
  QVector3D const shrine = undead_zone_origin(zone);
  QVector3D const spoke(
      std::max(k_min_gate_ring, zone.definition.radius * k_gate_ring_fraction),
      0.0F,
      0.0F);
  for (std::size_t gate = 0; gate < gates; ++gate) {
    std::size_t const first = gate * k_companies_per_gate;
    auto const turn = QQuaternion::fromAxisAndAngle(0.0F,
                                                    1.0F,
                                                    0.0F,
                                                    360.0F * static_cast<float>(gate) /
                                                        static_cast<float>(gates));
    QVector3D const way = turn.rotatedVector(spoke);
    march_in_through_portals(
        world,
        {.position = shrine + way, .towards = shrine + (way * 2.0F)},
        std::span(risen).subspan(first,
                                 std::min(k_companies_per_gate, risen.size() - first)));
  }
}

void UndeadAwakeningSystem::try_spawn_next_wave(Engine::Core::World& world,
                                                UndeadRuntimeZone& zone) {
  if (!can_spawn_wave(zone) || m_factory_registry == nullptr) {
    return;
  }

  spawn_wave_units(world, zone, zone.definition.waves[zone.next_wave_index]);
  m_guardians.post_new_wave(world, zone);

  zone.next_wave_index += 1;
  zone.current_wave_elapsed = 0.0F;
  zone.respawn_delay_remaining = 0.0F;

  if (zone.awakened_by_owner_id == 0) {
    Engine::Core::EventManager::instance().publish(
        Engine::Core::AudioCueEvent(k_awakening_cue));
  } else {
    Engine::Core::EventManager::instance().publish(
        Engine::Core::AudioCueEvent::for_owner(zone.awakened_by_owner_id,
                                               k_awakening_cue));
  }
  announce_wave(zone);
}

void UndeadAwakeningSystem::announce_wave(const UndeadRuntimeZone& zone) const {
  int const wave_number = zone.next_wave_index;
  int const wave_total = static_cast<int>(zone.definition.waves.size());
  QString const progress =
      QCoreApplication::translate("UndeadAwakeningSystem", "Wave %1/%2")
          .arg(wave_number)
          .arg(wave_total);

  QString const text =
      wave_number <= 1
          ? QCoreApplication::translate("UndeadAwakeningSystem",
                                        "The graves open. %1 rises to meet you.")
                .arg(progress)
          : QCoreApplication::translate("UndeadAwakeningSystem",
                                        "%1 marches out of the dark.")
                .arg(progress);
  Engine::Core::EventManager::instance().publish(
      Engine::Core::MissionAnnouncementEvent::for_owner(zone.awakened_by_owner_id,
                                                        text));
}

void UndeadAwakeningSystem::announce_zone_cleared(UndeadRuntimeZone& zone) const {
  zone.announced_defeat = true;
  Engine::Core::EventManager::instance().publish(
      Engine::Core::UndeadZonePhaseEvent(zone.definition.id,
                                         Engine::Core::UndeadZonePhase::Cleared,
                                         zone.definition.owner_id));
  Engine::Core::EventManager::instance().publish(
      Engine::Core::MissionAnnouncementEvent::for_owner(
          zone.awakened_by_owner_id,
          QCoreApplication::translate(
              "UndeadAwakeningSystem",
              "The risen guardians are put down. Hold the shrine to purify it.")));
  Engine::Core::EventManager::instance().publish(Engine::Core::AudioCueEvent::for_owner(
      zone.awakened_by_owner_id, "alert.objective_complete"));
}

void UndeadAwakeningSystem::update_zone(Engine::Core::World& world,
                                        UndeadRuntimeZone& zone,
                                        float delta_time) {
  m_shrine.ensure_anchor_structure(
      world, zone, m_factory_registry.get(), m_expansion_enabled);
  const bool was_broken = zone.garrison_broken;
  m_shrine.refresh_anchor_structure(world, zone);
  if (!was_broken && zone.garrison_broken) {
    m_just_purified.push_back(zone.anchor_entity_id);
    m_purified_shrines.insert(zone.anchor_entity_id);
  }
  refresh_active_spawns(world, zone);

  if (!zone.garrison_broken && !zone.awakened) {
    if (auto const woken_by = should_awaken_zone(world, zone)) {
      awaken_zone(world, zone, *woken_by);
    }
  }

  if (zone.respawn_delay_remaining > 0.0F) {
    zone.respawn_delay_remaining =
        std::max(0.0F, zone.respawn_delay_remaining - delta_time);
  }

  if (zone.awakened && !zone.garrison_broken) {
    zone.current_wave_elapsed += delta_time;
    try_spawn_next_wave(world, zone);
  }

  m_shrine.refresh_capture_lock(world, zone);

  if (!zone.announced_defeat && zone.awakened && zone.active_spawn_ids.empty() &&
      undead_waves_exhausted(zone)) {
    announce_zone_cleared(zone);
  }
}

void UndeadAwakeningSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }

  if (!m_zones.empty()) {
    world->spatial_index().refresh(*world);
  }

  m_just_purified.clear();
  for (auto& zone : m_zones) {
    update_zone(*world, zone, delta_time);
  }

  reconcile_shrines(*world, delta_time);
  m_guardians.enforce_leashes(*world, m_zones, delta_time);
  m_music.update(*world, m_zones, delta_time);
  publish_render_effects(*world);
  m_allow_mission_start_trigger = false;
}

auto UndeadAwakeningSystem::corruption_radius_for_entity(
    Engine::Core::EntityID entity_id) const -> float {
  for (const auto& zone : m_zones) {
    if (zone.anchor_entity_id == entity_id) {
      return std::clamp(zone.definition.radius,
                        k_min_shrine_corruption_radius,
                        k_max_shrine_corruption_radius);
    }
  }
  return k_default_shrine_corruption_radius;
}

void UndeadAwakeningSystem::reconcile_shrines(Engine::Core::World& world,
                                              float delta_time) {
  for (auto& pulse : m_pulses) {
    pulse.elapsed += std::max(0.0F, delta_time);
  }
  m_pulses.erase(std::remove_if(m_pulses.begin(),
                                m_pulses.end(),
                                [](const ActiveShrinePulse& p) {
                                  return p.elapsed >= p.duration;
                                }),
                 m_pulses.end());

  const auto* veins = world.get_system<CursedGoldVeinSystem>();
  auto is_active_sepulcher_shrine = [&](Engine::Core::EntityID id) -> bool {
    if (veins != nullptr && veins->is_anchor(id)) {
      return false;
    }
    const auto* entity = world.get_entity(id);
    if (entity == nullptr || !Engine::Core::is_live_entity(*entity)) {
      return false;
    }
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    if (unit == nullptr || unit->health <= 0 ||
        unit->spawn_type != Game::Units::SpawnType::Barracks ||
        Game::Core::is_neutral_owner(unit->owner_id)) {
      return false;
    }
    const auto* owner_nation = m_services.nations.get_nation_for_player(unit->owner_id);
    if (owner_nation != nullptr) {
      return owner_nation->id == Game::Systems::NationID::IronSepulcher;
    }
    return unit->nation_id == Game::Systems::NationID::IronSepulcher;
  };

  auto is_zone_anchor = [&](Engine::Core::EntityID id) -> bool {
    return std::any_of(m_zones.begin(), m_zones.end(), [id](const auto& zone) {
      return zone.anchor_entity_id == id;
    });
  };

  for (auto it = m_active_shrines.begin(); it != m_active_shrines.end();) {
    if (is_active_sepulcher_shrine(it->entity_id)) {
      if (const auto* tr =
              world.try_get<Engine::Core::TransformComponent>(it->entity_id)) {
        it->position = QVector3D(tr->position.x,
                                 m_services.terrain.resolve_surface_world_y(
                                     tr->position.x, tr->position.z, 0.05F),
                                 tr->position.z);
      }
      ++it;
      continue;
    }

    if (it->conversion_prop_id != 0) {
      (void)m_services.terrain.remove_world_prop_by_id(it->conversion_prop_id);
    }

    const auto* unit = world.try_get<Engine::Core::UnitComponent>(it->entity_id);
    const bool destroyed = unit == nullptr || unit->health <= 0;
    const bool captured_by_living =
        !destroyed && !Game::Core::is_neutral_owner(unit->owner_id);
    const int victor =
        captured_by_living ? unit->owner_id : Engine::Core::k_owner_everyone;
    int beneficiary = victor;
    if (beneficiary <= 0) {
      const auto humans = m_services.owners.get_player_owner_ids();
      if (!humans.empty()) {
        beneficiary = *std::min_element(humans.begin(), humans.end());
      }
    }
    const bool zone_anchor = is_zone_anchor(it->entity_id);

    if (it->original_sepulcher_shrine && !zone_anchor) {
      if (auto* loot = world.get_system<CommanderLootSystem>()) {
        (void)loot->award_shrine_loot(world,
                                      std::string("shrine_entity/") +
                                          std::to_string(it->entity_id),
                                      it->position,
                                      beneficiary);
      }
    }

    m_pulses.push_back(ActiveShrinePulse{.position = it->position,
                                         .radius = it->radius,
                                         .elapsed = 0.0F,
                                         .duration = k_shrine_pulse_duration,
                                         .purifying = true,
                                         .seed = it->seed});

    if (captured_by_living) {
      Engine::Core::EventManager::instance().publish(
          Engine::Core::AudioCueEvent::for_owner(victor, k_purify_cue));
    } else {
      for (int const viewer : is_spot_visible_to_human(
               world, m_services.owners, it->position.x(), it->position.z())) {
        Engine::Core::EventManager::instance().publish(
            Engine::Core::AudioCueEvent::for_owner(viewer, k_purify_cue));
      }
    }

    const bool already_told =
        std::ranges::find(m_just_purified, it->entity_id) != m_just_purified.end();
    if ((captured_by_living || destroyed) && !already_told) {
      const bool first_time = m_purified_shrines.insert(it->entity_id).second;
      QString spoils;
      if (first_time && !zone_anchor && beneficiary > 0) {
        ResourceAmounts hoard;
        hoard.set(ResourceType::Gold, k_stronghold_hoard_gold);
        hoard.set(ResourceType::Iron, k_stronghold_hoard_iron);
        spoils = grant_shrine_spoils(
            beneficiary,
            it->entity_id,
            roll_shrine_spoils(hoard,
                               m_services.match_seed ? m_services.match_seed() : 0ULL,
                               "stronghold/" + std::to_string(it->entity_id)));
      }
      announce_shrine_purified(victor, beneficiary, spoils, destroyed);
    }

    it = m_active_shrines.erase(it);
  }

  std::vector<Engine::Core::EntityID> candidates;
  for (auto [id, unit, building] :
       world.view<const Engine::Core::UnitComponent,
                  const Engine::Core::BuildingComponent>()) {
    (void)building;
    if (unit.spawn_type == Game::Units::SpawnType::Barracks &&
        is_active_sepulcher_shrine(id)) {
      candidates.push_back(id);
    }
  }
  std::sort(candidates.begin(), candidates.end());

  for (Engine::Core::EntityID const id : candidates) {
    const bool already_tracked = std::any_of(
        m_active_shrines.begin(),
        m_active_shrines.end(),
        [id](const ActiveShrineRecord& rec) { return rec.entity_id == id; });
    if (already_tracked) {
      continue;
    }

    const auto* tr = world.try_get<Engine::Core::TransformComponent>(id);
    if (tr == nullptr) {
      continue;
    }
    const auto* building = world.try_get<Engine::Core::BuildingComponent>(id);
    const bool original_sepulcher =
        building == nullptr ||
        building->original_nation_id == Game::Systems::NationID::IronSepulcher;
    const QVector3D pos(tr->position.x,
                        m_services.terrain.resolve_surface_world_y(
                            tr->position.x, tr->position.z, 0.05F),
                        tr->position.z);

    std::uint64_t conversion_prop_id = 0;
    const bool has_nearby_shrine_prop = std::any_of(
        m_services.terrain.world_props().begin(),
        m_services.terrain.world_props().end(),
        [&](const Game::Map::WorldProp& prop) {
          if (prop.type != Game::Map::WorldProp::Type::MagicShrine) {
            return false;
          }
          auto const [px, pz] = m_services.terrain.world_prop_world_xz(prop);
          const float dx = px - pos.x();
          const float dz = pz - pos.z();
          return (dx * dx + dz * dz) <=
                 k_existing_shrine_prop_match * k_existing_shrine_prop_match;
        });
    if (!has_nearby_shrine_prop) {
      Game::Map::WorldProp shrine_prop;
      shrine_prop.type = Game::Map::WorldProp::Type::MagicShrine;
      shrine_prop.persistent = true;
      conversion_prop_id = m_services.terrain.add_runtime_world_prop_at_world(
          shrine_prop, pos.x(), pos.z());
    }

    ActiveShrineRecord rec;
    rec.entity_id = id;
    rec.position = pos;
    rec.radius = corruption_radius_for_entity(id);
    rec.conversion_prop_id = conversion_prop_id;
    rec.original_sepulcher_shrine = original_sepulcher;
    rec.seed = shrine_seed_for(id, pos.x(), pos.z());
    m_active_shrines.push_back(rec);

    if (m_shrines_seeded) {
      m_pulses.push_back(ActiveShrinePulse{.position = pos,
                                           .radius = rec.radius,
                                           .elapsed = 0.0F,
                                           .duration = k_shrine_pulse_duration,
                                           .purifying = false,
                                           .seed = rec.seed});
      const auto viewers =
          is_spot_visible_to_human(world, m_services.owners, pos.x(), pos.z());
      if (!rec.original_sepulcher_shrine) {
        // A stronghold lost out of sight still tolls: the player learns that
        // time is running out, never where.
        for (int const human : m_services.owners.get_player_owner_ids()) {
          Engine::Core::EventManager::instance().publish(
              Engine::Core::AudioCueEvent::for_owner(human, k_toll_cue));
          if (std::find(viewers.begin(), viewers.end(), human) != viewers.end()) {
            continue;
          }
          Engine::Core::EventManager::instance().publish(
              Engine::Core::MissionAnnouncementEvent::for_owner(
                  human,
                  QCoreApplication::translate(
                      "UndeadAwakeningSystem",
                      "A bell tolls out in the dark. The dead have taken a "
                      "stronghold. Strongholds they hold: %1.")
                      .arg(converted_outpost_count())));
        }
      }
      for (int const viewer : viewers) {
        Engine::Core::EventManager::instance().publish(
            Engine::Core::AudioCueEvent::for_owner(viewer, k_awakening_cue));
        Engine::Core::EventManager::instance().publish(
            Engine::Core::AudioCueEvent::for_owner(viewer, k_conversion_spell_cue));
        Engine::Core::EventManager::instance().publish(
            Engine::Core::MissionAnnouncementEvent::for_owner(
                viewer,
                QCoreApplication::translate(
                    "UndeadAwakeningSystem",
                    "A barracks falls to the Iron Sepulcher! Dark stone rises where "
                    "living banners stood.")));
      }
    }
  }

  m_shrines_seeded = true;
}

void UndeadAwakeningSystem::publish_render_effects(Engine::Core::World& world) const {
  auto& fx = world.render_effects_frame();
  fx.shrine_corruptions = active_shrine_corruptions();
  fx.shrine_pulses = active_shrine_pulses();
  fx.has_sepulcher_shrines =
      !m_zones.empty() || !m_active_shrines.empty() || !m_purified_shrines.empty();
}

auto UndeadAwakeningSystem::active_shrine_corruptions() const
    -> std::vector<ShrineCorruptionView> {
  std::vector<ShrineCorruptionView> out;
  out.reserve(m_active_shrines.size());
  for (const auto& shrine : m_active_shrines) {
    out.push_back(ShrineCorruptionView{
        .position = shrine.position, .radius = shrine.radius, .seed = shrine.seed});
  }
  return out;
}

auto UndeadAwakeningSystem::active_shrine_pulses() const
    -> std::vector<ShrinePulseView> {
  std::vector<ShrinePulseView> out;
  out.reserve(m_pulses.size());
  for (const auto& pulse : m_pulses) {
    const float progress =
        std::clamp(pulse.elapsed / std::max(0.01F, pulse.duration), 0.0F, 1.0F);
    out.push_back(ShrinePulseView{.position = pulse.position,
                                  .radius = pulse.radius,
                                  .progress = progress,
                                  .purifying = pulse.purifying,
                                  .seed = pulse.seed});
  }
  return out;
}

auto UndeadAwakeningSystem::is_corrupted_at(float world_x,
                                            float world_z) const -> bool {
  return std::any_of(m_active_shrines.begin(),
                     m_active_shrines.end(),
                     [world_x, world_z](const ActiveShrineRecord& shrine) {
                       const float dx = world_x - shrine.position.x();
                       const float dz = world_z - shrine.position.z();
                       return (dx * dx + dz * dz) <= (shrine.radius * shrine.radius);
                     });
}

auto UndeadAwakeningSystem::find_zone(const QString& zone_id) const
    -> const UndeadRuntimeZone* {
  auto const it = m_zone_index.find(zone_id);
  if (it == m_zone_index.end()) {
    return nullptr;
  }
  return &m_zones[it.value()];
}

auto UndeadAwakeningSystem::find_zone_mutable(const QString& zone_id)
    -> UndeadRuntimeZone* {
  auto const it = m_zone_index.find(zone_id);
  if (it == m_zone_index.end()) {
    return nullptr;
  }
  return &m_zones[it.value()];
}

auto UndeadAwakeningSystem::has_zone(const QString& zone_id) const -> bool {
  return find_zone(zone_id) != nullptr;
}

auto UndeadAwakeningSystem::is_zone_cleared(const QString& zone_id) const -> bool {
  auto const* zone = find_zone(zone_id);
  if (zone == nullptr) {
    return false;
  }

  if (zone->garrison_broken) {
    return true;
  }
  return zone->awakened &&
         zone->next_wave_index >= static_cast<int>(zone->definition.waves.size()) &&
         zone->active_spawn_ids.empty();
}

auto UndeadAwakeningSystem::is_shrine_purified(const QString& zone_id) const -> bool {
  auto const* zone = find_zone(zone_id);
  return zone != nullptr && zone->shrine_placed && zone->garrison_broken;
}

auto UndeadAwakeningSystem::anchor_entity(const QString& zone_id) const
    -> Engine::Core::EntityID {
  auto const* zone = find_zone(zone_id);
  return zone != nullptr ? zone->anchor_entity_id : 0U;
}

auto UndeadAwakeningSystem::has_shrine(const QString& zone_id) const -> bool {
  auto const* zone = find_zone(zone_id);
  return zone != nullptr && zone->shrine_placed;
}

auto UndeadAwakeningSystem::shrine_world_position(const QString& zone_id) const
    -> QVector3D {
  auto const* zone = find_zone(zone_id);
  return zone != nullptr ? zone->shrine_world : QVector3D{};
}

auto UndeadAwakeningSystem::shrine_prop_id(const QString& zone_id) const
    -> std::uint64_t {
  auto const* zone = find_zone(zone_id);
  return zone != nullptr ? zone->shrine_world_prop_id : 0U;
}

auto UndeadAwakeningSystem::zones_without_shrine() const -> std::vector<QString> {
  std::vector<QString> zone_ids;
  for (const auto& zone : m_zones) {
    if (!zone.shrine_placed) {
      zone_ids.push_back(zone.definition.id);
    }
  }
  return zone_ids;
}

auto UndeadAwakeningSystem::shrine_markers() const -> std::vector<ShrineMarker> {
  std::vector<ShrineMarker> markers;
  markers.reserve(m_zones.size());
  for (const auto& zone : m_zones) {
    if (!zone.shrine_placed) {
      continue;
    }
    markers.push_back({.zone_id = zone.definition.id,
                       .world_position = zone.shrine_world,
                       .awakened = zone.awakened,
                       .cleared = is_zone_cleared(zone.definition.id),
                       .purified = is_shrine_purified(zone.definition.id),
                       .name = zone.definition.name,
                       .wave = zone.next_wave_index,
                       .waves = static_cast<int>(zone.definition.waves.size()),
                       .guardians = static_cast<int>(zone.active_spawn_ids.size()),
                       .broken_stones = zone.broken_stones,
                       .next_rising_seconds = undead_waves_exhausted(zone)
                                                  ? 0.0F
                                                  : zone.respawn_delay_remaining});
  }
  for (const auto& zone : m_zones) {
    if (zone.garrison_broken) {
      continue;
    }
    const auto& waves = zone.definition.waves;
    for (auto i = static_cast<std::size_t>(zone.next_wave_index); i < waves.size();
         ++i) {
      for (const auto& group : waves[i].units) {
        if (group.source_zone.isEmpty() || group.count <= 0) {
          continue;
        }
        auto source =
            std::ranges::find(markers, group.source_zone, &ShrineMarker::zone_id);
        if (source != markers.end()) {
          source->supporting_groups.push_back(group);
        }
      }
    }
  }
  return markers;
}

auto UndeadAwakeningSystem::completed_wave_count(const QString& zone_id) const -> int {
  auto const* zone = find_zone(zone_id);
  return zone != nullptr ? zone->completed_waves : 0;
}

} // namespace Game::Systems
