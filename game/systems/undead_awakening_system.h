#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVector3D>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <vector>

#include "game/core/system.h"
#include "game/map/undead_shrine_placement.h"
#include "game/systems/render_effects_frame.h"
#include "game/systems/undead_guardians.h"
#include "game/systems/undead_shrine.h"
#include "game/systems/undead_zone_music.h"
#include "game/systems/undead_zone_query.h"
#include "game/systems/undead_zone_runtime.h"
#include "map/map_definition.h"

namespace Engine::Core {
using EntityID = std::uint64_t;
class World;
} // namespace Engine::Core

namespace Game::Map {
class TerrainService;
}

namespace Game::Units {
class UnitFactoryRegistry;
}

namespace Game::Systems {

class GlobalStatsRegistry;
class NationRegistry;
class OwnerRegistry;
class PlayerResourceRegistry;

class UndeadAwakeningSystem : public Engine::Core::System, public UndeadZoneQuery {
public:
  struct Services {
    Game::Map::TerrainService& terrain;
    OwnerRegistry& owners;
    NationRegistry& nations;
    GlobalStatsRegistry& stats;
    PlayerResourceRegistry& economy;
    std::function<std::uint64_t()> match_seed{};
  };

  explicit UndeadAwakeningSystem(Services services);
  ~UndeadAwakeningSystem() override;

  void configure(const Game::Map::MapDefinition& map_definition);

  void set_expansion_enabled(bool enabled);
  void set_expansion_enabled(Engine::Core::World& world, bool enabled);
  [[nodiscard]] auto expansion_enabled() const -> bool { return m_expansion_enabled; }

  void set_wave_multiplier(float multiplier);
  [[nodiscard]] auto wave_multiplier() const -> float { return m_wave_multiplier; }
  // A stone can only be broken in the interval before the second rising.
  [[nodiscard]] auto break_burial_stone(const QString& zone_id, unsigned index)
      -> bool;
  [[nodiscard]] auto wave_squad_count(const QString& zone_id,
                                      int wave_index) const -> int;
  [[nodiscard]] auto reserves_iron_dragon(int owner_id) const -> bool;
  // A haunting can recall the fallen vanguard while a shrine dragon fights.
  [[nodiscard]] auto dragon_shrine(const Engine::Core::World& world,
                                   int owner_id) const -> QString;
  [[nodiscard]] auto recall_guardians(Engine::Core::World& world,
                                      int owner_id) -> bool;
  void restore_state(const QJsonArray& state);
  [[nodiscard]] auto serialize_state() const -> QJsonArray;
  void restore_expansion_state(const QJsonObject& state);
  [[nodiscard]] auto serialize_expansion_state() const -> QJsonObject;
  [[nodiscard]] auto capture_checkpoint() const -> QJsonObject;
  [[nodiscard]] auto restore_checkpoint(const QJsonObject& state) -> bool;

  void update(Engine::Core::World* world, float delta_time) override;

  [[nodiscard]] auto has_zone(const QString& zone_id) const -> bool override;
  [[nodiscard]] auto is_zone_cleared(const QString& zone_id) const -> bool override;
  [[nodiscard]] auto is_shrine_purified(const QString& zone_id) const -> bool override;
  [[nodiscard]] auto completed_wave_count(const QString& zone_id) const -> int override;

  [[nodiscard]] auto
  anchor_entity(const QString& zone_id) const -> Engine::Core::EntityID;

  [[nodiscard]] auto has_shrine(const QString& zone_id) const -> bool;
  [[nodiscard]] auto shrine_world_position(const QString& zone_id) const -> QVector3D;
  [[nodiscard]] auto shrine_prop_id(const QString& zone_id) const -> std::uint64_t;

  [[nodiscard]] auto zones_without_shrine() const -> std::vector<QString>;

  [[nodiscard]] auto
  would_wake_a_zone(float world_x, float world_z, float body_radius) const -> bool;

  struct ShrineMarker {
    QString zone_id;
    QVector3D world_position;
    bool awakened = false;
    bool cleared = false;
    bool purified = false;
    QString name;
    int wave = 0;
    int waves = 0;
    int guardians = 0;
    unsigned broken_stones = 0;
    float next_rising_seconds = 0.0F;
    // Groups still due to rise elsewhere that depend on this shrine.
    std::vector<Game::Map::UndeadWaveUnitSpawn> supporting_groups;
  };

