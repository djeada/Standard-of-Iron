#pragma once

#include <QVector3D>

#include <algorithm>
#include <vector>

#include "pathfinding.h"

namespace Game::Systems {

// Who is on the way: the ground he can cross, the room he takes, and whose gates open
// for him.
struct Traveller {
  Pathfinding::Passability passability{Pathfinding::Passability::Light};
  float clearance{0.0F};
  int doors_of{0};
};

// One place of a road, a step from the next. The road may pass to the left or the right
// of it as far as it has room to spare there: what lies beyond that belongs to a wall,
// a rail or a slope.
struct Waymark {
  static constexpr float k_open = 1.0e6F;

  QVector3D place;
  QVector3D right;
  float spare_left{k_open};
  float spare_right{k_open};

  // What stands beside the road stays where it is.
  [[nodiscard]] auto moved_right(float metres) const -> Waymark {
    return {.place = place + (right * metres),
            .right = right,
            .spare_left = std::max(0.0F, spare_left + metres),
            .spare_right = std::max(0.0F, spare_right - metres)};
  }
};
using Road = std::vector<Waymark>;

class RouteCorridorPlanner {
public:
  // Step by step from here to there: a company's width off everything that closes the
  // ground, and down the middle where there is less room than that. Empty if no way
  // leads out of here.
  [[nodiscard]] static auto lay(Pathfinding& pathfinder,
                                const QVector3D& start,
                                const QVector3D& destination,
                                const Traveller& traveller) -> Road;

  // The corners of that road, one after the other, without the place it starts from.
  [[nodiscard]] static auto plan(Pathfinding& pathfinder,
                                 const QVector3D& start,
                                 const QVector3D& destination,
                                 const Traveller& traveller) -> std::vector<QVector3D>;

  // The corners for one of many who go along a common road, `offset` to the right of
  // its middle where there is room for that. Empty if he cannot get onto it or off it.
  [[nodiscard]] static auto
  plan_beside(Pathfinding& pathfinder,
              const Road& common,
              const QVector3D& start,
              const QVector3D& destination,
              float offset,
              const Traveller& traveller) -> std::vector<QVector3D>;
};

} // namespace Game::Systems
