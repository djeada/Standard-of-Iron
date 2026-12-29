#include <QVector2D>
#include <QVector3D>

#include <cmath>
#include <numbers>

#include "game/units/building_body.h"
#include "game/units/landmark_walk.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/classical_column.h"
#include "render/entity/lot_parts.h"
#include "render/entity/nations/roman/building_palette.h"

namespace Render::GL {
namespace {

namespace Stone = Roman::BuildingPalette;
namespace Plan = Game::Units::LandmarkWalk::Arch;
using Plan::k_half_opening;
using Plan::k_spring;

constexpr float k_pi = std::numbers::pi_v<float>;
constexpr QVector3D k_patina{0.20F, 0.30F, 0.24F};

// Each side of the passage carries a procession in low relief. The shields,
// spears and shallow folds all stand clear of the line of the plinth.
void add_procession(BuildingArchetypeDesc& desc, float side) {
  BuildingPartLabel const label(desc, "triumphal procession");
  desc.add_box({side * 2.61F, 2.71F, 0}, {0.05F, 1.14F, 1.39F}, Stone::k_marble_shade);
  for (int i = -1; i <= 1; ++i) {
    float const z = 0.84F * static_cast<float>(i);
    auto const at = [&](float x, float y, float along) {
      return QVector3D(side * x, y, z + side * along);
    };
    for (float const foot : {-0.21F, 0.21F}) {
      desc.add_cylinder(
          at(2.56F, 1.68F, foot), at(2.56F, 2.30F, 0), 0.078F, Stone::k_marble);
    }
    desc.add_tapered_box(
        at(2.55F, 2.58F, 0), {0.05F, 0.46F, 0.26F}, {.top_z = 0.65F}, Stone::k_marble);
    desc.add_cylinder(at(2.56F, 3.18F, 0), at(2.50F, 3.18F, 0), 0.17F, Stone::k_marble);
    desc.add_cylinder(
        at(2.55F, 1.66F, 0.34F), at(2.55F, 3.72F, 0.34F), 0.032F, Stone::k_marble);
    desc.add_cylinder(
        at(2.54F, 2.62F, -0.07F), at(2.49F, 2.62F, -0.07F), 0.31F, Stone::k_limestone);
    desc.add_cone(at(2.49F, 2.62F, -0.07F),
                  at(k_half_opening, 2.62F, -0.07F),
                  0.14F,
                  Stone::k_marble);
  }
}

void add_pier(LotParts& parts, float side, BuildingState state) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "triumphal arch pier");
  auto const course = [&](float inner,
                          float outer,
                          float low,
                          float high,
                          float depth,
                          const QVector3D& color) {
    desc.add_box({side * (outer + inner) * 0.5F, (high + low) * 0.5F, 0},
                 {(outer - inner) * 0.5F, (high - low) * 0.5F, depth},
                 color);
  };
  course(k_half_opening, 5.0F, -0.28F, 0.29F, 2.0F, Stone::k_limestone_shade);
  course(2.55F, 4.92F, 0.29F, 1.04F, 1.88F, Stone::k_limestone);
  course(k_half_opening, 5.0F, 1.04F, 1.24F, 2.0F, Stone::k_marble);
  if (state == BuildingState::Destroyed) {
    course(2.65F, 4.84F, 1.24F, side > 0 ? 1.72F : 2.34F, 1.09F, Stone::k_limestone);
    parts.post(side * 3.12F, 1.60F, 1.24F, 2.20F, 0.25F, Stone::k_marble);
    parts.cylinder({side * 2.71F, 1.51F, -1.68F},
                   {side * 4.78F, 1.51F, -1.39F},
                   0.27F,
                   Stone::k_marble_shade);
    return;
  }
  course(2.65F, 4.84F, 1.24F, 4.02F, 1.53F, Stone::k_limestone);
  course(2.53F, 4.87F, 4.02F, 4.19F, 1.58F, Stone::k_marble_shade);
  course(k_half_opening, 4.92F, 4.19F, k_spring, 1.70F, Stone::k_marble);
  add_procession(desc, side);
}

