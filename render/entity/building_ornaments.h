#pragma once

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_outlines.h"

namespace Render::GL {

enum class BuildingFacadePlane {
  XY,
  ZY,
};

inline auto
weathered(const QVector3D& color, int seed, float amount = 0.06F) -> QVector3D {
  const float n = std::sin(static_cast<float>(seed) * 12.9898F) * 43758.5453F;
  const float frac = n - std::floor(n);
  const float delta = (frac - 0.5F) * 2.0F * amount;
  const float scale = 1.0F + delta;
  return QVector3D(std::clamp(color.x() * scale, 0.0F, 1.0F),
                   std::clamp(color.y() * scale, 0.0F, 1.0F),
                   std::clamp(color.z() * scale, 0.0F, 1.0F));
}

template <typename AddBox>
void add_embrasures(AddBox&& add_box,
                    float y,
                    float face_offset,
                    const QVector3D& slit_half,
                    const QVector3D& color) {

  add_box(QVector3D(0.0F, y, face_offset),
          QVector3D(slit_half.x(), slit_half.y(), slit_half.z()),
          color);
  add_box(QVector3D(0.0F, y, -face_offset),
          QVector3D(slit_half.x(), slit_half.y(), slit_half.z()),
          color);
  add_box(QVector3D(face_offset, y, 0.0F),
          QVector3D(slit_half.z(), slit_half.y(), slit_half.x()),
          color);
  add_box(QVector3D(-face_offset, y, 0.0F),
          QVector3D(slit_half.z(), slit_half.y(), slit_half.x()),
          color);
}

template <typename AddRotatedBox>
void add_gable_roof_x(AddRotatedBox&& add_rot,
                      float center_x,
                      float center_z,
                      float eave_y,
                      float half_span_x,
                      float half_depth_z,
                      float rise,
                      float half_thick,
                      const QVector3D& color,
                      float overhang = 0.0F) {
  const float theta = std::atan2(rise, half_depth_z);
  const float theta_deg = theta * 180.0F / 3.14159265F;
  const float slope = std::sqrt(half_depth_z * half_depth_z + rise * rise);
  const float half_len = slope * 0.5F + overhang;
  const QVector3D scale(half_span_x + overhang, half_thick, half_len);
  const float cy = eave_y + rise * 0.5F;
  add_rot(QVector3D(center_x, cy, center_z + half_depth_z * 0.5F),
          scale,
          QVector3D(theta_deg, 0.0F, 0.0F),
          color);
  add_rot(QVector3D(center_x, cy, center_z - half_depth_z * 0.5F),
          scale,
          QVector3D(-theta_deg, 0.0F, 0.0F),
          color);
}

namespace Detail {

inline auto facade_point(const QVector3D& center,
                         BuildingFacadePlane plane,
                         float horizontal,
                         float vertical,
                         float normal_offset = 0.0F,
                         float outward = 1.0F) -> QVector3D {
  if (plane == BuildingFacadePlane::XY) {
    return center + QVector3D(horizontal, vertical, normal_offset * outward);
  }
  return center + QVector3D(normal_offset * outward, vertical, horizontal);
}

inline auto facade_scale(BuildingFacadePlane plane,
                         float horizontal,
                         float vertical,
                         float depth) -> QVector3D {
  if (plane == BuildingFacadePlane::XY) {
    return {horizontal, vertical, depth};
  }
  return {depth, vertical, horizontal};
}

inline auto facade_rotation(BuildingFacadePlane plane, float degrees) -> QVector3D {
  if (plane == BuildingFacadePlane::XY) {
    return {0.0F, 0.0F, degrees};
  }
  return {degrees, 0.0F, 0.0F};
}

inline constexpr float k_relief_layer_step = 0.013F;

inline constexpr float k_relief_embed = 0.022F;

inline auto relief_layer_depth(int step) -> std::pair<float, float> {
  const float front = k_relief_layer_step * static_cast<float>(step);
  const float back =
      -k_relief_embed + (k_relief_layer_step * 0.5F * static_cast<float>(step - 1));
  return {(front + back) * 0.5F, (front - back) * 0.5F};
}

// Draws a figure on a facade out from `back` to `front`. Its points are measured from
// `center`, in units of `scale`.
inline void add_figure(BuildingArchetypeDesc& desc,
                       const BuildingOutline& figure,
                       const QVector3D& center,
                       BuildingFacadePlane plane,
                       float scale,
                       float back,
                       float front,
                       const QVector3D& color,
                       BuildingStateMask states,
                       float outward) {
  const bool along_x = plane == BuildingFacadePlane::XY;
  BuildingOutline placed;
  placed.reserve(figure.size());
  for (const QVector2D& point : figure) {
    placed.emplace_back((along_x ? center.x() : center.z()) + (point.x() * scale),
                        center.y() + (point.y() * scale));
  }
  const float wall = along_x ? center.z() : center.x();
  desc.add_extrusion(
      placed,
      {along_x ? 2 : 0, wall + (back * outward), wall + (front * outward)},
      color,
      states);
}

// A figure from its right half, which goes from its foot to its head.
inline auto mirrored(BuildingOutline half) -> BuildingOutline {
  for (std::size_t i = half.size(); i-- > 0;) {
    if (std::abs(half[i].x()) > 1.0e-4F) {
      half.emplace_back(-half[i].x(), half[i].y());
    }
  }
  return half;
}

// A legion's eagle with raised wings, its feathers cut into the lower edge.
inline auto eagle_figure() -> const BuildingOutline& {
  static const BuildingOutline k_figure = [] {
    BuildingOutline eagle = mirrored({
        {0.000F, -0.325F}, {0.055F, -0.315F}, {0.105F, -0.280F}, {0.060F, -0.170F},
        {0.092F, -0.090F}, {0.150F, -0.150F}, {0.185F, -0.135F}, {0.200F, -0.050F},
        {0.262F, -0.095F}, {0.298F, -0.070F}, {0.305F, 0.015F},  {0.365F, -0.015F},
        {0.398F, 0.015F},  {0.398F, 0.095F},  {0.450F, 0.085F},  {0.476F, 0.120F},
        {0.480F, 0.215F},  {0.450F, 0.290F},  {0.398F, 0.305F},  {0.330F, 0.268F},
        {0.250F, 0.205F},  {0.160F, 0.150F},  {0.090F, 0.140F},  {0.052F, 0.170F},
        {0.046F, 0.225F},
    });
    // The head looks to the eagle's own right.
    const std::array<QVector2D, 5> head{QVector2D(0.060F, 0.262F),
                                        {0.112F, 0.248F},
                                        {0.088F, 0.292F},
                                        {0.040F, 0.322F},
                                        {-0.012F, 0.318F}};
    const auto neck = std::find_if(
        eagle.begin(), eagle.end(), [](const QVector2D& at) { return at.x() < 0.0F; });
    eagle.insert(neck, head.begin(), head.end());
    return eagle;
  }();
  return k_figure;
}

inline void add_eagle_silhouette(BuildingArchetypeDesc& desc,
                                 const QVector3D& center,
                                 BuildingFacadePlane plane,
                                 float scale,
                                 float depth,
                                 const QVector3D& bronze,
                                 BuildingStateMask states,
                                 float outward = 1.0F) {
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  add_figure(desc,
             eagle_figure(),
             center,
             plane,
             scale,
             -depth * 0.5F,
             depth * 1.1F,
             bronze,
             states,
             outward);
  // The breast stands out before the wings.
  add_figure(desc,
             Outline::arc({0.0F, 0.0F}, {0.070F, 0.150F}, 0.0F, 340.0F, 17),
             center,
             plane,
             scale,
             depth * 0.5F,
             depth * 1.9F,
             bronze,
             states,
             outward);
}

// A wreath tied below and open above.
inline void add_laurel_wreath(BuildingArchetypeDesc& desc,
                              const QVector3D& center,
                              BuildingFacadePlane plane,
                              float scale,
                              float depth,
                              float radius,
                              const QVector3D& color,
                              BuildingStateMask states,
                              float outward = 1.0F) {
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  constexpr int k_leaves = 26;
  BuildingOutline wreath;
  // Leaf points alternate with the stem on the outside; the inside runs smooth.
  for (int i = 0; i <= k_leaves; ++i) {
    const float angle = (-236.0F + (292.0F * static_cast<float>(i) / k_leaves)) *
                        std::numbers::pi_v<float> / 180.0F;
    const float reach = radius + (i % 2 == 0 ? 0.012F : 0.058F);
    wreath.emplace_back(std::cos(angle) * reach, std::sin(angle) * reach);
  }
  const BuildingOutline inside =
      Outline::arc({}, {radius - 0.022F, radius - 0.022F}, 56.0F, -236.0F, k_leaves);
  wreath.insert(wreath.end(), inside.begin(), inside.end());
  add_figure(
      desc, wreath, center, plane, scale, 0.0F, depth * 0.8F, color, states, outward);
}

// The sign of Tanit in one piece: a robe, two raised arms and the sun for a head.
inline auto tanit_figure() -> const BuildingOutline& {
  static const BuildingOutline k_figure = [] {
    BuildingOutline half{{0.0F, -0.290F},
                         {0.215F, -0.290F},
                         {0.052F, 0.062F},
                         {0.262F, 0.062F},
                         {0.322F, 0.168F},
                         {0.272F, 0.190F},
                         {0.234F, 0.122F},
                         {0.046F, 0.122F}};
    const BuildingOutline sun =
        Outline::arc({0.0F, 0.236F}, {0.112F, 0.112F}, -64.0F, 90.0F, 10);
    half.insert(half.end(), sun.begin(), sun.end());
    return mirrored(half);
  }();
  return k_figure;
}

// A standing stone: straight sides under a round head.
inline auto stele_figure(float half_width, float half_height) -> BuildingOutline {
  const float rise = std::min(half_width * 0.62F, half_height);
  BuildingOutline stele{{-half_width, -half_height}, {half_width, -half_height}};
  const BuildingOutline head =
      Outline::arc({0.0F, half_height - rise}, {half_width, rise}, 0.0F, 180.0F, 14);
  stele.insert(stele.end(), head.begin(), head.end());
  return stele;
}

} // namespace Detail

inline void
add_roman_aquila_relief(BuildingArchetypeDesc& desc,
                        const QVector3D& center,
                        BuildingFacadePlane plane,
                        float scale,
                        const QVector3D& bronze,
                        const QVector3D& field,
                        BuildingStateMask states = k_building_state_mask_intact,
                        float outward = 1.0F) {
  BuildingPartLabel const label(desc, "roman_aquila_relief");
  const float depth = 0.028F * scale;
  const auto panel = [&](float half_x, float half_y, int step, const QVector3D& color) {
    const auto [offset, half] = Detail::relief_layer_depth(step);
    desc.add_box(Detail::facade_point(center, plane, 0.0F, 0.0F, offset, outward),
                 Detail::facade_scale(plane, half_x * scale, half_y * scale, half),
                 color,
                 states);
  };
  // A painted panel in a bronze rim.
  panel(0.58F, 0.54F, 1, bronze);
  panel(0.545F, 0.505F, 2, field);
  auto const face = Detail::facade_point(
      center, plane, 0, 0, (2.0F * Detail::k_relief_layer_step) - .001F, outward);
  Detail::add_laurel_wreath(
      desc, face, plane, scale, depth, .40F, bronze, states, outward);
  Detail::add_eagle_silhouette(
      desc, face, plane, scale * 0.80F, depth, bronze, states, outward);
}

inline void
add_punic_tanit_relief(BuildingArchetypeDesc& desc,
                       const QVector3D& center,
                       BuildingFacadePlane plane,
                       float scale,
                       const QVector3D& symbol,
                       const QVector3D& backing,
                       BuildingStateMask states = k_building_state_mask_intact,
                       float outward = 1.0F) {
  BuildingPartLabel const label(desc, "punic_tanit_relief");
  constexpr float k_layer = Detail::k_relief_layer_step;
  const auto stele = [&](float rim, float front, const QVector3D& color) {
    Detail::add_figure(desc,
                       Detail::stele_figure(0.58F - rim, 0.74F - rim),
                       center,
                       plane,
                       scale,
                       -Detail::k_relief_embed,
                       front,
                       color,
                       states,
                       outward);
  };
  // A painted stele in a gilded rim, and the sign raised on it.
  stele(0.0F, k_layer, symbol);
  stele(0.045F, k_layer * 2.0F, backing);
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  Detail::add_figure(desc,
                     Detail::tanit_figure(),
                     center,
                     plane,
                     scale * 1.35F,
                     0.0F,
                     (k_layer * 2.0F) + (0.05F * scale),
                     symbol,
                     states,
                     outward);
}

inline void
add_punic_horned_crown(BuildingArchetypeDesc& desc,
                       const QVector3D& base,
                       float scale,
                       const QVector3D& obsidian,
                       const QVector3D& bronze,
                       BuildingStateMask states = k_building_state_mask_intact) {
  // The sign of Tanit's sky: a disc in a crescent, raised on a plain staff.
  desc.add_box(base + QVector3D(0.0F, 0.030F * scale, 0.0F),
               QVector3D(0.130F, 0.030F, 0.110F) * scale,
               obsidian,
               states);
  BuildingPartMaterial const metal(desc, k_building_material_metal);
  desc.add_cylinder(base + QVector3D(0.0F, 0.060F * scale, 0.0F),
                    base + QVector3D(0.0F, 0.600F * scale, 0.0F),
                    0.034F * scale,
                    bronze,
                    states);
  desc.add_cylinder(base + QVector3D(0.0F, 0.720F * scale, -0.030F * scale),
                    base + QVector3D(0.0F, 0.720F * scale, 0.030F * scale),
                    0.135F * scale,
                    bronze,
                    states);

  // The moon lies on its back round the sun.
  BuildingOutline moon = Outline::arc({}, {0.285F, 0.285F}, 172.0F, 368.0F, 18);
  const BuildingOutline hollow =
      Outline::arc({0.0F, 0.075F}, {0.225F, 0.235F}, 352.0F, 188.0F, 16);
  moon.insert(moon.end(), hollow.begin(), hollow.end());
  Detail::add_figure(desc,
                     moon,
                     base + QVector3D(0.0F, 0.740F * scale, 0.0F),
                     BuildingFacadePlane::XY,
                     scale,
                     -0.030F * scale,
                     0.030F * scale,
                     bronze,
                     states,
                     1.0F);
}

} // namespace Render::GL
