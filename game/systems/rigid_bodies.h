#pragma once

#include <QVector3D>

#include <optional>
#include <vector>

#include "game/core/entity_id.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems {

// The one place that knows where rigid unit bodies (Game::Units::RigidBodyShape)
// stand. Movement, combat and the camera ask it; none of them knows which unit
// types are rigid.
struct RigidBodyBox {
  Engine::Core::EntityID id{0};
  float x{0.0F};
  float z{0.0F};
  float cosine{1.0F};
  float sine{0.0F};
  float half_x{0.0F};
  float half_z{0.0F};
  float top_y{0.0F};
};

// Live rigid bodies whose boxes, grown by `radius`, may touch the segment.
[[nodiscard]] auto
rigid_bodies_near(const Engine::Core::World* world,
                  const QVector3D& start,
                  const QVector3D& end,
                  float radius,
                  Engine::Core::EntityID ignore = 0) -> std::vector<RigidBodyBox>;

// The same, siege engines, the carcass of a fallen elephant and the boulders
// stacked over a ramp: everything solid that a body led by hand, its camera and
// its arrows meet. The questions below that take a world ask about these. Men in ranks
// pass these as they pass a stone and ask about the units alone.
[[nodiscard]] auto
solid_bodies_near(const Engine::Core::World* world,
                  const QVector3D& start,
                  const QVector3D& end,
                  float radius,
                  Engine::Core::EntityID ignore = 0) -> std::vector<RigidBodyBox>;

// True while any live unit in the world has a rigid body.
[[nodiscard]] auto any_rigid_bodies(const Engine::Core::World& world) -> bool;

// Fraction of start->end travelled before a body of `radius` enters a rigid
// box below its top; 1 when the path is clear.
[[nodiscard]] auto
first_rigid_body_intersection_fraction(const Engine::Core::World* world,
                                       const QVector3D& start,
                                       const QVector3D& end,
                                       float radius,
                                       Engine::Core::EntityID ignore = 0) -> float;

// `point` moved the shortest way out of every rigid box it overlaps.
[[nodiscard]] auto depenetrate_rigid_bodies(const Engine::Core::World* world,
                                            const QVector3D& point,
                                            float radius) -> QVector3D;

// The same questions asked of boxes gathered once, for callers that test many
// points around one place.
[[nodiscard]] auto rigid_body_clear_fraction(const std::vector<RigidBodyBox>& boxes,
                                             const QVector3D& start,
                                             const QVector3D& end,
                                             float radius) -> float;
[[nodiscard]] auto depenetrate_rigid_bodies(const std::vector<RigidBodyBox>& boxes,
                                            const QVector3D& point,
                                            float radius) -> QVector3D;

// from->to, stopped at the first rigid box and slid along its face.
[[nodiscard]] auto slide_along_rigid_bodies(const Engine::Core::World* world,
                                            const QVector3D& from,
                                            const QVector3D& to,
                                            float radius) -> QVector3D;

[[nodiscard]] auto slide_along_rigid_bodies(const std::vector<RigidBodyBox>& boxes,
                                            const QVector3D& from,
                                            const QVector3D& to,
                                            float radius) -> QVector3D;

// Highest top of a rigid box whose footprint the segment crosses, or nullopt.
// A camera above it looks over the body instead of into it.
[[nodiscard]] auto rigid_body_top_under(const Engine::Core::World* world,
                                        const QVector3D& start,
                                        const QVector3D& end,
                                        float radius) -> std::optional<float>;

} // namespace Game::Systems