// On each narrow return a captured cuirass hangs from a pair of crossed
// lances. Keep the carving inside the projection of the cornice.
void add_trophy(BuildingArchetypeDesc& desc, float side) {
  BuildingPartLabel const label(desc, "trophy of arms");
  auto const at = [side](float y, float z) {
    return QVector3D(side * 4.91F, y, z);
  };
  desc.add_box({side * 4.85F, 5.86F, 0}, {0.034F, 1.28F, 1.09F}, Stone::k_marble_shade);
  for (float end : {-1.0F, 1.0F}) {
    desc.add_cylinder(
        at(4.76F, -end * 0.77F), at(6.75F, end * 0.64F), 0.058F, Stone::k_limestone);
    desc.add_cone(
        at(6.66F, end * 0.58F), at(7.04F, end * 0.85F), 0.10F, Stone::k_marble);
  }
  desc.add_extrusion(
      {{-0.57F, 6.35F},
       {-0.20F, 6.45F},
       {0.0F, 6.27F},
       {0.20F, 6.45F},
       {0.57F, 6.35F},
       {0.39F, 6.10F},
       {0.29F, 5.69F},
       {0.46F, 5.27F},
       {0.00F, 5.14F},
       {-0.46F, 5.27F},
       {-0.29F, 5.69F},
       {-0.39F, 6.10F}},
      {.axis = 0, .from = side * 4.92F - 0.06F, .to = side * 4.92F + 0.06F},
      Stone::k_marble);
  desc.add_box({side * 4.96F, 5.68F, 0}, {0.04F, 0.064F, 0.36F}, Stone::k_limestone);
}

void add_order(LotParts& parts, float side, float face, bool damaged) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "engaged order");
  float const z = face * 1.60F;
  for (float const offset : {3.12F, 4.52F}) {
    float const x = side * offset;
    desc.add_box({x, 1.34F, z}, {0.37F, 0.10F, 0.37F}, Stone::k_marble_shade);
    parts.post(x, z, 1.44F, 1.62F, 0.31F, Stone::k_marble);
    if (damaged && side == face && offset > 4.F) {
      parts.post(x, z, 1.62F, 3.37F, 0.25F, Stone::k_marble_shade);
      continue;
    }
    desc.add_axial_mesh(
        Column::shaft, {x, 1.44F, z}, {x, 7.21F, z}, 0.25F, Stone::k_marble);
    desc.add_axial_mesh(
        Column::echinus, {x, 6.78F, z}, {x, 7.21F, z}, 0.36F, Stone::k_marble_shade);
    for (float const scroll : {-0.23F, 0.23F}) {
      parts.cylinder({x + scroll, 7.10F, z},
                     {x + scroll, 7.10F, face * 1.98F},
                     0.105F,
                     Stone::k_marble);
    }
    desc.add_box({x, 7.31F, z}, {0.38F, 0.10F, 0.38F}, Stone::k_marble);
  }
  float const x = side * 3.82F;
  parts.cylinder(
      {x, 3.0F, face * 1.52F}, {x, 3.0F, face * 1.69F}, 0.43F, Stone::k_marble_shade);
  desc.add_cone(
      {x, 3.0F, face * 1.69F}, {x, 3.0F, face * 1.85F}, 0.34F, Stone::k_marble);
}

// The intrados of every wedge clears the same circle used by the commander.
// The arcade runs the full depth, with three rows of coffers in its soffit.
void add_vault(BuildingArchetypeDesc& desc) {
  BuildingPartLabel const label(desc, "coffered barrel vault");
  constexpr int stones = 15;
  constexpr float step = k_pi / static_cast<float>(stones);
  float const inner = (k_half_opening + 0.075F) / std::cos(step * 0.5F);
  auto const arc = [](float angle, float radius) {
    return QVector2D(radius * std::sin(angle), k_spring + radius * std::cos(angle));
  };
  BuildingOutline wall{{-4.84F, 7.41F}, {-4.84F, k_spring}};
  for (int i = 0; i < stones; ++i) {
    float const from = step * static_cast<float>(i) - k_pi * 0.5F;
    float const to = from + step;
    wall.push_back(arc(from, 2.65F));
    bool const key = i == stones / 2;
    float const reach = key ? 1.92F : 1.74F;
    float const outer = key ? 3.05F : 2.93F;
    desc.add_extrusion(
        {arc(from, inner), arc(from, outer), arc(to, outer), arc(to, inner)},
        {.axis = 2, .from = -reach, .to = reach},
        i % 2 == 0 ? Stone::k_marble : Stone::k_limestone);
    float const middle = (from + to) * 0.5F;
    for (float const z : {-1.0F, 0.0F, 1.0F}) {
      desc.add_rotated_box(
          {2.51F * std::sin(middle), k_spring + 2.51F * std::cos(middle), z},
          {0.19F, 0.025F, 0.37F},
          {0, 0, -middle * 180.F / k_pi},
          Stone::k_marble_shade);
    }
  }
  wall.emplace_back(2.65F, k_spring);
  wall.emplace_back(4.84F, k_spring);
  wall.emplace_back(4.84F, 7.41F);
  desc.add_extrusion(
      wall, {.axis = 2, .from = -1.53F, .to = 1.53F}, Stone::k_limestone);
}

