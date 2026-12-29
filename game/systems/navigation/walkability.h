#pragma once

#include <QVector3D>

#include <functional>
#include <optional>

#include "pathfinding.h"
#include "systems/nav_grid_types.h"

namespace Game::Systems {

struct BodyProfile {
  float radius{0.0F};
  Pathfinding::Passability passability{Pathfinding::Passability::Light};

  bool stops_at_building_facade{false};

  // Set for a body led by hand: how high its feet are. It then meets the ground
  // as LedGround describes it instead of by navigation cells.
  std::optional<float> feet;
  float rider_lift{0.0F};

  // The route already accounts for grid clearance. Keep the physical radius
  // for collisions even when the motor only checks its centre cell.
  bool center_cell_only{false};

  [[nodiscard]] auto clearance() const -> float {
    return radius <= 0.0F || stops_at_building_facade || center_cell_only
               ? 0.0F
               : Pathfinding::traversal_clearance_for_body(radius);
  }
};

namespace Walkability {

void refresh();

[[nodiscard]] auto can_stand(const QVector3D& position,
                             const BodyProfile& profile) -> bool;

// A sweep against physical parts, including those narrower than a grid cell.
// Suitable also for a push or work approach that may bypass navigation padding.
[[nodiscard]] auto clears_buildings(const QVector3D& from,
                                    const QVector3D& to,
                                    const BodyProfile& profile) -> bool;

[[nodiscard]] auto can_traverse(const QVector3D& from,
                                const QVector3D& to,
                                const BodyProfile& profile) -> bool;

[[nodiscard]] auto penetration(const QVector3D& position,
                               const BodyProfile& profile) -> float;

[[nodiscard]] auto
nearest_standable(const QVector3D& position,
                  const BodyProfile& profile,
                  float max_search_radius,
                  const std::optional<QVector3D>& approach_from = std::nullopt,
                  const std::function<bool(const QVector3D&)>& accept = {})
    -> std::optional<QVector3D>;

[[nodiscard]] auto
standing_point_around(const QVector3D& target,
                      float preferred_bearing_radians,
                      float distance,
                      const BodyProfile& profile) -> std::optional<QVector3D>;

} // namespace Walkability

} // namespace Game::Systems
