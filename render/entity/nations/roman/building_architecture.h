#pragma once

#include <algorithm>
#include <cmath>

#include "render/entity/building_ornaments.h"
#include "render/entity/nations/roman/building_palette.h"

namespace Render::GL::Roman {

inline void add_tiled_roof(BuildingArchetypeDesc& desc,
                           const QVector3D& eave_center,
                           float half_length,
                           float half_depth,
                           float rise,
                           bool ridge_along_z,
                           BuildingStateMask states = k_building_state_mask_intact,
                           bool close_gables = false) {
  BuildingPartMaterial const roof_material(desc, k_building_material_ceramic);
  const float theta = std::atan2(rise, half_depth);
  const float angle = theta * 180.0F / 3.14159265F;
  const float slope = std::sqrt(half_depth * half_depth + rise * rise);
  const float thickness = std::min(0.024F, half_depth * 0.055F);
  auto point = [&](float along, float y, float across) {
    return eave_center +
           (ridge_along_z ? QVector3D(across, y, along) : QVector3D(along, y, across));
  };
  auto size = [&](float along, float y, float across) {
    return ridge_along_z ? QVector3D(across, y, along) : QVector3D(along, y, across);
  };
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_rotated_box(point(0.0F, rise * 0.5F, side * half_depth * 0.5F),
                         size(half_length, thickness, slope * 0.5F),
                         ridge_along_z ? QVector3D(0.0F, 0.0F, -side * angle)
                                       : QVector3D(side * angle, 0.0F, 0.0F),
                         BuildingPalette::k_terracotta,
                         states);
    // The shallow overlap of each row of pan tiles catches grazing light.
    // Keep the joins below the crowns of the cover tiles running downhill.
    int const rows = std::max(1, static_cast<int>(std::round(slope / .28F)));
    for (int row = 1; row < rows; ++row) {
      float const t = static_cast<float>(row) / static_cast<float>(rows);
      desc.add_rotated_box(
          point(0, rise * t + thickness / std::cos(theta), side * half_depth * (1 - t)),
          size(half_length - .012F, thickness * .22F, .009F),
          ridge_along_z ? QVector3D(0, 0, -side * angle)
                        : QVector3D(side * angle, 0, 0),
          weathered(BuildingPalette::k_terracotta, row + 7, .07F) * .81F,
          states);
    }
    const int rolls = std::max(3, static_cast<int>(half_length * 2.0F / 0.22F));
    const float lift = thickness / std::cos(theta) + 0.004F;
    for (int i = 0; i <= rolls; ++i) {
      const float along = -half_length + 0.04F +
                          (2.0F * half_length - 0.08F) * static_cast<float>(i) /
                              static_cast<float>(rolls);
      desc.add_cylinder(point(along, lift, side * half_depth),
                        point(along, rise + lift, 0.0F),
                        thickness * 0.80F,
                        weathered(BuildingPalette::k_terracotta_light,
                                  i + (side < 0.0F ? 17 : 53),
                                  0.065F),
                        states);
    }
    desc.add_box(point(0.0F, -0.01F, side * half_depth),
                 size(half_length, thickness, thickness),
                 BuildingPalette::k_terracotta_dark,
                 states);
  }
  desc.add_cylinder(point(-half_length, rise + thickness, 0.0F),
                    point(half_length, rise + thickness, 0.0F),
                    thickness * 1.35F,
                    BuildingPalette::k_terracotta_dark,
                    states);

  for (const float end : {-1.0F, 1.0F}) {
    for (const float side : {-1.0F, 1.0F}) {
      desc.add_cylinder(point(end * half_length, 0.0F, side * half_depth),
                        point(end * half_length, rise, 0.0F),
                        thickness * 0.58F,
                        BuildingPalette::k_terracotta_dark,
                        states);
    }
  }

  if (close_gables) {
    BuildingPartMaterial const gable_material(desc, k_building_material_stone);

    // A continuous pediment closes the rakes without a staircase of box ends.
    BuildingTaper taper;
    (ridge_along_z ? taper.top_x : taper.top_z) = 0;
    for (const float end : {-1.0F, 1.0F}) {
      desc.add_tapered_box(point(end * (half_length - .06F), rise * .5F, 0),
                           size(.025F, rise * .5F, half_depth),
                           taper,
                           BuildingPalette::k_plaster,
                           states);
    }
  }
}

