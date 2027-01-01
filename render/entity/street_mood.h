#pragma once

#include <QVector3D>

#include <array>
#include <optional>
#include <unordered_map>
#include <vector>

#include "game/core/entity_id.h"
#include "render/frame/world_view.h"

namespace Engine::Core {
class World;
}

namespace Render::GL {

// The street reacts to nearby soldiers. In the arena a cheer takes time to
// travel across the bowl, so keep the last few reactions between snapshots.
class StreetMood {
public:
  struct ArenaView {
    const Engine::Core::World* world;
    int player;
    float time;
  };
  void begin_frame(const Engine::Core::World* snapshot,
                   const Game::Systems::OwnerRegistry* owners,
                   ArenaView games = {});

  // The way out of the general's path, nothing when he is not near.
  [[nodiscard]] auto step_aside(const QVector3D& place) const -> QVector3D;
  // How far somebody here ducks from a swung blade, 0..1.
  [[nodiscard]] auto flinch(const QVector3D& place) const -> float;
  // The crowd reacts to contact on the sand, even in the upper galleries.
  [[nodiscard]] auto arena_cheer(const QVector3D& arena) const -> float;
  // One of the public: where he is, how much it takes to rouse him, from 0 to 1, and
  // how many seconds he needs to catch on.
  struct Spectator {
    QVector3D seat;
    float calm{};
    float lag{};
  };
  // 0 while he keeps his seat, 1 once he is on his feet.
  [[nodiscard]] auto on_his_feet(const Spectator& who, float time) const -> float;
  // How many clap where they sit, from nobody at 0 to everybody at 1.
  [[nodiscard]] auto applause(const QVector3D& seat, float time) const -> float;
  [[nodiscard]] auto arena_focus() const -> const std::optional<QVector3D>& {
    return m_focus;
  }
  [[nodiscard]] auto celebration_age(float time) const -> float {
    return m_victory ? time - *m_victory : -1.0F;
  }
  // The dead come up to the public.
  [[nodiscard]] auto panic() const -> bool { return !m_dead.empty(); }
  // Away from the nearest of them: 1 for somebody at arm's length, nothing for those
  // who are out of danger.
  [[nodiscard]] auto terror(const QVector3D& place) const -> QVector3D;
  // How many people so far away cannot keep their seats any more, from 0 to 1.
  [[nodiscard]] auto dread(const QVector3D& place) const -> float;
  // Every blow that came down among the people since the games began, oldest first.
  struct Slaughter {
    QVector3D place;
    float time{};
  };
  [[nodiscard]] auto slaughter() const -> const std::vector<Slaughter>& {
    return m_slaughter;
  }
  // Goes up when the stands fill afresh.
  [[nodiscard]] auto games() const -> int { return m_games; }
  // The general, for those close enough to turn their heads, and how much.
  [[nodiscard]] auto notice(const QVector3D& place) const -> float;
  [[nodiscard]] auto general() const -> const std::optional<QVector3D>& {
    return m_general;
  }
  // How many of a house's people are still out of doors with raiders this near:
  // 1 for all of them, 0 when they have gone in and barred the door.
  [[nodiscard]] auto out_of_doors(const QVector3D& house, int owner_id) const -> float;

private:
  struct Fighter {
    Engine::Core::EntityID id{};
    QVector3D position;
    int health{};
    int max_health{};
    bool challenger{};
    bool commander{};
  };
  struct Cheer {
    QVector3D origin;
    float time{};
    float strength{};
    float duration{};
  };
  void watch_bout(std::vector<Fighter> now, float time);
  void watch_the_dead(const Engine::Core::World& snapshot, float time);
  [[nodiscard]] auto
  nearest_dead(const QVector3D& place) const -> std::optional<QVector3D>;
  // How warm the stands are after the blows up to then.
  [[nodiscard]] auto heat(float at) const -> float;
  const Engine::Core::World* m_games_world{};
  float m_last_time{};
  int m_games{};
  std::vector<Fighter> m_fighters;
  std::array<Cheer, 12> m_cheers{};
  std::optional<float> m_victory;
  std::optional<QVector3D> m_focus;
  // The dead who are up on the stands, and how many blows of each have been seen.
  std::vector<QVector3D> m_dead;
  std::unordered_map<Engine::Core::EntityID, int> m_blows_seen;
  std::vector<Slaughter> m_slaughter;

  struct Soldier {
    QVector3D position;
    int owner_id;
  };

  std::optional<QVector3D> m_general;
  float m_swing{0.0F};
  float m_cheer{0.0F};
  std::vector<Soldier> m_soldiers;
  WorldView::EnemyPairs m_enemies;
};

} // namespace Render::GL
