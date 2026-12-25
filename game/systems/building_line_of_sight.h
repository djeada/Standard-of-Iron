#pragma once

#include <QVector3D>

namespace Game::Systems {

class BuildingCollisionRegistry;

[[nodiscard]] auto
first_building_intersection_fraction(const BuildingCollisionRegistry& buildings,
                                     const QVector3D& start,
                                     const QVector3D& end,
                                     unsigned int ignore_entity_id = 0) -> float;

[[nodiscard]] auto has_clear_building_los(const BuildingCollisionRegistry& buildings,
                                          const QVector3D& start,
                                          const QVector3D& end,
                                          unsigned int ignore_entity_id = 0) -> bool;

// The close camera checks walls and roofs in 3D and skips them in this
// planar pass. Other sight lines keep the whole building footprint.
[[nodiscard]] auto
first_building_body_intersection_fraction(const BuildingCollisionRegistry& buildings,
                                          const QVector3D& start,
                                          const QVector3D& end,
                                          float radius,
                                          unsigned int ignore_entity_id = 0,
                                          bool skip_height_limited = false) -> float;

[[nodiscard]] auto
depenetrate_from_building_bodies(const BuildingCollisionRegistry& buildings,
                                 const QVector3D& point,
                                 float radius,
                                 bool skip_height_limited = false) -> QVector3D;

// How far the nearest walls are, looking no further than `reach`, and below zero how
// deep the point lies in them.
[[nodiscard]] auto
nearest_building_body_clearance(const BuildingCollisionRegistry& buildings,
                                const QVector3D& point,
                                float reach,
                                bool skip_height_limited = false) -> float;

} // namespace Game::Systems
