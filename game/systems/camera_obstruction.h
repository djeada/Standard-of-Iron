#pragma once

#include <QVector3D>

#include <optional>
#include <span>

#include "nav_grid_types.h"

namespace Engine::Core {
class World;
}

namespace Game::Map {
class TerrainService;
}

namespace Game::Systems {

class BuildingCollisionRegistry;

// The static world a close camera must not pass through: buildings, wall
// crests and gate towers, authored props. Low props and the rigid bodies of
// `world` (rigid_bodies.h) are only ever looked over, and the lens goes round the
// trunk of a tree.
struct CameraObstructionField {
  const BuildingCollisionRegistry* buildings{nullptr};
  const Game::Map::TerrainService* terrain{nullptr};
  const Engine::Core::World* world{nullptr};

  std::span<const GateBlocker> shut_gates{};

  float radius{0.0F};
};

// How much higher `eye` has to be to look over the low props and the rigid
// bodies its boom from `pivot` crosses. It grows from nothing as the boom comes
// near one, so an eye that follows it glides over them.
[[nodiscard]] auto camera_look_over_rise(const CameraObstructionField& field,
                                         const QVector3D& pivot,
                                         const QVector3D& eye) -> float;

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

// `point` moved aside for the trunks near it. It gives way before it meets one, and
// slides round it.
[[nodiscard]] auto camera_round_trunks(const CameraObstructionField& field,
                                       const QVector3D& point) -> QVector3D;

} // namespace Game::Systems
