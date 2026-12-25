#pragma once

#include <QJsonObject>
#include <QString>
#include <QVector3D>

#include <functional>
#include <optional>
#include <vector>

#include "game/map/mission_definition.h"

namespace Game::Session {
class SessionContext;
}

namespace Game::Mission {

// How far a stage has come.
struct StageProgress {
  int progress = 0;
  int required = 1;
  // The share done where progress out of required is too coarse, else below zero.
  double fraction = -1.0;
  QString detail;
  QString compact_detail;

  auto operator==(const StageProgress&) const -> bool = default;
};

struct StageStatus : StageProgress {
  QString id;
  QString title;
  QString description;
  QString hint;
  QString type;

  bool complete = false;
  bool has_target = false;

  bool target_structure_present = false;
  bool target_structure_is_local = false;
  QVector3D target;

  auto operator==(const StageStatus&) const -> bool = default;
};

struct StageWorldFacts {
  float elapsed_seconds = 0.0F;
  int cleared_wave_count = 0;
};

using MissionPositionToWorld = std::function<QVector3D(const Position&)>;

class MissionStageTracker {
public:
  void configure(const MissionDefinition& mission,
                 int local_owner_id,
                 const MissionPositionToWorld& to_world);
  void clear();

  auto update(Game::Session::SessionContext& session,
              const StageWorldFacts& facts) -> bool;

  [[nodiscard]] auto has_stages() const -> bool { return !m_stages.empty(); }
  [[nodiscard]] auto stages() const -> const std::vector<StageStatus>& {
    return m_stages;
  }

  // The first stage that is not done yet, or -1.
  [[nodiscard]] auto active_index() const -> int;

  [[nodiscard]] auto active_target() const -> std::optional<QVector3D>;

  [[nodiscard]] auto serialize() const -> QJsonObject;
  void restore(const QJsonObject& state);

private:
  struct StageRule {
    MissionStage authored;
    // How many enemies of the wanted kind there were to begin with.
    std::optional<int> baseline;
  };
  struct StageTally;

  [[nodiscard]] auto
  take_stock(Game::Session::SessionContext& session) const -> std::vector<StageTally>;
  auto measure(std::size_t index,
               const StageTally& tally,
               const StageWorldFacts& facts,
               Game::Session::SessionContext& session) -> StageProgress;

  std::vector<StageRule> m_rules;
  std::vector<StageStatus> m_stages;
  int m_local_owner_id = 1;
};

} // namespace Game::Mission
