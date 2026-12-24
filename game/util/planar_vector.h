#pragma once

#include <QVector3D>

#include "planar_math.h"

// Between the ground, where bodies stand, and the world of three axes.
namespace Game::Systems {

[[nodiscard]] inline auto
on_the_ground(const QVector3D& point) noexcept -> PlanarPoint {
  return {.x = point.x(), .z = point.z()};
}

[[nodiscard]] inline auto level(PlanarPoint way) noexcept -> QVector3D {
  return {way.x, 0.0F, way.z};
}

} // namespace Game::Systems
