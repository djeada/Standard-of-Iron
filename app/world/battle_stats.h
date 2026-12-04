#pragma once

#include <QJsonObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <map>
#include <vector>

#include "app/world/player_defeat_watcher.h"
#include "game/core/event_manager.h"

namespace Engine::Core {
class World;
}

namespace Game::Session {
class SessionContext;
}

namespace App::World {

[[nodiscard]] auto
format_defeat_announcement(const PlayerDefeatWatcher::Defeat& defeat) -> QString;

class BattleStats {
public:
  [[nodiscard]] static auto player_stats(Game::Session::SessionContext& session,
                                         int owner_id) -> QVariantMap;

  [[nodiscard]] auto enemy_troops_defeated() const -> int { return m_troops_defeated; }
  [[nodiscard]] auto enemy_units_defeated() const -> int { return m_units_defeated; }

  [[nodiscard]] auto reset() -> bool;

  [[nodiscard]] auto note_unit_died(const Engine::Core::UnitDiedEvent& event,
                                    Engine::Core::World* world,
                                    int local_owner_id) -> bool;

  void announce_defeats(Engine::Core::World& world,
                        int local_owner_id,
                        float dt,
                        const PlayerDefeatWatcher::Announce& announce,
                        const PlayerDefeatWatcher::StillExpected& still_expected);

  // One point per army every k_timeline_interval seconds of battle: men under
  // arms, goods gathered so far, enemy men killed and own men lost so far.
  struct TimelineSample {
    float seconds{0.0F};
    int army{0};
    int harvested{0};
    int kills{0};
    int losses{0};
  };
  static constexpr double k_timeline_interval = 30.0;
  // A long battle keeps every other point and samples half as often.
  static constexpr std::size_t k_timeline_max_samples = 120;

  void sample_timeline(Game::Session::SessionContext& session,
                       Engine::Core::World& world);
  [[nodiscard]] auto timeline_of(int owner_id) const -> QVariantList;

  [[nodiscard]] auto
  serialize(Game::Session::SessionContext* session) const -> QJsonObject;
  [[nodiscard]] auto restore(const QJsonObject& state,
                             Game::Session::SessionContext* session) -> bool;

private:
  int m_troops_defeated = 0;
  int m_units_defeated = 0;
  PlayerDefeatWatcher m_defeat_watcher;
  std::map<int, std::vector<TimelineSample>> m_timeline;
  double m_timeline_interval = k_timeline_interval;
  double m_next_sample_at = 0.0;
};

} // namespace App::World