// Cast the four capitals in relief. Turn the whole inscription on the
// return face so both approaches read SPQR from left to right.
void add_inscription(BuildingArchetypeDesc& desc, float face) {
  BuildingPartLabel const label(desc, "bronze dedication");
  BuildingPartMaterial const bronze(desc, k_building_material_metal);
  ExtrusionRun const run{
      .axis = 2, .from = face * 1.675F - 0.035F, .to = face * 1.675F + 0.035F};
  auto const point = [face](float x, float y) {
    return QVector2D(face * x, 9.18F + y);
  };
  auto const arc = [&](float x, float y, float rx, float ry, float start, float sweep) {
    BuildingOutline band;
    for (float const edge : {0.05F, -0.05F}) {
      for (int i = 0; i <= 12; ++i) {
        float const t = static_cast<float>(edge > 0 ? i : 12 - i) / 12.0F;
        float const angle = (start + t * sweep) * k_pi / 180.0F;
        band.push_back(point(x + (rx + edge) * std::cos(angle),
                             y + (ry + edge) * std::sin(angle)));
      }
    }
    desc.add_extrusion(band, run, Stone::k_bronze);
  };
  arc(-1.5F, 0.21F, 0.30F, 0.21F, 10, 260);
  arc(-1.5F, -0.21F, 0.30F, 0.21F, 190, 260);
  for (float const x : {-0.50F, 1.50F}) {
    arc(x - 0.24F, 0.21F, 0.50F, 0.21F, -90, 180);
    desc.add_box({face * (x - 0.25F), 9.18F, face * 1.675F},
                 {0.05F, 0.47F, 0.035F},
                 Stone::k_bronze);
  }
  arc(0.50F, 0, 0.33F, 0.42F, 0, 180);
  arc(0.50F, 0, 0.33F, 0.42F, 180, 180);
  for (float const x : {0.59F, 1.42F}) {
    float const y = x < 1 ? -0.22F : 0.0F;
    desc.add_extrusion({point(x - 0.07F, y),
                        point(x + 0.06F, y),
                        point(x + 0.40F, -0.47F),
                        point(x + 0.27F, -0.47F)},
                       run,
                       Stone::k_bronze);
  }
}

void add_attic(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "attic and frieze");
  parts.box(-4.95F, 4.95F, 7.41F, 7.61F, -1.93F, 1.93F, Stone::k_marble);
  parts.box(-4.84F, 4.84F, 7.61F, 8.00F, -1.75F, 1.75F, Stone::k_blue_accent);
  parts.box(-5.F, 5.F, 8.F, 8.26F, -2.F, 2.F, Stone::k_marble);
  parts.box(-4.78F, 4.78F, 8.26F, 10.F, -1.55F, 1.55F, Stone::k_limestone);
  float const end = damaged ? 2.88F : 5.0F;
  parts.box(-4.92F, end - 0.08F, 10.F, 10.15F, -1.78F, 1.78F, Stone::k_marble_shade);
  parts.box(-5.F, end, 10.15F, 10.40F, -1.95F, 1.95F, Stone::k_marble);
  for (float const face : {-1.0F, 1.0F}) {
    desc.add_box(
        {0, 9.18F, face * 1.56F}, {2.90F, 0.75F, 0.05F}, Stone::k_marble_shade);
    desc.add_box({0, 9.18F, face * 1.62F}, {2.79F, 0.64F, 0.04F}, Stone::k_marble);
    add_inscription(desc, face);
    for (float const side : {-1.0F, 1.0F}) {
      float const x = side * 3.82F;
      desc.add_box({x, 9.13F, face * 1.63F}, {0.80F, 0.87F, 0.10F}, Stone::k_marble);
      BuildingPartMaterial const metal(desc, k_building_material_metal);
      parts.cylinder(
          {x, 9.14F, face * 1.71F}, {x, 9.14F, face * 1.80F}, 0.53F, k_patina);
      desc.add_cone(
          {x, 9.14F, face * 1.80F}, {x, 9.14F, face * 1.99F}, 0.34F, Stone::k_gold);
    }
    BuildingPartMaterial const metal(desc, k_building_material_metal);
    for (int i = -6; i <= 6; ++i) {
      float const x = static_cast<float>(i) * 0.76F;
      parts.cylinder(
          {x, 7.80F, face * 1.74F}, {x, 7.80F, face * 1.82F}, 0.085F, Stone::k_gold);
    }
  }
}

