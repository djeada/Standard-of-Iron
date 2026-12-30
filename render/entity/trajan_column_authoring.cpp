#include <QVector2D>
#include <QVector3D>

#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

#include "game/units/building_body.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/classical_column.h"
#include "render/entity/lot_parts.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {
namespace Stone = Roman::BuildingPalette;

constexpr QVector3D k_patina{0.20F, 0.32F, 0.27F};
constexpr int k_turns = 11;
constexpr float k_pitch = 0.85F;
constexpr float k_base = 3.46F;
constexpr float k_rise = k_turns * k_pitch;
constexpr float k_tau = 2.0F * std::numbers::pi_v<float>;

void pedestal(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "marble pedestal");
  for (int step = 0; step < 3; ++step) {
    float const half = 2.2F - static_cast<float>(step) * 0.20F;
    float const y = 0.18F * static_cast<float>(step);
    parts.box(-half, half, y, y + 0.18F, -half, half, Stone::k_marble_shade);
  }
  desc.add_box({0, 1.66F, 0}, {1.56F, 1.12F, 1.56F}, Stone::k_limestone);
  desc.add_tapered_box({0, 0.67F, 0},
                       {1.70F, 0.13F, 1.70F},
                       {.top_x = 0.92F, .top_z = 0.92F},
                       Stone::k_marble);
  desc.add_tapered_box({0, 2.83F, 0},
                       {1.81F, 0.15F, 1.81F},
                       {.bottom_x = 0.86F, .bottom_z = 0.86F},
                       Stone::k_marble);
  parts.post(0, 0, 2.98F, 3.19F, 1.37F, Stone::k_marble_shade);
  parts.post(0, 0, 3.19F, 3.39F, 1.18F, Stone::k_marble);

  // The door to the spiral stair, with a bronze tablet above it.
  BuildingPartMaterial const bronze(desc, k_building_material_metal);
  desc.add_box({0, 1.33F, 1.63F}, {0.41F, 0.79F, 0.08F}, k_patina);
  desc.add_box({0, 2.45F, 1.58F}, {0.94F, 0.22F, 0.04F}, Stone::k_bronze);
  for (float side : {-1.F, 1.F}) {
    desc.add_box({0.20F * side, 1.33F, 1.72F}, {0.17F, 0.71F, 0.022F}, Stone::k_bronze);
    // The captured arms wrap round the sides and back of the pedestal.
    for (float z : {-0.90F, 0.0F, 0.90F}) {
      desc.add_rotated_box({1.56F * side, 1.72F, z},
                           {0.08F, 0.70F, 0.32F},
                           {z * 16.0F, 0, 0},
                           z == 0 ? k_patina : Stone::k_bronze);
      parts.cylinder(
          {1.62F * side, 1.72F, z}, {1.72F * side, 1.72F, z}, 0.20F, Stone::k_gold);
    }
    parts.cylinder({-1.10F * side, 0.98F, -1.58F},
                   {1.10F * side, 2.46F, -1.58F},
                   0.072F,
                   k_patina);
  }
  parts.cylinder({0, 1.72F, -1.55F}, {0, 1.72F, -1.69F}, 0.70F, Stone::k_bronze);
  desc.add_cone({0, 1.72F, -1.69F}, {0, 1.72F, -1.80F}, 0.46F, Stone::k_gold);
}

// Sweep a rounded stone lip up all eleven turns in one mesh. Thin cylinders
// would leave the shaft bare when the city switches to its distant model.
auto spiral() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("trajan/spiral"), [] {
        constexpr unsigned steps = 24 * k_turns;
        constexpr std::array<ProfileRing, 4> section{
            {{-0.060F, 0.90F}, {-0.037F, 1.06F}, {0.037F, 1.06F}, {0.060F, 0.90F}}};
        constexpr unsigned stride = section.size();
        std::vector<Vertex> vertices;
        std::vector<unsigned> indices;
        vertices.reserve((steps + 1) * stride);
        indices.reserve(steps * (stride - 1) * 6);
        for (unsigned i = 0; i <= steps; ++i) {
          float const t = static_cast<float>(i) / steps;
          float const a = k_tau * k_turns * t;
          float const c = std::cos(a);
          float const s = std::sin(a);
          for (unsigned j = 0; j < stride; ++j) {
            auto const [height, radius] = section[j];
            // Sink the two ends into the drum. The axial transform swaps x
            // and z, so the first figures rise from the front towards +x.
            float const r = i == 0 || i == steps ? 0.90F : radius;
            auto const prev = section[j == 0 ? 0 : j - 1];
            auto const next = section[j + 1 == stride ? j : j + 1];
            float const dr = next.radius - prev.radius;
            float const dy = (next.height - prev.height) / k_rise;
            QVector3D const tangent{-s * r, 1.0F / (k_tau * k_turns), c * r};
            QVector3D const slope{c * dr, dy, s * dr};
            auto const n = QVector3D::crossProduct(slope, tangent).normalized();
            vertices.push_back({{r * c, t - 0.5F + height / k_rise, r * s},
                                {n.x(), n.y(), n.z()},
                                {t * k_turns, Column::k_moulding_v + t}});
            if (i > 0 && j > 0) {
              unsigned const p = (i - 1) * stride + j - 1;
              unsigned const q = p + stride;
              indices.insert(indices.end(), {p, q, p + 1, p + 1, q, q + 1});
            }
          }
        }
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
}

