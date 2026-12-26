#pragma once

#include <QVector3D>

#include <array>
#include <cmath>
#include <numbers>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {

// The section runs around the rim and back to the first ring. Leave the
// centre open so the spokes read cleanly against a lit yard.
inline auto cart_rim() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("cart/rim"), [] {
        constexpr std::array<ProfileRing, 7> rings{{
            {0, .95F},
            {.12F, 1},
            {.88F, 1},
            {1, .95F},
            {1, .82F},
            {0, .82F},
            {0, .95F},
        }};
        return turned_profile(rings, 16, false);
      });
  return mesh;
}

// Both the grain cart and the armourer's wagon roll along X.
inline void add_cart_wheel(BuildingArchetypeDesc& desc,
                           const QVector3D& hub,
                           float radius,
                           const QVector3D& timber,
                           const QVector3D& iron,
                           BuildingStateMask states = k_building_state_mask_intact) {
  const QVector3D axis(0, 0, radius);
  BuildingPartMaterial const wood(desc, k_building_material_wood);
  desc.add_axial_mesh(
      cart_rim, hub - axis * .11F, hub + axis * .11F, radius, timber, states);
  // Seat each spoke in the hub and the rim, without crossing at the axle.
  for (int i = 0; i < 8; ++i) {
    float const angle = static_cast<float>(i) * std::numbers::pi_v<float> * .25F;
    QVector3D const radial(std::cos(angle), std::sin(angle), 0);
    desc.add_rotated_box(hub + radial * (.56F * radius),
                         QVector3D(.31F, .065F, .074F) * radius,
                         {0, 0, static_cast<float>(i) * 45.F},
                         timber * 1.18F,
                         states);
  }
  desc.add_cylinder(
      hub - axis * .16F, hub + axis * .16F, radius * .28F, timber, states);
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  desc.add_cylinder(hub - axis * .20F, hub + axis * .20F, radius * .17F, iron, states);
}

} // namespace Render::GL
