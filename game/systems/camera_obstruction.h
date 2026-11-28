#pragma once

#include <QVector3D>

#include <span>

#include "nav_grid_types.h"

namespace Game::Map {
class TerrainService;
}

namespace Game::Systems {

class BuildingCollisionRegistry;

// The static world a close camera must not pass through: buildings, wall
// crests and gate towers, authored props. Moving unit bodies are not part of
// it (see rigid_bodies.h); the camera rig decides how to treat those.
struct CameraObstructionField {
  const BuildingCollisionRegistry* buildings{nullptr};
  const Game::Map::TerrainService* terrain{nullptr};

  std::span<const GateBlocker> shut_gates{};

  float radius{0.0F};
};

[[nodiscard]] auto camera_boom_clear_fraction(const CameraObstructionField& field,
                                              const QVector3D& pivot,
                                              const QVector3D& eye) -> float;

[[nodiscard]] auto camera_body_clearance(const CameraObstructionField& field,
                                         const QVector3D& point) -> float;

[[nodiscard]] auto camera_depenetrated_point(const CameraObstructionField& field,
                                             const QVector3D& point) -> QVector3D;

} // namespace Game::Systems
