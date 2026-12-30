#pragma once

#include <QVector3D>

#include <optional>
#include <vector>

#include "render/frame/world_view.h"

namespace Engine::Core {
class World;
}

namespace Render::GL {

// What the drawn townspeople make of the street this frame. They keep no memory:
// how far a man steps aside, how low he ducks and whether he is out of doors at
// all follow from where the general and the raiders are now, so everything eases
// in and out as they come and go.
class StreetMood {
public:
  void begin_frame(const Engine::Core::World* snapshot,
                   const Game::Systems::OwnerRegistry* owners);

  // The way out of the general's path, nothing when he is not near.
  [[nodiscard]] auto step_aside(const QVector3D& place) const -> QVector3D;
  // How far somebody here ducks from a swung blade, 0..1.
  [[nodiscard]] auto flinch(const QVector3D& place) const -> float;
  // The crowd reacts to contact on the sand, even in the upper galleries.
  [[nodiscard]] auto arena_cheer(const QVector3D& arena) const -> float;
  // The general, for those close enough to turn their heads, and how much.
  [[nodiscard]] auto notice(const QVector3D& place) const -> float;
  [[nodiscard]] auto general() const -> const std::optional<QVector3D>& {
    return m_general;
  }
  // How many of a house's people are still out of doors with raiders this near:
  // 1 for all of them, 0 when they have gone in and barred the door.
  [[nodiscard]] auto out_of_doors(const QVector3D& house, int owner_id) const -> float;

private:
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