void relief(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "spiral frieze");
  desc.add_axial_mesh(
      spiral, {0, k_base, 0}, {0, k_base + k_rise, 0}, 1.0F, Stone::k_marble_shade);
  constexpr int files = 10;
  for (int i = 0; i < files * k_turns; ++i) {
    if (damaged && ((i + 2) % 23 < 4)) {
      continue;
    }
    float const t = static_cast<float>(i) / files;
    float const y = k_base + k_pitch * t;
    float const s = std::sin(k_tau * t);
    float const c = std::cos(k_tau * t);
    QVector3D const turn{0, 360.0F * t, 0};
    auto const at = [&](float x, float up, float r) {
      return QVector3D(r * s + x * c, y + up, r * c - x * s);
    };
    if (i % 13 == 0) {
      // Crenellated forts interrupt the march at a different azimuth each turn.
      desc.add_tapered_box(at(0, 0.34F, 0.96F),
                           {0.22F, 0.26F, 0.065F},
                           {.top_x = 0.84F},
                           Stone::k_marble,
                           BuildingStateMask::All,
                           turn);
      for (float x : {-0.15F, 0.15F}) {
        desc.add_rotated_box(
            at(x, 0.65F, 0.96F), {0.066F, 0.065F, 0.066F}, turn, Stone::k_marble);
      }
      desc.add_rotated_box(
          at(0, 0.23F, 1.03F), {0.075F, 0.14F, 0.018F}, turn, Stone::k_limestone_dark);
    } else if (i % 6 == 0) {
      parts.cylinder(
          at(0, 0.07F, 0.98F), at(0, 0.76F, 0.98F), 0.035F, Stone::k_limestone_shade);
      desc.add_rotated_box(
          at(0, 0.54F, 0.985F), {0.16F, 0.14F, 0.052F}, turn, Stone::k_marble);
      parts.cylinder(at(-0.21F, 0.69F, 1.0F),
                     at(0.21F, 0.69F, 1.0F),
                     0.035F,
                     Stone::k_limestone_shade);
    } else {
      for (float foot : {-0.13F, 0.13F}) {
        parts.cylinder(
            at(foot, 0.09F, 0.97F), at(0, 0.38F, 0.98F), 0.052F, Stone::k_marble_shade);
      }
      parts.cylinder(
          at(0.04F, 0.63F, 0.91F), at(0.04F, 0.63F, 1.04F), 0.105F, Stone::k_marble);
      if ((i / 6) % 2 == 0) {
        desc.add_rotated_box(
            at(0, 0.38F, 0.99F), {0.14F, 0.18F, 0.065F}, turn, Stone::k_marble);
      } else {
        parts.cylinder(
            at(0, 0.38F, 0.94F), at(0, 0.38F, 1.06F), 0.18F, Stone::k_marble);
      }
      parts.cylinder(at(0.15F, 0.10F, 0.99F),
                     at(0.23F, 0.76F, 0.99F),
                     0.026F,
                     Stone::k_limestone_shade);
    }
  }
}