// The eagles look inwards. Cut the flight feathers into the silhouette so
// the fan of each wing is legible even when the gold edges fall out of view.
void add_eagle(BuildingArchetypeDesc& desc, float side) {
  BuildingPartLabel const label(desc, "eagle on the attic");
  float const x = side * 3.56F;
  desc.add_tapered_box({x, 10.51F, 0},
                       {0.72F, 0.11F, 0.64F},
                       {.top_x = 0.74F, .top_z = 0.74F},
                       Stone::k_marble_shade);
  BuildingPartMaterial const bronze(desc, k_building_material_metal);
  desc.add_cylinder({x, 10.62F, 0}, {x, 10.87F, 0}, 0.38F, Stone::k_bronze);
  for (float sign : {-1.0F, 1.0F}) {
    auto const wing = [x, sign](float span, float y) {
      return QVector2D(x + sign * span, y);
    };
    desc.add_extrusion({wing(0.10F, 11.52F),
                        wing(0.45F, 11.95F),
                        wing(1.18F, 12.36F),
                        wing(1.00F, 11.95F),
                        wing(1.24F, 12.02F),
                        wing(1.01F, 11.70F),
                        wing(1.19F, 11.71F),
                        wing(0.89F, 11.42F),
                        wing(0.98F, 11.39F),
                        wing(0.60F, 11.15F),
                        wing(0.10F, 11.05F)},
                       {.axis = 2, .from = -0.15F, .to = 0.095F},
                       k_patina);
    for (float face : {-1.0F, 1.0F}) {
      float const z = face > 0 ? 0.10F : -0.16F;
      desc.add_extrusion({wing(0.13F, 11.48F),
                          wing(0.49F, 11.93F),
                          wing(1.09F, 12.26F),
                          wing(0.64F, 11.78F),
                          wing(0.31F, 11.30F)},
                         {.axis = 2, .from = z - 0.026F, .to = z + 0.026F},
                         Stone::k_gold);
    }
  }
  desc.add_tapered_box({x, 11.22F, 0},
                       {0.26F, 0.37F, 0.27F},
                       {.bottom_x = 0.51F, .bottom_z = 0.48F},
                       Stone::k_bronze);
  desc.add_extrusion({{x + side * 0.18F, 11.49F},
                      {x + side * 0.13F, 11.79F},
                      {x - side * 0.02F, 11.91F},
                      {x - side * 0.22F, 11.85F},
                      {x - side * 0.44F, 11.71F},
                      {x - side * 0.39F, 11.58F},
                      {x - side * 0.35F, 11.66F},
                      {x - side * 0.15F, 11.61F},
                      {x - side * 0.12F, 11.49F}},
                     {.axis = 2, .from = -0.07F, .to = 0.23F},
                     Stone::k_gold);
}