  [[nodiscard]] auto shrine_markers() const -> std::vector<ShrineMarker>;

  [[nodiscard]] auto
  active_shrine_corruptions() const -> std::vector<ShrineCorruptionView>;
  [[nodiscard]] auto active_shrine_pulses() const -> std::vector<ShrinePulseView>;
  [[nodiscard]] auto is_corrupted_at(float world_x, float world_z) const -> bool;
  [[nodiscard]] auto converted_outpost_count() const -> int override {
    return static_cast<int>(std::count_if(
        m_active_shrines.begin(), m_active_shrines.end(), [](const auto& shrine) {
          return !shrine.original_sepulcher_shrine;
        }));
  }
  [[nodiscard]] auto active_shrine_count() const -> std::size_t {
    return m_active_shrines.size();
  }

private:
  struct ActiveShrineRecord {
    Engine::Core::EntityID entity_id = 0;
    QVector3D position;
    float radius = 16.0F;
    std::uint64_t conversion_prop_id = 0;
    bool original_sepulcher_shrine = false;
    std::uint32_t seed = 0;
  };

  struct ActiveShrinePulse {
    QVector3D position;
    float radius = 16.0F;
    float elapsed = 0.0F;
    float duration = 2.4F;
    bool purifying = true;
    std::uint32_t seed = 0;
  };

  void reconcile_shrines(Engine::Core::World& world, float delta_time);
  void publish_render_effects(Engine::Core::World& world) const;
  [[nodiscard]] auto
  corruption_radius_for_entity(Engine::Core::EntityID entity_id) const -> float;
  void ensure_factory_registry();
  [[nodiscard]] auto
  build_zone(const Game::Map::MapDefinition& map_definition,
             const Game::Map::UndeadZone& zone_definition,
             Game::Map::UndeadShrineExclusions& shrine_exclusions) -> UndeadRuntimeZone;
  void match_anchor_prop(UndeadRuntimeZone& zone) const;
  void
  update_zone(Engine::Core::World& world, UndeadRuntimeZone& zone, float delta_time);
  void announce_zone_cleared(UndeadRuntimeZone& zone) const;
  void refresh_active_spawns(Engine::Core::World& world, UndeadRuntimeZone& zone) const;
  void awaken_zone(Engine::Core::World& world, UndeadRuntimeZone& zone, int woken_by);
  void spawn_wave_units(Engine::Core::World& world,
                        UndeadRuntimeZone& zone,
                        const Game::Map::UndeadWave& wave);
  void try_spawn_next_wave(Engine::Core::World& world, UndeadRuntimeZone& zone);
  void announce_wave(const UndeadRuntimeZone& zone) const;
  void begin_wave_interval(UndeadRuntimeZone& zone) const;
  void apply_wave_multiplier(UndeadRuntimeZone& zone) const;
  [[nodiscard]] auto
  available_squads(const Game::Map::UndeadWaveUnitSpawn& spawn,
                   unsigned broken_stones = 0) const -> int;
  [[nodiscard]] auto
  should_awaken_zone(Engine::Core::World& world,
                     const UndeadRuntimeZone& zone) const -> std::optional<int>;
  [[nodiscard]] auto can_spawn_wave(const UndeadRuntimeZone& zone) const -> bool;
  [[nodiscard]] auto
  find_zone(const QString& zone_id) const -> const UndeadRuntimeZone*;
  [[nodiscard]] auto find_zone_mutable(const QString& zone_id) -> UndeadRuntimeZone*;

  Services m_services;
  UndeadShrine m_shrine;
  UndeadGuardians m_guardians;
  UndeadZoneMusic m_music;
  std::vector<UndeadRuntimeZone> m_zones;
  QHash<QString, int> m_zone_index;
  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory_registry;

  bool m_allow_mission_start_trigger = false;
  bool m_expansion_enabled = true;
  bool m_shrines_seeded = false;
  float m_wave_multiplier = 1.0F;
  std::vector<ActiveShrineRecord> m_active_shrines;
  std::vector<ActiveShrinePulse> m_pulses;
  // Shrines that have been purified once; a retaken one pays no second hoard.
  std::set<Engine::Core::EntityID> m_purified_shrines;
  // Zone shrines whose garrison broke this tick, and so already announced.
  std::vector<Engine::Core::EntityID> m_just_purified;
};

} // namespace Game::Systems