// A hipped tile roof: four slopes of the same pitch meeting in a ridge along
// the longer side, or in a point over a square.
inline void add_tiled_hip_roof(BuildingArchetypeDesc& desc,
                               const QVector3D& eave_center,
                               float half_x,
                               float half_z,
                               float rise,
                               BuildingStateMask states = k_building_state_mask_intact,
                               float tile = 1.0F) {
  BuildingPartMaterial const roof_material(desc, k_building_material_ceramic);
  const bool ridge_along_x = half_x >= half_z;
  const float along = ridge_along_x ? half_x : half_z;
  const float across = ridge_along_x ? half_z : half_x;
  const float ridge = along - across;
  const float k_roll = 0.02F * tile;
  const float k_pitch = 0.26F * tile;
  const auto point = [&](float a, float y, float c) {
    return eave_center + (ridge_along_x ? QVector3D(a, y, c) : QVector3D(c, y, a));
  };

  BuildingTaper taper{.top_x = 0.0F, .top_z = 0.0F};
  (ridge_along_x ? taper.top_x : taper.top_z) = ridge / along;
  desc.add_tapered_box(eave_center + QVector3D(0.0F, rise * 0.5F, 0.0F),
                       QVector3D(half_x, rise * 0.5F, half_z),
                       taper,
                       BuildingPalette::k_terracotta,
                       states);
  desc.add_box(eave_center + QVector3D(0.0F, -0.012F * tile, 0.0F),
               QVector3D(half_x + 0.012F * tile, 0.014F * tile, half_z + 0.012F * tile),
               BuildingPalette::k_terracotta_dark,
               states);

  // Cover tiles run up each slope until they meet a hip or the ridge.
  const auto roll = [&](const QVector3D& from, const QVector3D& to, int tone) {
    if ((to - from).lengthSquared() < 0.0036F * tile * tile) {
      return;
    }
    desc.add_cylinder(from,
                      to,
                      k_roll,
                      weathered(BuildingPalette::k_terracotta_light, tone, 0.065F),
                      states);
  };
  const int long_rolls = std::max(2, static_cast<int>(along * 2.0F / k_pitch));
  for (int i = 1; i < long_rolls; ++i) {
    const float a =
        -along + 2.0F * along * static_cast<float>(i) / static_cast<float>(long_rolls);
    const float climb = std::min(1.0F, (along - std::abs(a)) / across);
    for (const float side : {-1.0F, 1.0F}) {
      roll(point(a, k_roll, side * across),
           point(a, rise * climb + k_roll, side * across * (1.0F - climb)),
           i + (side < 0.0F ? 17 : 53));
    }
  }
  const int short_rolls = std::max(2, static_cast<int>(across * 2.0F / k_pitch));
  for (int i = 1; i < short_rolls; ++i) {
    const float c = -across + 2.0F * across * static_cast<float>(i) /
                                  static_cast<float>(short_rolls);
    const float climb = 1.0F - std::abs(c) / across;
    for (const float end : {-1.0F, 1.0F}) {
      roll(point(end * along, k_roll, c),
           point(end * (along - across * climb), rise * climb + k_roll, c),
           i + (end < 0.0F ? 71 : 97));
    }
  }

  for (const float end : {-1.0F, 1.0F}) {
    for (const float side : {-1.0F, 1.0F}) {
      desc.add_cylinder(point(end * along, k_roll, side * across),
                        point(end * ridge, rise + k_roll, 0.0F),
                        k_roll * 1.3F,
                        BuildingPalette::k_terracotta_dark,
                        states);
    }
  }
  if (ridge > 0.02F) {
    desc.add_cylinder(point(-ridge, rise + k_roll, 0.0F),
                      point(ridge, rise + k_roll, 0.0F),
                      k_roll * 1.5F,
                      BuildingPalette::k_terracotta_dark,
                      states);
  }
}

} // namespace Render::GL::Roman
