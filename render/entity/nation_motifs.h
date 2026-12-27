#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_state.h"
#include "render/entity/fire_stand.h"

namespace Render::GL::Motif {

namespace Rome {
inline constexpr QVector3D k_tufa{0.40F, 0.36F, 0.31F};
inline constexpr QVector3D k_tufa_dark{0.29F, 0.26F, 0.23F};
inline constexpr QVector3D k_oxblood{0.598F, 0.063F, 0.104F};
inline constexpr QVector3D k_bronze{0.46F, 0.38F, 0.22F};
inline constexpr QVector3D k_verdigris{0.30F, 0.44F, 0.38F};
inline constexpr QVector3D k_soot{0.13F, 0.11F, 0.10F};
inline constexpr QVector3D k_bone{0.84F, 0.80F, 0.70F};
inline constexpr QVector3D k_terracotta{0.56F, 0.27F, 0.18F};
} // namespace Rome

namespace Carthage {
inline constexpr QVector3D k_basalt{0.21F, 0.20F, 0.21F};
inline constexpr QVector3D k_basalt_light{0.31F, 0.29F, 0.30F};
inline constexpr QVector3D k_blue{0.036F, 0.405F, 0.394F};
inline constexpr QVector3D k_purple{0.40F, 0.14F, 0.38F};
inline constexpr QVector3D k_bronze{0.62F, 0.46F, 0.21F};
inline constexpr QVector3D k_bone{0.90F, 0.86F, 0.74F};
inline constexpr QVector3D k_cedar{0.30F, 0.20F, 0.15F};
inline constexpr QVector3D k_whitewash{0.93F, 0.90F, 0.82F};
} // namespace Carthage

inline constexpr auto k_intact = k_building_state_mask_intact;

[[nodiscard]] inline auto
surface_top(const BuildingArchetypeDesc& desc,
            float x,
            float z,
            float ceiling = std::numeric_limits<float>::max(),
            BuildingStateMask visible = BuildingStateMask::Normal) -> float {
  float best = 0.0F;
  const auto consider = [&](float y) {
    if (y <= ceiling && y > best) {
      best = y;
    }
  };
  for (const BuildingPartDesc& part : desc.parts()) {
    if ((part.states & visible) == BuildingStateMask::None) {
      continue;
    }
    switch (part.kind) {
    case BuildingPartKind::Box:
    case BuildingPartKind::PaletteBox:
      if (std::abs(x - part.point_a.x()) <= part.point_b.x() &&
          std::abs(z - part.point_a.z()) <= part.point_b.z()) {
        consider(part.point_a.y() + part.point_b.y());
      }
      break;
    case BuildingPartKind::RotatedBox:
    case BuildingPartKind::PaletteRotatedBox: {
      QMatrix4x4 turn;
      turn.rotate(part.euler_deg.z(), 0.0F, 0.0F, 1.0F);
      turn.rotate(part.euler_deg.y(), 0.0F, 1.0F, 0.0F);
      turn.rotate(part.euler_deg.x(), 1.0F, 0.0F, 0.0F);
      const QMatrix4x4 back = turn.transposed();
      const QVector3D origin =
          back.mapVector(QVector3D(x - part.point_a.x(), 0.0F, z - part.point_a.z()));
      const QVector3D up = back.mapVector(QVector3D(0.0F, 1.0F, 0.0F));
      float low = -std::numeric_limits<float>::max();
      float high = std::numeric_limits<float>::max();
      bool inside = true;
      for (int axis = 0; axis < 3 && inside; ++axis) {
        const float half = part.point_b[axis];
        if (std::abs(up[axis]) < 1.0e-5F) {
          inside = std::abs(origin[axis]) <= half;
          continue;
        }
        const float a = (-half - origin[axis]) / up[axis];
        const float b = (half - origin[axis]) / up[axis];
        low = std::max(low, std::min(a, b));
        high = std::min(high, std::max(a, b));
      }
      if (inside && low <= high) {
        consider(part.point_a.y() + high);
      }
      break;
    }
    case BuildingPartKind::TaperedBox:
      // Only a flat top that still covers the point can carry an ornament.
      if (std::abs(x - part.point_a.x()) <= part.point_b.x() * part.taper.top_x &&
          std::abs(z - part.point_a.z()) <= part.point_b.z() * part.taper.top_z) {
        consider(part.point_a.y() + part.point_b.y());
      }
      break;
    case BuildingPartKind::Extrusion: {
      const ExtrusionAxes axes = extrusion_axes(part.axis);
      const QVector3D at = (QVector3D(x, 0.0F, z) - part.point_a) / part.point_b;
      if (axes.up != 1) {
        if (std::abs(at.x()) <= 1.0F && std::abs(at.z()) <= 1.0F) {
          consider(part.point_a.y() + part.point_b.y());
        }
        break;
      }
      if (std::abs(at[axes.along]) > 1.0F) {
        break;
      }
      // The highest place where the section stands over this point.
      const std::size_t points = part.outline.size();
      for (std::size_t i = 0; i < points; ++i) {
        QVector2D a = part.outline[i];
        QVector2D b = part.outline[(i + 1) % points];
        if (a.x() > b.x()) {
          std::swap(a, b);
        }
        if (at[axes.across] < a.x() || at[axes.across] > b.x()) {
          continue;
        }
        const float run = b.x() - a.x();
        const float share = run > 1.0e-6F ? (at[axes.across] - a.x()) / run : 0.0F;
        consider(part.point_a.y() +
                 (part.point_b.y() * (run > 1.0e-6F ? a.y() + ((b.y() - a.y()) * share)
                                                    : std::max(a.y(), b.y()))));
      }
      break;
    }
    case BuildingPartKind::Cloth:
    case BuildingPartKind::Water:
      // Nothing stands on a cloth or on water.
      break;
    case BuildingPartKind::Cylinder:
    case BuildingPartKind::PaletteCylinder:
    case BuildingPartKind::AxialMesh:
    case BuildingPartKind::Cone: {
      const QVector3D axis = part.point_b - part.point_a;
      const float flat = (axis.x() * axis.x()) + (axis.z() * axis.z());
      float t = 0.0F;
      if (flat > 1.0e-8F) {
        t = std::clamp((((x - part.point_a.x()) * axis.x()) +
                        ((z - part.point_a.z()) * axis.z())) /
                           flat,
                       0.0F,
                       1.0F);
      }
      const QVector3D on_axis = part.point_a + (axis * t);
      if (std::hypot(x - on_axis.x(), z - on_axis.z()) <= part.radius) {
        consider(flat > (axis.y() * axis.y())
                     ? on_axis.y() + part.radius
                     : std::max(part.point_a.y(), part.point_b.y()));
      }
      break;
    }
    }
  }
  return best;
}

class Setter {
public:
  Setter(const BuildingArchetypeDesc& desc, BuildingState state)
      : m_desc(&desc)
      , m_visible(state == BuildingState::Normal
                      ? BuildingStateMask::Normal
                      : (state == BuildingState::Damaged
                             ? BuildingStateMask::Damaged
                             : BuildingStateMask::Destroyed)) {}

