#pragma once

#include <QVector3D>

#include <vector>

#include "game/core/entity_id.h"
#include "game/util/turned_box.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems {

// The one place that knows where the bodies stand that are solid and neither a house
// nor a prop. Movement, combat and the camera ask it; none of them knows which unit
// types are rigid.
struct SolidBody {
  TurnedBox ground;
  // Whoever is higher than this passes over it.
  float top_y{0.0F};
};

// Wagons, siege engines, the horses that wait in a stable, the carcass of a fallen
// elephant and the boulders stacked over a ramp: everything of that kind which a body
// of `radius`, led by hand, may touch on its way, and so may its camera and its arrows.
[[nodiscard]] auto
solid_bodies_near(const Engine::Core::World* world,
                  const QVector3D& start,
                  const QVector3D& end,
                  float radius,
                  Engine::Core::EntityID ignore = 0) -> std::vector<SolidBody>;

// The ground under what men in ranks walk round though it is neither a house nor a
// prop: the wagons and the waiting horses. The rest they pass as they pass a stone.
[[nodiscard]] auto
standing_grounds(const Engine::Core::World& world) -> std::vector<TurnedBox>;

// Fraction of start->end travelled before a body of `radius` enters one of them below
// its top; 1 when the path is clear.
[[nodiscard]] auto
first_rigid_body_intersection_fraction(const Engine::Core::World* world,
                                       const QVector3D& start,
                                       const QVector3D& end,
                                       float radius,
                                       Engine::Core::EntityID ignore = 0) -> float;

// The same question asked of bodies gathered once, by callers that test many steps
// around one place.
[[nodiscard]] auto rigid_body_clear_fraction(const std::vector<SolidBody>& bodies,
                                             const QVector3D& start,
                                             const QVector3D& end,
                                             float radius) -> float;

// `point` moved the shortest way out of every one of them it overlaps.
[[nodiscard]] auto depenetrate_rigid_bodies(const Engine::Core::World* world,
                                            const QVector3D& point,
                                            float radius) -> QVector3D;

// from->to, stopped at the first of them and slid along its face.
[[nodiscard]] auto slide_along_rigid_bodies(const Engine::Core::World* world,
                                            const QVector3D& from,
                                            const QVector3D& to,
                                            float radius) -> QVector3D;

} // namespace Game::Systems