// Four bronze horses draw the victor's car. Separate the forelegs and
// alternate their stride so the team also reads in silhouette from the side.
void add_horse(BuildingArchetypeDesc& desc, float x, float stride) {
  BuildingPartLabel const label(desc, "quadriga horse");
  desc.add_extrusion({{-0.57F, 11.59F},
                      {-0.39F, 11.85F},
                      {0.39F, 11.77F},
                      {0.83F, 12.36F},
                      {1.12F, 12.45F},
                      {1.55F, 12.06F},
                      {1.47F, 11.88F},
                      {1.05F, 12.01F},
                      {0.88F, 11.42F},
                      {0.58F, 11.26F},
                      {-0.31F, 11.27F}},
                     {.axis = 0, .from = x - 0.22F, .to = x + 0.22F},
                     Stone::k_bronze);
  desc.add_extrusion({{-0.35F, 11.77F},
                      {-0.63F, 11.73F},
                      {-0.91F, 11.33F},
                      {-0.88F, 10.98F},
                      {-0.70F, 11.30F},
                      {-0.36F, 11.49F}},
                     {.axis = 0, .from = x - 0.085F, .to = x + 0.085F},
                     k_patina);
  desc.add_extrusion({{0.20F, 11.79F},
                      {0.66F, 12.36F},
                      {0.94F, 12.49F},
                      {0.85F, 12.30F},
                      {0.51F, 11.76F}},
                     {.axis = 0, .from = x - 0.11F, .to = x + 0.11F},
                     k_patina);
  for (float const sign : {-1.0F, 1.0F}) {
    float const line = x + sign * 0.13F;
    float const step = sign * stride;
    ExtrusionRun const run{.axis = 0, .from = line - 0.074F, .to = line + 0.074F};
    float const heel = -0.39F - 0.21F * step;
    float const hock = heel - 0.11F;
    desc.add_extrusion({{-0.42F, 11.46F},
                        {hock - 0.07F, 11.03F},
                        {heel - 0.08F, 10.54F},
                        {heel + 0.12F, 10.54F},
                        {hock + 0.10F, 11.01F},
                        {-0.04F, 11.33F}},
                       run,
                       Stone::k_bronze);
    float const knee = 0.94F + 0.22F * step;
    float const hoof = 10.70F + 0.16F * step;
    desc.add_extrusion({{0.49F, 11.37F},
                        {knee - 0.08F, 10.99F},
                        {0.57F, hoof},
                        {0.78F, hoof},
                        {knee + 0.10F, 11.02F},
                        {0.79F, 11.46F}},
                       run,
                       Stone::k_bronze);
    desc.add_cylinder({line, 12.02F, 1.41F},
                      {x + sign * 0.225F, 11.57F, 0.20F},
                      0.027F,
                      Stone::k_gold);
    desc.add_cone({line, 12.37F, 1.0F}, {line, 12.63F, 0.93F}, 0.07F, Stone::k_bronze);
  }
  desc.add_cylinder(
      {x - 0.24F, 12.22F, 1.12F}, {x + 0.24F, 12.22F, 1.12F}, 0.045F, k_patina);
  desc.add_cylinder(
      {x - 0.25F, 12.02F, 1.41F}, {x + 0.25F, 12.02F, 1.41F}, 0.057F, Stone::k_gold);
  desc.add_cylinder({x, 11.41F, 0.84F}, {x, 11.73F, 0.97F}, 0.07F, Stone::k_gold);
}

void add_wheel(LotParts& parts, float side) {
  auto& desc = parts.desc();
  float const x = side * 0.79F;
  for (float end : {-1.0F, 1.0F}) {
    BuildingOutline rim;
    for (float radius : {0.46F, 0.38F}) {
      for (int i = 0; i <= 10; ++i) {
        float const a = k_pi * static_cast<float>(radius > 0.4F ? i : 10 - i) / 10.F;
        rim.emplace_back(-1.32F + radius * std::cos(a),
                         11.0F + end * radius * std::sin(a));
      }
    }
    desc.add_extrusion(
        rim, {.axis = 0, .from = x - 0.065F, .to = x + 0.065F}, k_patina);
  }
  for (int i = 0; i < 4; ++i) {
    float const a = k_pi * static_cast<float>(i) * 0.25F;
    float const z = 0.42F * std::cos(a);
    float const y = 0.42F * std::sin(a);
    parts.cylinder(
        {x, 11.0F + y, -1.32F + z}, {x, 11.0F - y, -1.32F - z}, 0.041F, Stone::k_gold);
  }
  parts.cylinder({side * 0.61F, 11.0F, -1.32F},
                 {side * 0.94F, 11.0F, -1.32F},
                 0.15F,
                 Stone::k_gold);
}

