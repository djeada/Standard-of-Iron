#pragma once

#include <QJsonObject>
#include <QStringList>
#include <QVariantMap>
#include <QVector3D>

#include <cstdint>
#include <span>
#include <vector>

#include "game/core/entity_id.h"
#include "game/mission/mission_convoy.h"
#include "game/mission/mission_errands.h"
#include "game/mission/mission_evacuation.h"
#include "game/mission/mission_haunting.h"
#include "game/mission/mission_setup_coordinator.h"
#include "game/mission/mission_wave_director.h"
#include "game/mission/mission_waves.h"
#include "game/mission/sepulcher_watch.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems {
struct LevelSnapshot;
class VictoryService;
} // namespace Game::Systems

class CampaignManager;

namespace Game::Mission {

struct MissionFrameEffects {
  QStringList announcements;
  QStringList audio_cues;
  std::vector<Game::Mission::WaveBeat> incoming_waves;
  std::vector<Game::Mission::WaveBeat> cleared_waves;
  // What a finished errand or a dead officer laid to rest paid. It goes no further than
  // the purse and the pack.
  Game::Mission::MissionErrands::Update errand;
  Game::Mission::MissionHaunting::Update haunting;
  Game::Systems::ResourceAmounts reward;
  bool reward_granted = false;
  bool wave_status_changed = false;
  bool owner_info_changed = false;
};

struct MissionWaveBinding {
  Engine::Core::World* world = nullptr;
  const Game::Systems::LevelSnapshot* level = nullptr;
  CampaignManager* campaign = nullptr;
  Game::Systems::VictoryService* victory_service = nullptr;
  int local_owner_id = 1;
  const Game::Map::TerrainService* terrain = nullptr;
};

class MissionWaveRuntime {
public:
  static constexpr const char* k_play_time_key = "play_time_seconds";

  [[nodiscard]] auto elapsed() const -> float { return static_cast<float>(m_elapsed); }
  [[nodiscard]] auto director() -> Game::Mission::MissionWaveDirector& {
    return m_director;
  }
  [[nodiscard]] auto status() const -> QVariantMap {
    auto result = m_director.status();
    m_evacuation.publish(result);
    return result;
  }
  [[nodiscard]] auto convoy_status() const -> QVariantMap {
    return m_convoy.status(elapsed(), m_waves);
  }
  [[nodiscard]] auto watch_status(Engine::Core::World& world,
                                  int owner) const -> QVariantMap {
    return m_watch.status(world, owner, m_waves);
  }
  [[nodiscard]] auto has_convoy() const -> bool { return m_convoy.active(); }
  // What a commander on foot could be seeing to, most pressing first.
  [[nodiscard]] auto side_tasks() const -> QVariantList {
    return m_haunting.status() + m_errands.status();
  }
  [[nodiscard]] auto pending_waves() const -> const std::vector<PendingMissionWave>& {
    return m_waves;
  }
  [[nodiscard]] auto serialize() const -> QJsonObject;
  [[nodiscard]] auto has_waves() const -> bool { return !m_waves.empty(); }
  [[nodiscard]] auto owner_has_unspawned_waves(int owner_id) const -> bool;

  void reset();

  void bind_after_setup(const MissionWaveBinding& binding,
                        std::vector<Game::Mission::PendingMissionWave> waves,
                        std::vector<Game::Mission::PendingMissionEvent> events);

  void restore(const MissionWaveBinding& binding, const QJsonObject& wave_state);

  [[nodiscard]] auto advance(const MissionWaveBinding& binding,
                             float delta_seconds,
                             bool hold_clock) -> MissionFrameEffects;

private:
  [[nodiscard]] auto fire_due_events(Engine::Core::World& world) -> QStringList;
  void offer_endless(const MissionWaveBinding& binding);
  void watch_duel(const MissionWaveBinding& binding,
                  std::span<const Engine::Core::EntityID> challengers);
  void update_duel_crowd(Engine::Core::World& world, QStringList& audio_cues);

  struct DuelCrowd {
    Engine::Core::EntityID player = Engine::Core::NULL_ENTITY;
    std::vector<Engine::Core::EntityID> challengers;
    // Of all who have come to fight him, now and when the bout began.
    int challengers_health = 0;
    int challengers_strength = 0;
    int player_health = 0;
    std::uint32_t perfect_guards = 0;
    bool first_blood = false;
    bool last_stand = false;
    double next_reaction = 0.0;
  };

  DuelCrowd m_duel;
  double m_elapsed = 0.0;
  std::vector<Game::Mission::PendingMissionWave> m_waves;
  std::vector<Game::Mission::PendingMissionEvent> m_events;
  Game::Mission::MissionWaveDirector m_director;
  Game::Mission::MissionWaves m_spawner;
  Game::Mission::MissionConvoy m_convoy;
  Game::Mission::MissionErrands m_errands;
  Game::Mission::MissionEvacuation m_evacuation;
  Game::Mission::MissionHaunting m_haunting;
  SepulcherWatch m_watch;
};

} // namespace Game::Mission