  [[nodiscard]] auto
  at(float x,
     float z,
     float ceiling = std::numeric_limits<float>::max()) const -> QVector3D {
    return {x, surface_top(*m_desc, x, z, ceiling, m_visible), z};
  }

  [[nodiscard]] auto
  highest(float x0, float x1, float z0, float z1, int steps = 12) const -> QVector3D {
    QVector3D best(0.5F * (x0 + x1), 0.0F, 0.5F * (z0 + z1));
    for (int ix = 0; ix <= steps; ++ix) {
      for (int iz = 0; iz <= steps; ++iz) {
        const QVector3D point =
            at(x0 + ((x1 - x0) * static_cast<float>(ix) / static_cast<float>(steps)),
               z0 + ((z1 - z0) * static_cast<float>(iz) / static_cast<float>(steps)));
        if (point.y() > best.y() + 1.0e-4F) {
          best = point;
        }
      }
    }
    return best;
  }

private:
  const BuildingArchetypeDesc* m_desc;
  BuildingStateMask m_visible;
};

inline void add_plinth(BuildingArchetypeDesc& desc,
                       float x0,
                       float x1,
                       float z0,
                       float z1,
                       float foot,
                       float height,
                       const QVector3D& stone,
                       float proud = 0.035F) {
  BuildingPartMaterial const material(desc, k_building_material_stone);
  const float half_y = height * 0.5F;
  const float mid_y = foot + half_y;
  const float mid_x = (x0 + x1) * 0.5F;
  const float mid_z = (z0 + z1) * 0.5F;
  const float half_x = (x1 - x0) * 0.5F + proud;
  const float half_z = (z1 - z0) * 0.5F + proud;
  const float band = proud + 0.03F;
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(mid_x, mid_y, mid_z + (side * (half_z - band * 0.5F))),
                 QVector3D(half_x, half_y, band * 0.5F),
                 weathered(stone, side > 0.0F ? 3 : 7, 0.06F));
    desc.add_box(QVector3D(mid_x + (side * (half_x - band * 0.5F)), mid_y, mid_z),
                 QVector3D(band * 0.5F, half_y * 0.985F, half_z - band),
                 weathered(stone, side > 0.0F ? 11 : 13, 0.06F));
  }
}

// A fire in what its nation burns it in: `stand` with the rim of its bowl so high over
// its foot, and the coals in it. Carthage burns soul fire, see fire.h.
struct FirePlace {
  BuildingMeshSource* stand;
  float rim;
  float radius;
  QVector3D metal;
  bool soul{false};
};

