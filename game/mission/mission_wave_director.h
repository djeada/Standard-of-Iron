#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

#include <cstddef>
#include <set>
#include <vector>

#include "game/mission/mission_setup_coordinator.h"
#include "game/systems/mission_wave_query.h"
#include "game/systems/resource_types.h"

namespace Engine::Core {
class World;
}

namespace Game::Map {
class TerrainService;
}

namespace Game::Mission {

struct WaveBeat {
  int owner_id = 0;
  int phase_index = 1;
  int phase_count = 1;
  bool final_wave = false;
};

class MissionWaveDirector : public Game::Systems::MissionWaveQuery {
public:
  struct Effects {
    QStringList announcements;
    QStringList audio_cues;
    std::vector<WaveBeat> incoming_waves;
    std::vector<WaveBeat> cleared_waves;
    std::vector<std::size_t> waves_to_spawn;
    Game::Systems::ResourceAmounts reward;
    bool dress_wounds = false;
    bool status_changed = false;
  };

  void bind(std::vector<PendingMissionWave>* waves, Engine::Core::World* world);
  void reset();

  [[nodiscard]] auto is_bridge() const -> bool;
  [[nodiscard]] auto preparing_bridge() const -> bool;
  [[nodiscard]] auto endless() const -> bool override { return m_endless; }
  // With the most waves he has held in one endless run so far.
  void unlock_endless(int best_run = 0) {
    m_endless_unlocked = true;
    m_best_run = best_run;
  }
  bool start_bridge_assault(bool endless);

  [[nodiscard]] auto elapsed() const -> float { return m_elapsed; }
  void set_elapsed(float elapsed) { m_elapsed = elapsed; }

  [[nodiscard]] auto advance(const Game::Map::TerrainService* terrain = nullptr)
      -> Effects;
  void note_spawned(std::size_t index,
                    std::vector<Engine::Core::EntityID> spawned_entity_ids);

  [[nodiscard]] auto status() const -> QVariantMap;

  [[nodiscard]] auto serialize() const -> QJsonObject;
  void restore(const QJsonObject& state);

  [[nodiscard]] auto total_wave_count() const -> int override;
  [[nodiscard]] auto cleared_wave_count() const -> int override;

private:
  [[nodiscard]] auto phase_indices() const -> std::vector<int>;
  [[nodiscard]] auto is_phase_cleared(int phase_index) const -> bool;
  [[nodiscard]] auto is_phase_spawned(int phase_index) const -> bool;
  [[nodiscard]] auto live_units_in_phase(int phase_index) const -> int;
  [[nodiscard]] auto wave_is_cleared(const PendingMissionWave& wave) const -> bool;
  [[nodiscard]] auto deed_is_done(const PendingMissionWave& wave) const -> bool;
  [[nodiscard]] auto ready_time_for(std::size_t index) const -> float;
  void publish_warden(QVariantMap& status) const;
  void begin_endless();
  void next_rising_cycle();
  void refresh_ready_times();
  void stand_down_leaderless_waves();
  void settle_cleared_phases(Effects& effects);

  std::vector<PendingMissionWave>* m_waves = nullptr;
  Engine::Core::World* m_world = nullptr;
  float m_elapsed = 0.0F;
  bool m_endless_unlocked = false;
  int m_best_run = 0;
  bool m_endless = false;
  int m_previous_risings = 0;
  std::set<int> m_settled_phases;
  std::set<int> m_commanded_owners;
  QVariantMap m_last_status;
};

} // namespace Game::Mission
