#pragma once

#include <QVector3D>

#include <algorithm>
#include <cstdint>

#include "render/entity/building_archetype_desc.h"

// The shapes that crown a fortification. Rome squares its merlons off under a
// capstone; Carthage rounds them like its stelae, as Phoenician walls did.
namespace Render::GL::Battlement {

enum class Crenel : std::uint8_t {
  Plain,
  Capped,
  Rounded,
};

struct MerlonColors {
  QVector3D body;
  QVector3D cap;
};

// `half` is the footprint (x and z) and `height` the full rise from `foot`.
// A merlon runs along x unless `along_z`.
inline void add_merlon(BuildingArchetypeDesc& desc,
                       Crenel crenel,
                       const QVector3D& foot,
                       const QVector3D& half,
                       float height,
                       const MerlonColors& colors,
                       BuildingStateMask states = BuildingStateMask::All,
                       bool along_z = false) {
  const float half_x = half.x();
  const float half_z = half.z();
  switch (crenel) {
  case Crenel::Plain:
    desc.add_box(foot + QVector3D(0.0F, height * 0.5F, 0.0F),
                 QVector3D(half_x, height * 0.5F, half_z),
                 colors.body,
                 states);
    break;
  case Crenel::Capped: {
    const float cap = std::min(height * 0.22F, 0.10F);
    const float body = height - cap;
    desc.add_box(foot + QVector3D(0.0F, body * 0.5F, 0.0F),
                 QVector3D(half_x, body * 0.5F, half_z),
                 colors.body,
                 states);
    constexpr float k_proud = 0.022F;
    desc.add_box(foot + QVector3D(0.0F, body + cap * 0.5F, 0.0F),
                 QVector3D(half_x + k_proud, cap * 0.5F, half_z + k_proud),
                 colors.cap,
                 states);
    break;
  }
  case Crenel::Rounded: {
    const float radius = std::min(along_z ? half_z : half_x, height * 0.8F);
    const float shoulder = height - radius;
    desc.add_box(foot + QVector3D(0.0F, shoulder * 0.5F, 0.0F),
                 QVector3D(half_x, shoulder * 0.5F, half_z),
                 colors.body,
                 states);
    const QVector3D through =
        along_z ? QVector3D(half_x, 0.0F, 0.0F) : QVector3D(0.0F, 0.0F, half_z);
    const QVector3D crown = foot + QVector3D(0.0F, shoulder, 0.0F);
    desc.add_cylinder(crown - through, crown + through, radius, colors.cap, states);
    break;
  }
  }
}

// A parapet walk round a rectangular roof: a low breastwork, a merlon on
// every corner and `per_x`/`per_z` more along each side. `center.y()` is the
// deck the parapet stands on.
struct Parapet {
  QVector3D center;
  float half_x{1.0F};
  float half_z{1.0F};
  float wall_thickness{0.10F};
  float breast_height{0.16F};
  float merlon_height{0.30F};
  float merlon_half_length{0.16F};
  float corner_half{0.16F};
  int per_x{1};
  int per_z{1};
  MerlonColors colors;
  BuildingStateMask states{BuildingStateMask::All};
  // Bit i set: merlon i (counted round the ring) has fallen and is left out.
  std::uint32_t fallen{0U};
};

inline void
add_parapet(BuildingArchetypeDesc& desc, Crenel crenel, const Parapet& parapet) {
  const float reach_x = parapet.half_x - parapet.wall_thickness;
  const float reach_z = parapet.half_z - parapet.wall_thickness;
  const float breast_y = parapet.center.y() + parapet.breast_height * 0.5F;
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box(
        QVector3D(parapet.center.x(), breast_y, parapet.center.z() + side * reach_z),
        QVector3D(parapet.half_x, parapet.breast_height * 0.5F, parapet.wall_thickness),
        parapet.colors.body,
        parapet.states);
    desc.add_box(
        QVector3D(parapet.center.x() + side * reach_x, breast_y, parapet.center.z()),
        QVector3D(parapet.wall_thickness,
                  parapet.breast_height * 0.5F,
                  reach_z - parapet.wall_thickness),
        parapet.colors.body,
        parapet.states);
  }