inline void add_fire(BuildingArchetypeDesc& desc,
                     const FirePlace& place,
                     const QVector3D& foot,
                     float scale) {
  const QVector3D up(0.0F, scale, 0.0F);
  const QVector3D rim = foot + (up * place.rim);
  {
    BuildingPartMaterial const metal(desc, k_building_material_metal);
    desc.add_axial_mesh(
        *place.stand, foot, rim, place.radius * scale, place.metal, k_intact);
  }
  {
    BuildingPartMaterial const stone(desc, k_building_material_stone);
    desc.add_axial_mesh(FireStand::coals,
                        rim - (up * 0.022F),
                        rim + (up * 0.010F),
                        place.radius * 0.80F * scale,
                        Rome::k_soot,
                        k_intact);
  }
  desc.add_fire(
      {.at = rim, .radius = place.radius * 1.15F * scale, .soul = place.soul});
}

inline void add_roman_tripod_fire(BuildingArchetypeDesc& desc,
                                  const QVector3D& base,
                                  float scale = 1.0F) {
  static constexpr FirePlace k_place{.stand = FireStand::tripod,
                                     .rim = 0.36F,
                                     .radius = 0.095F,
                                     .metal = Rome::k_bronze};
  add_fire(desc, k_place, base, scale);
}

// The low bowl on a pillar or beside a flight of steps, with the fire of either nation.
inline void add_fire_bowl(BuildingArchetypeDesc& desc,
                          const QVector3D& base,
                          bool punic,
                          float scale = 1.0F) {
  static constexpr FirePlace k_rome{.stand = FireStand::bowl,
                                    .rim = 0.095F,
                                    .radius = 0.092F,
                                    .metal = Rome::k_bronze};
  static constexpr FirePlace k_carthage{.stand = FireStand::bowl,
                                        .rim = 0.095F,
                                        .radius = 0.092F,
                                        .metal = Carthage::k_bronze,
                                        .soul = true};
  add_fire(desc, punic ? k_carthage : k_rome, base, scale);
}

inline void add_punic_incense_stand(BuildingArchetypeDesc& desc,
                                    const QVector3D& base,
                                    float scale = 1.0F) {
  static constexpr FirePlace k_place{.stand = FireStand::thymiaterion,
                                     .rim = 0.46F,
                                     .radius = 0.074F,
                                     .metal = Carthage::k_bronze,
                                     .soul = true};
  add_fire(desc, k_place, base, scale);
}

inline void add_punic_stele(BuildingArchetypeDesc& desc,
                            const QVector3D& base,
                            float scale = 1.0F,
                            float facing = 1.0F,
                            int salt = 0,
                            bool faces_x = false) {
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  const float s = scale;

  const auto turned = [&](const QVector3D& v) {
    return faces_x ? QVector3D(v.z(), v.y(), v.x()) : v;
  };
  const QVector3D slab = weathered(Carthage::k_basalt_light, salt + 3, 0.10F);
  desc.add_box(base + turned(QVector3D(0.0F, 0.018F * s, 0.0F)),
               turned(QVector3D(0.075F, 0.018F, 0.048F)) * s,
               Carthage::k_basalt,
               k_intact);
  desc.add_box(base + turned(QVector3D(0.0F, 0.150F * s, 0.0F)),
               turned(QVector3D(0.055F, 0.115F, 0.026F)) * s,
               slab,
               k_intact);
  desc.add_rotated_box(base + turned(QVector3D(0.0F, 0.262F * s, 0.0F)),
                       turned(QVector3D(0.039F, 0.039F, 0.026F)) * s,
                       faces_x ? QVector3D(45.0F, 0.0F, 0.0F)
                               : QVector3D(0.0F, 0.0F, 45.0F),
                       slab,
                       k_intact);
  const float out = facing * 0.028F * s;

  desc.add_box(base + turned(QVector3D(0.0F, 0.085F * s, out)),
               turned(QVector3D(0.032F, 0.012F, 0.004F)) * s,
               Carthage::k_whitewash,
               k_intact);
  desc.add_box(base + turned(QVector3D(0.0F, 0.112F * s, out)),
               turned(QVector3D(0.020F, 0.015F, 0.004F)) * s,
               Carthage::k_whitewash,
               k_intact);
  desc.add_box(base + turned(QVector3D(0.0F, 0.140F * s, out)),
               turned(QVector3D(0.036F, 0.006F, 0.004F)) * s,
               Carthage::k_whitewash,
               k_intact);
  desc.add_cylinder(
      base + turned(QVector3D(0.0F, 0.170F * s, out - (facing * 0.004F * s))),
      base + turned(QVector3D(0.0F, 0.170F * s, out + (facing * 0.004F * s))),
      0.016F * s,
      Carthage::k_whitewash,
      k_intact);
}

} // namespace Render::GL::Motif