void lookout(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "summit gallery");
  desc.add_axial_mesh(
      Column::echinus, {0, 13.58F, 0}, {0, 14.02F, 0}, 1.48F, Stone::k_marble);
  desc.add_box({0, 14.14F, 0}, {1.31F, 0.12F, 1.31F}, Stone::k_limestone);
  parts.post(0, 0, 14.26F, 14.70F, 0.72F, Stone::k_marble_shade);
  parts.post(0, 0, 14.70F, 14.84F, 0.83F, Stone::k_marble);
  for (float side : {-1.0F, 1.0F}) {
    for (float end : {-1.0F, 1.0F}) {
      if (!damaged || side < 0 || end < 0) {
        desc.add_box({side * 1.13F, 14.65F, end * 1.13F},
                     {0.17F, 0.39F, 0.17F},
                     Stone::k_marble);
      }
    }
    if (damaged && side > 0) {
      continue;
    }
    BuildingPartMaterial const bronze(desc, k_building_material_metal);
    desc.add_box({0, 14.89F, side * 1.13F}, {0.96F, 0.065F, 0.11F}, k_patina);
    desc.add_box({side * 1.13F, 14.89F, 0}, {0.11F, 0.065F, 0.96F}, k_patina);
    for (float x : {-0.48F, 0.48F}) {
      for (float end : {-1.F, 1.F}) {
        float const a = x - end * 0.48F;
        float const b = x + end * 0.48F;
        parts.cylinder({a, 14.26F, side * 1.13F},
                       {b, 14.84F, side * 1.13F},
                       0.036F,
                       Stone::k_bronze);
        parts.cylinder({side * 1.13F, 14.26F, a},
                       {side * 1.13F, 14.84F, b},
                       0.036F,
                       Stone::k_bronze);
      }
    }
  }
}

void emperor(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "bronze emperor");
  BuildingPartMaterial const bronze(desc, k_building_material_metal);
  // The mantle sweeps back from one shoulder, leaving the forward foot clear.
  desc.add_extrusion({{-0.88F, 15.06F},
                      {-0.48F, 15.72F},
                      {-0.38F, 16.56F},
                      {0.21F, 16.44F},
                      {0.14F, 15.30F},
                      {-0.39F, 14.98F}},
                     {.axis = 2, .from = -0.37F, .to = -0.14F},
                     k_patina);
  for (float side : {-1.F, 1.F}) {
    parts.cylinder({side * 0.23F, 14.84F, side * 0.19F},
                   {side * 0.16F, 15.55F, 0},
                   0.135F,
                   k_patina);
  }
  desc.add_tapered_box({0, 15.65F, 0},
                       {0.43F, 0.32F, 0.31F},
                       {.top_x = 0.64F, .top_z = 0.69F},
                       k_patina);
  desc.add_tapered_box(
      {0, 16.20F, 0}, {0.39F, 0.33F, 0.24F}, {.bottom_x = 0.69F}, Stone::k_bronze);
  parts.post(0, 0, 15.88F, 15.98F, 0.31F, Stone::k_gold);
  desc.add_extrusion({{-0.21F, 16.42F},
                      {0.18F, 16.43F},
                      {0.21F, 16.58F},
                      {0.29F, 16.64F},
                      {0.22F, 16.70F},
                      {0.17F, 16.93F},
                      {-0.03F, 17.01F},
                      {-0.22F, 16.91F}},
                     {.axis = 0, .from = -0.17F, .to = 0.17F},
                     k_patina);
  parts.post(0, 0, 16.84F, 16.93F, 0.22F, Stone::k_gold);
  parts.cylinder({-0.32F, 16.39F, 0.06F}, {-0.76F, 16.65F, 0.62F}, 0.13F, k_patina);
  parts.cylinder({-0.33F, 16.45F, 0.18F}, {0.24F, 15.92F, 0.19F}, 0.089F, k_patina);
  if (!damaged) {
    parts.cylinder({0.33F, 16.40F, 0}, {0.80F, 16.24F, 0.48F}, 0.14F, k_patina);
    desc.add_extrusion({{0.75F, 14.26F},
                        {0.85F, 14.26F},
                        {0.85F, 17.03F},
                        {0.94F, 17.12F},
                        {0.80F, 17.44F},
                        {0.66F, 17.12F},
                        {0.75F, 17.03F}},
                       {.axis = 2, .from = 0.43F, .to = 0.53F},
                       Stone::k_gold);
  }
}
} // namespace

auto build_trajan_column_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_trajan_column_0");
  desc.set_material(k_building_material_stone);
  LotParts parts(desc);
  pedestal(parts);
  if (state == BuildingState::Destroyed) {
    parts.post(0, 0, 3.39F, 4.12F, 0.97F, Stone::k_marble_shade);
    parts.cylinder({-0.57F, 4.27F, 0}, {0.54F, 4.62F, 0}, 0.63F, Stone::k_limestone);
  } else {
    bool const damaged = state == BuildingState::Damaged;
    parts.post(0, 0, 3.39F, 13.58F, 0.97F, Stone::k_limestone);
    relief(parts, damaged);
    lookout(parts, damaged);
    emperor(parts, damaged);
  }
  constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
  desc.scale_uniformly(1.0F / scale.horizontal);
  return desc;
}
} // namespace Render::GL