void add_quadriga(LotParts& parts) {
  auto& desc = parts.desc();
  BuildingPartLabel const label(desc, "triumphal chariot");
  parts.box(-2.01F, 2.01F, 10.40F, 10.54F, -1.91F, 1.60F, Stone::k_marble_shade);
  BuildingPartMaterial const bronze(desc, k_building_material_metal);
  for (float const side : {-1.0F, 1.0F}) {
    add_horse(desc, side * 0.42F, side);
    add_horse(desc, side * 1.27F, -side);
    add_wheel(parts, side);
    parts.cylinder(
        {0.66F, 12.01F, -0.76F}, {side * 1.48F, 11.57F, 0.20F}, 0.028F, Stone::k_gold);
  }
  parts.box(-0.67F, 0.67F, 10.89F, 11.10F, -1.86F, -0.86F, Stone::k_bronze);
  parts.box(-0.67F, 0.67F, 11.10F, 11.62F, -1.02F, -0.86F, Stone::k_bronze);
  parts.cylinder(
      {-1.55F, 11.49F, 0.04F}, {1.55F, 11.49F, 0.04F}, 0.064F, Stone::k_gold);
  parts.cylinder({0, 11.49F, 0.04F}, {0, 11.20F, -0.94F}, 0.065F, Stone::k_bronze);
  desc.add_tapered_box(
      {0, 11.77F, -1.35F}, {0.32F, 0.67F, 0.23F}, {.top_x = 0.74F}, k_patina);
  desc.add_extrusion({{-1.58F, 12.21F},
                      {-1.18F, 12.24F},
                      {-1.15F, 12.52F},
                      {-1.07F, 12.58F},
                      {-1.18F, 12.76F},
                      {-1.32F, 12.84F},
                      {-1.52F, 12.78F}},
                     {.axis = 0, .from = -0.16F, .to = 0.16F},
                     Stone::k_bronze);
  parts.post(0, -1.35F, 12.69F, 12.79F, 0.21F, Stone::k_gold);
  parts.cylinder(
      {-0.18F, 12.32F, -1.35F}, {-0.70F, 12.95F, -1.15F}, 0.13F, Stone::k_bronze);
  parts.cylinder(
      {0.18F, 12.32F, -1.35F}, {0.66F, 12.01F, -0.76F}, 0.09F, Stone::k_bronze);
}

void add_victory(BuildingArchetypeDesc& desc, float side, float face) {
  BuildingPartLabel const label(desc, "winged victory");
  auto const at = [&](float x, float y, float z) {
    return QVector3D(side * x, y, face * z);
  };
  desc.add_extrusion(
      {{side * 2.10F, 6.66F},
       {side * 2.65F, 7.30F},
       {side * 2.61F, 6.83F},
       {side * 2.40F, 6.45F}},
      {.axis = 2, .from = face * 1.575F - 0.055F, .to = face * 1.575F + 0.055F},
      Stone::k_marble);
  desc.add_tapered_box(at(2.40F, 6.36F, 1.61F),
                       {0.21F, 0.48F, 0.09F},
                       {.top_x = 0.56F},
                       Stone::k_marble,
                       BuildingStateMask::All,
                       {0, 0, side * 30.F});
  desc.add_cylinder(
      at(2.02F, 6.94F, 1.52F), at(2.02F, 6.94F, 1.74F), 0.16F, Stone::k_marble);
  desc.add_cylinder(
      at(2.18F, 6.75F, 1.63F), at(1.47F, 7.12F, 1.63F), 0.058F, Stone::k_marble);
}

} // namespace

auto build_triumphal_arch_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_triumphal_arch_0");
  desc.set_material(k_building_material_stone);
  LotParts parts(desc);
  bool const damaged = state == BuildingState::Damaged;
  for (float const side : {-1.0F, 1.0F}) {
    add_pier(parts, side, state);
    if (state != BuildingState::Destroyed) {
      if (!damaged || side < 0) {
        add_trophy(desc, side);
      }
      if (!damaged) {
        add_eagle(desc, side);
      }
      for (float const face : {-1.0F, 1.0F}) {
        add_order(parts, side, face, damaged);
        if (!damaged) {
          add_victory(desc, side, face);
        }
      }
    }
  }
  if (state != BuildingState::Destroyed) {
    add_vault(desc);
    add_attic(parts, damaged);
    if (!damaged) {
      add_quadriga(parts);
    }
  }
  constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
  desc.scale_uniformly(1.0F / scale.horizontal);
  return desc;
}

} // namespace Render::GL
