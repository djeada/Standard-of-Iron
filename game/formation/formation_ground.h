#pragma once

#include <QVector3D>

#include <array>
#include <optional>

#include "../systems/navigation/ground_around.h"

namespace Game::Formation::planning {

// The ground around the spot an army is sent to, for those who can pass through
// a wood and for those who have to go round it.
class FormationGround {
public:
  FormationGround(Game::Systems::Pathfinding& grid, const QVector3D& spot)
      : m_grid(grid)
      , m_spot(spot) {}

  [[nodiscard]] auto under(bool heavy) -> Game::Systems::GroundAround& {
    auto& ground = m_ground[heavy ? 1U : 0U];
    if (!ground) {
      ground.emplace(m_grid, m_spot, passability_of(heavy));
    }
    return *ground;
  }

  [[nodiscard]] auto walkable(const QVector3D& point, bool heavy) const -> bool {
    return m_grid.is_world_position_walkable(point, passability_of(heavy));
  }

  [[nodiscard]] auto cell_size() const -> float { return m_grid.grid_cell_size(); }

private:
  using Passability = Game::Systems::Pathfinding::Passability;

  [[nodiscard]] static auto passability_of(bool heavy) -> Passability {
    return heavy ? Passability::Heavy : Passability::Light;
  }

  Game::Systems::Pathfinding& m_grid;
  QVector3D m_spot;
  std::array<std::optional<Game::Systems::GroundAround>, 2> m_ground;
};

} // namespace Game::Formation::planning
