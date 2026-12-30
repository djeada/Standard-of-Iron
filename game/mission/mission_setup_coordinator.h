#pragma once

#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector3D>

#include <optional>
#include <vector>

#include "game/map/mission_definition.h"
#include "game/map/mission_stage_tracker.h"
#include "game/mission/difficulty_profile.h"
#include "game/systems/match_snapshot.h"
#include "game/systems/nation_id.h"

class CampaignManager;

namespace Game::Systems {
class NationRegistry;
}

namespace Engine::Core {
class World;
}

namespace Game::Mission {

struct PendingMissionWave {
  int owner_id = 0;
  Game::Systems::NationID nation_id = Game::Systems::NationID::RomanRepublic;
  QString ai_id;
  QString label;
  QString convoy_checkpoint;
  float checkpoint_reached_at = -1.0F;
  std::optional<QVector3D> camp;
  bool waits_for_horn = false;
  // When the commander rode into the camp ahead of his wagons; -1 until then.
  float camp_found_at = -1.0F;
  [[nodiscard]] auto camp_lies_in_wait() const -> bool {
    return camp.has_value() && !spawned && camp_found_at < 0.0F &&
           checkpoint_reached_at < 0.0F;
  }
  bool reinforcement = false;
  // A reinforcement that waits for a deed, and joins the commander when it
  // comes.
  std::optional<QVector3D> capture_site;
  QString cleared_zone;
  bool joins_commander = false;
  float trigger_time = 0.0F;
  Game::Mission::WaveTriggerMode trigger = Game::Mission::WaveTriggerMode::Time;
  float grace_seconds = Game::Mission::k_default_wave_grace_seconds;
  float warning_seconds = Game::Mission::k_default_wave_warning_seconds;
  std::optional<int> authored_phase;
  int phase_index = 1;
  int phase_count = 1;
  static constexpr int k_no_last_phase = 0;
  QVector3D entry_world_position{0.0F, 0.0F, 0.0F};
  std::vector<QVector3D> entry_world_positions;
  QVector3D defense_reference_world_position{0.0F, 0.0F, 0.0F};
  std::vector<Game::Mission::WaveComposition> composition;

  std::vector<Game::Mission::WaveComposition> baseline_composition;
  Game::Systems::ResourceAmounts clear_reward;
  bool final_wave = false;
  bool spawned = false;
  bool warned = false;
  bool cleared = false;
  float ready_at = -1.0F;
  float cleared_at = -1.0F;
  std::vector<Engine::Core::EntityID> spawned_entity_ids;

  [[nodiscard]] auto entry_positions() const -> std::vector<QVector3D> {
    if (!entry_world_positions.empty()) {
      return entry_world_positions;
    }
    return {entry_world_position};
  }
};

[[nodiscard]] auto
mission_position_to_world(const Game::Mission::Position& position,
                          const Game::Map::MapDefinition* map_def,
                          const Game::Systems::LevelSnapshot& level) -> QVector3D;

[[nodiscard]] auto make_mission_position_to_world(
    const Game::Systems::LevelSnapshot& level) -> Game::Mission::MissionPositionToWorld;

struct PendingMissionEvent {
  float trigger_time = 0.0F;
  QString text;

  QString rockfall_trap;
  bool fired = false;
};

[[nodiscard]] auto
build_pending_mission_events(const Game::Mission::MissionDefinition& mission)
    -> std::vector<PendingMissionEvent>;

struct MissionWaveBuildContext {
  const Game::Mission::MissionDefinition& mission;
  QString mission_difficulty;
  const Game::Systems::LevelSnapshot& level;
  const Game::Systems::NationRegistry& nations;
  QVector3D defense_reference_world_position{0.0F, 0.0F, 0.0F};
  int local_owner_id = 1;
};

struct MissionSetupApplyContext {
  Engine::Core::World& world;
  CampaignManager& campaign;
  Game::Systems::LevelSnapshot& level;
  int& selected_player_id;
  int local_owner_id;
  std::vector<PendingMissionWave>& pending_waves;

  const Game::Mission::MatchDifficulty* difficulty = nullptr;
};

struct MissionSetupEffects {
  bool selected_player_changed = false;
  bool center_camera_on_local_forces = false;
  bool troop_count_changed = false;
  bool owner_info_changed = false;

  bool rebuild_entity_cache = false;
};

struct SkirmishCommanderSetupContext {
  Engine::Core::World& world;
  CampaignManager* campaign;
  const Game::Systems::LevelSnapshot& level;
  int local_owner_id;
};

struct SkirmishCommanderSetupEffects {
  QStringList mission_announcements;
};

struct MissionWaveContext {
  Engine::Core::World& world;
  const Game::Systems::LevelSnapshot& level;
  float campaign_mission_elapsed;
};

struct MissionWaveEffects {
  QStringList mission_announcements;
  std::vector<Engine::Core::EntityID> spawned_entity_ids;
};

class MissionSetupCoordinator {
public:
  [[nodiscard]] auto
  apply_mission_setup(const MissionSetupApplyContext& ctx) const -> MissionSetupEffects;

  [[nodiscard]] auto apply_skirmish_commander_setup(
      const SkirmishCommanderSetupContext& ctx,
      const QVariantList& player_configs) const -> SkirmishCommanderSetupEffects;
};

} // namespace Game::Mission
