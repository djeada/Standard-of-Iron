#pragma once

#include <QVector3D>

#include <limits>
#include <optional>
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

  // Props whose top is no higher than this are seen over, not retracted from:
  // a rig that sets it lifts its eye over them (camera_see_over_top_under) and
  // they leave the boom, clearance and depenetration tests. A statue or cart
  // beside the commander otherwise pulled the lens into his head.
  float see_over_below_y{-std::numeric_limits<float>::infinity()};
};

// Highest top of a prop the camera sees over whose footprint the boom from
// `pivot` to `eye` crosses, or nullopt.
[[nodiscard]] auto
camera_see_over_top_under(const CameraObstructionField& field,
                          const QVector3D& pivot,
                          const QVector3D& eye) -> std::optional<float>;

// The sight line and the camera boom meet the same facades, roof slopes,
// parapets and gate doors. Only the camera adds a lens radius and props.
[[nodiscard]] auto building_clear_fraction(const CameraObstructionField& field,
                                           const QVector3D& start,
                                           const QVector3D& end) -> float;

[[nodiscard]] auto camera_boom_clear_fraction(const CameraObstructionField& field,
                                              const QVector3D& pivot,
                                              const QVector3D& eye) -> float;

[[nodiscard]] auto camera_body_clearance(const CameraObstructionField& field,
                                         const QVector3D& point) -> float;

// The underside of the roof over `point`, for a commander who has walked
// under an arcade. The lens has to stay below it with him.
[[nodiscard]] auto camera_ceiling_over(const CameraObstructionField& field,
                                       const QVector3D& point) -> std::optional<float>;

[[nodiscard]] auto camera_depenetrated_point(const CameraObstructionField& field,
                                             const QVector3D& point) -> QVector3D;

} // namespace Game::Systems