  const float foot_y = parapet.center.y() + parapet.breast_height;
  int index = 0;
  const auto place = [&](float x, float z, const QVector3D& half, bool along_z) {
    if ((parapet.fallen & (1U << static_cast<unsigned>(index++ % 32))) != 0U) {
      return;
    }
    add_merlon(desc,
               crenel,
               QVector3D(parapet.center.x() + x, foot_y, parapet.center.z() + z),
               half,
               parapet.merlon_height,
               parapet.colors,
               parapet.states,
               along_z);
  };
  const float corner_half = parapet.corner_half;
  const float corner_x = parapet.half_x - corner_half;
  const float corner_z = parapet.half_z - corner_half;
  for (const float sx : {-1.0F, 1.0F}) {
    for (const float sz : {-1.0F, 1.0F}) {
      place(sx * corner_x,
            sz * corner_z,
            QVector3D(corner_half, 0.0F, corner_half),
            false);
    }
  }
  for (int i = 0; i < parapet.per_x; ++i) {
    const float along = corner_x * (2.0F * (static_cast<float>(i) + 1.0F) /
                                        (static_cast<float>(parapet.per_x) + 1.0F) -
                                    1.0F);
    for (const float side : {-1.0F, 1.0F}) {
      place(along,
            side * reach_z,
            QVector3D(parapet.merlon_half_length, 0.0F, parapet.wall_thickness),
            false);
    }
  }
  for (int i = 0; i < parapet.per_z; ++i) {
    const float along = corner_z * (2.0F * (static_cast<float>(i) + 1.0F) /
                                        (static_cast<float>(parapet.per_z) + 1.0F) -
                                    1.0F);
    for (const float side : {-1.0F, 1.0F}) {
      place(side * reach_x,
            along,
            QVector3D(parapet.wall_thickness, 0.0F, parapet.merlon_half_length),
            true);
    }
  }
}

// The Egyptian gorge that Punic builders set under every roof line: a roll
// moulding, a flaring throat and a flat fillet on top.
inline void add_cavetto_cornice(BuildingArchetypeDesc& desc,
                                const QVector3D& foot,
                                float half_x,
                                float half_z,
                                float height,
                                float flare,
                                const QVector3D& throat,
                                const QVector3D& fillet,
                                BuildingStateMask states = BuildingStateMask::All) {
  const float roll = height * 0.16F;
  const float gorge = height * 0.58F;
  const float cap = height - roll - gorge;
  desc.add_box(foot + QVector3D(0.0F, roll * 0.5F, 0.0F),
               QVector3D(half_x + flare * 0.22F, roll * 0.5F, half_z + flare * 0.22F),
               fillet,
               states);
  const float wide_x = half_x + flare;
  const float wide_z = half_z + flare;
  desc.add_tapered_box(foot + QVector3D(0.0F, roll + gorge * 0.5F, 0.0F),
                       QVector3D(wide_x, gorge * 0.5F, wide_z),
                       BuildingTaper{.bottom_x = (half_x + flare * 0.05F) / wide_x,
                                     .bottom_z = (half_z + flare * 0.05F) / wide_z},
                       throat,
                       states);
  desc.add_box(foot + QVector3D(0.0F, roll + gorge + cap * 0.5F, 0.0F),
               QVector3D(wide_x + flare * 0.06F, cap * 0.5F, wide_z + flare * 0.06F),
               fillet,
               states);
}

// A wall that leans in as it rises, standing on `foot`.
inline void add_battered_block(BuildingArchetypeDesc& desc,
                               const QVector3D& foot,
                               float half_x,
                               float half_z,
                               float height,
                               float lean,
                               const QVector3D& color,
                               BuildingStateMask states = BuildingStateMask::All) {
  desc.add_tapered_box(foot + QVector3D(0.0F, height * 0.5F, 0.0F),
                       QVector3D(half_x, height * 0.5F, half_z),
                       BuildingTaper{.top_x = (half_x - lean) / half_x,
                                     .top_z = (half_z - lean) / half_z},
                       color,
                       states);
}

} // namespace Render::GL::Battlement
