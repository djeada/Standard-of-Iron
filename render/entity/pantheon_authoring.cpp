#include <QVector2D>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <span>

#include "game/units/building_body.h"
#include "game/units/landmark_walk.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/classical_column.h"
#include "render/entity/lot_parts.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

namespace Stone = Roman::BuildingPalette;
namespace Plan = Game::Units::LandmarkWalk::Pantheon;
using Plan::k_center_z;
using Plan::k_floor;
using Plan::k_spring;
constexpr float k_radians = std::numbers::pi_v<float> / 180.0F;
constexpr float k_crown = 12.80F;
constexpr float k_wall = 6.90F;
constexpr QVector3D k_granite{0.46F, 0.41F, 0.36F};
constexpr QVector3D k_patina{0.26F, 0.37F, 0.32F};
constexpr QVector3D k_brick{0.71F, 0.46F, 0.31F};

// Follow the drum round to the two straight returns of the portico.
void add_podium(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "Pantheon steps");
  constexpr float half = Plan::k_porch_half;
  constexpr float front = Plan::k_landing;
  const auto course = [&](float radius, float low, float high, const QVector3D& stone) {
    BuildingOutline plan{{-half, front}, {half, front}};
    const float start = std::asin(half / radius);
    const float sweep = 2.0F * (std::numbers::pi_v<float> - start);
    for (int i = 0; i <= 48; ++i) {
      const float angle = start + sweep * static_cast<float>(i) / 48.0F;
      plan.emplace_back(radius * std::sin(angle),
                        k_center_z + radius * std::cos(angle));
    }
    desc.add_extrusion(plan, {.axis = 1, .from = low, .to = high}, stone);
  };
  course(Plan::k_drum, 0, 0.20F, Stone::k_limestone_shade);
  course(7.06F, 0.20F, 0.56F, Stone::k_limestone);
  course(7.13F, 0.56F, k_floor, Stone::k_marble);
  constexpr float tread = (Plan::k_front - front) / Plan::k_steps;
  for (int i = 0; i < Plan::k_steps; ++i) {
    const float z = Plan::k_front - static_cast<float>(i) * tread;
    const float top = k_floor * static_cast<float>(i + 1) / Plan::k_steps;
    parts.box(-half, half, 0, top, z - tread, z, Stone::k_marble);
  }
}

// A field of alternating round and square inlays catches the light of the eye.
void add_pavement(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "rotunda pavement");
  for (int i = -3; i <= 3; ++i) {
    for (int j = -3; j <= 3; ++j) {
      if (i * i + j * j > 12) {
        continue;
      }
      const float x = 1.40F * static_cast<float>(i);
      const float z = k_center_z + 1.40F * static_cast<float>(j);
      desc.add_box({x, k_floor, z}, {0.64F, 0.006F, 0.64F}, Stone::k_marble_shade);
      if ((i + j) % 2 == 0) {
        parts.post(x, z, k_floor, k_floor + 0.014F, 0.50F, Stone::k_terracotta_dark);
      } else {
        desc.add_box({x, k_floor + 0.01F, z}, {0.42F, 0.004F, 0.42F}, k_patina);
      }
    }
  }
}

struct Bay {
  BuildingArchetypeDesc& desc;
  float yaw;
  float sine{std::sin(yaw * k_radians)};
  float cosine{std::cos(yaw * k_radians)};

  auto point(float x, float y, float radius) const -> QVector3D {
    return {x * cosine + radius * sine, y, k_center_z + radius * cosine - x * sine};
  }

  void block(float x,
             float y,
             float radius,
             const QVector3D& half,
             const QVector3D& stone) const {
    desc.add_rotated_box(point(x, y, radius), half, {0, yaw, 0}, stone);
  }
};

// Seven shrines face the nave and the centre of the pavement. The eighth
// division is the passage through the thickness of the drum.
void add_shrine(const Bay& bay, bool gabled) {
  auto& desc = bay.desc;
  const BuildingPartLabel label(desc, "marble shrine");
  bay.block(0, 2.38F, 6.06F, {1.13F, 1.66F, 0.10F}, Stone::k_limestone_dark);
  bay.block(0,
            2.41F,
            5.94F,
            {0.86F, 1.56F, 0.04F},
            gabled ? Stone::k_terracotta_dark : k_patina);
  for (const float side : {-1.0F, 1.0F}) {
    const float x = side * 0.98F;
    bay.block(x, 0.88F, 5.88F, {0.22F, 0.16F, 0.22F}, Stone::k_marble);
    desc.add_axial_mesh(Column::shaft,
                        bay.point(x, 1.04F, 5.88F),
                        bay.point(x, 3.94F, 5.88F),
                        0.16F,
                        Stone::k_limestone);
    desc.add_axial_mesh(Column::echinus,
                        bay.point(x, 3.62F, 5.88F),
                        bay.point(x, 3.94F, 5.88F),
                        0.21F,
                        Stone::k_marble);
  }
  bay.block(0, 4.04F, 5.88F, {1.32F, 0.10F, 0.24F}, Stone::k_marble);
  if (gabled) {
    desc.add_tapered_box(bay.point(0, 4.34F, 5.88F),
                         {1.3F, 0.20F, 0.22F},
                         {.top_x = 0.0F},
                         Stone::k_limestone,
                         BuildingStateMask::All,
                         {0, bay.yaw, 0});
  }
  const BuildingPartMaterial bronze(desc, k_building_material_metal);
  desc.add_cylinder(
      bay.point(0, 2.63F, 5.91F), bay.point(0, 2.63F, 5.78F), 0.58F, Stone::k_bronze);
  desc.add_cylinder(
      bay.point(0, 2.63F, 5.78F), bay.point(0, 2.63F, 5.72F), 0.26F, Stone::k_gold);
}

// The brick relieving arches mark the weight of the dome over the drum.
void add_relief(const Bay& bay) {
  const BuildingPartLabel label(bay.desc, "relieving arch");
  for (int i = -3; i <= 3; ++i) {
    const float angle = static_cast<float>(i) * (180.0F / 7.0F);
    const float x = 0.79F * std::sin(angle * k_radians);
    const float y = 3.06F + 0.79F * std::cos(angle * k_radians);
    bay.desc.add_tapered_box(bay.point(x, y, 6.87F),
                             {0.08F, 0.12F, 0.21F},
                             {.bottom_z = 0.74F},
                             Stone::k_terracotta_dark,
                             BuildingStateMask::All,
                             {angle, bay.yaw + 90.0F, 0});
  }
  bay.block(0, 3.06F, 6.87F, {0.92F, 0.06F, 0.08F}, Stone::k_terracotta_dark);
}

void add_drum(BuildingArchetypeDesc& desc, BuildingState state) {
  const BuildingPartLabel label(desc, "brick rotunda");
  constexpr int sides = 32;
  const auto vertex = [](int i, float radius) {
    const float a = static_cast<float>(i) * (360.0F / sides) * k_radians;
    return QVector2D(radius * std::sin(a), k_center_z + radius * std::cos(a));
  };
  // Leave two wedges out at the door. Its jambs meet the inner ends.
  for (int i = 1; i < sides - 1; ++i) {
    const float angle = (static_cast<float>(i) + 0.5F) * (360.0F / sides);
    const Bay bay{desc, angle};
    const auto ring =
        [&](float low, float high, float inner, float outer, const QVector3D& color) {
          desc.add_extrusion({vertex(i, inner),
                              vertex(i, outer),
                              vertex(i + 1, outer),
                              vertex(i + 1, inner)},
                             {.axis = 1, .from = low, .to = high},
                             color);
        };
    if (state == BuildingState::Destroyed) {
      const float top = 1.24F + static_cast<float>(i % 5) * 0.51F;
      ring(k_floor, top, 6.10F, k_wall, Stone::k_limestone_shade);
      continue;
    }
    ring(k_floor,
         k_spring,
         6.10F,
         k_wall,
         i % 2 == 0 ? k_brick : Stone::k_plaster_shade);
    const bool jamb = i == 1 || i == sides - 2;
    ring(k_floor, 1.18F, jamb ? 6.10F : 5.90F, 7.04F, Stone::k_limestone_shade);
    ring(4.55F, 4.80F, jamb ? 6.10F : 5.86F, 7.04F, Stone::k_marble_shade);
    ring(6.26F, k_spring, 5.78F, 7.06F, Stone::k_marble);
    bay.block(0, 5.54F, 6.04F, {0.40F, 0.52F, 0.06F}, Stone::k_limestone_dark);
    bay.block(0, 5.54F, 5.97F, {0.32F, 0.43F, 0.025F}, Stone::k_marble);
    if (i % 2 == 0) {
      bay.block(0, 2.86F, 6.91F, {0.17F, 1.68F, 0.10F}, Stone::k_limestone_shade);
    }
    if (i % 2 == 1 && i > 4 && i < sides - 4) {
      add_relief(bay);
    }
    if (i % 4 == 0) {
      add_shrine({desc, static_cast<float>(i) * (360.0F / sides)}, i % 8 == 0);
    }
  }
}

// One continuous section comes up the stepped haunch, over the lip and
// back down the intrados. Leave both ends uncapped to keep the oculus open.
template <std::size_t N>
auto turn_dome(std::array<ProfileRing, N> rings) -> std::unique_ptr<Mesh> {
  for (auto& ring : rings) {
    ring.height = (ring.height - k_spring) / (k_crown - k_spring);
    ring.radius /= Plan::k_drum;
  }
  return turned_profile(rings, 56, false);
}

constexpr int k_rows = 5;
constexpr int k_sectors = 28;
constexpr float k_start = 3.0F;
constexpr float k_pitch = 13.0F;

auto dome() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("pantheon/dome"), [] {
        constexpr auto outside = std::to_array<ProfileRing>({
            {k_spring, k_wall},       {8.35F, k_wall},
            {8.41F, 7.08F},           {8.60F, 7.08F},
            {8.62F, 6.68F},           {8.92F, 6.68F},
            {8.94F, 6.34F},           {9.24F, 6.34F},
            {9.26F, 6.00F},           {9.56F, 6.00F},
            {9.58F, 5.66F},           {9.88F, 5.66F},
            {9.90F, 5.32F},           {10.20F, 5.32F},
            {11.02F, 4.55F},          {11.71F, 3.54F},
            {12.20F, 2.45F},          {12.48F, 1.41F},
            {k_crown, 1.41F},         {k_crown, Plan::k_oculus},
            {12.21F, Plan::k_oculus},
        });
        // The narrow ledges between the five courses stand proud of the
        // recessed faces. Radial ribs below subdivide them into coffers.
        std::array<ProfileRing, outside.size() + 4 * (k_rows + 1) + 1> rings{};
        auto next = std::copy(outside.begin(), outside.end(), rings.begin());
        const auto inside = [&](float angle, float radius) {
          *next++ = {k_spring + radius * std::sin(angle * k_radians),
                     radius * std::cos(angle * k_radians)};
        };
        for (int i = k_rows; i >= 0; --i) {
          const float angle = k_start + static_cast<float>(i) * k_pitch;
          inside(angle + 1.0F, Plan::k_vault);
          inside(angle + 0.6F, Plan::k_vault - 0.14F);
          inside(angle - 0.6F, Plan::k_vault - 0.14F);
          inside(angle - 1.0F, Plan::k_vault);
        }
        inside(0, Plan::k_vault);
        return turn_dome(rings);
      });
  return mesh;
}

// The plates and their raised seams share the same break points. There is
// one seam to every second coffer, narrowing as it approaches the eye.
constexpr auto k_plates = std::to_array<ProfileRing>({
    {10.10F, 5.30F},
    {10.10F, 5.34F},
    {10.26F, 5.34F},
    {11.10F, 4.57F},
    {11.80F, 3.56F},
    {12.30F, 2.47F},
    {12.58F, 1.44F},
    {12.70F, 1.44F},
    {12.72F, 1.38F},
});

auto dome_cover() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("pantheon/roof"), [] { return turn_dome(k_plates); });
  return mesh;
}

auto eye_ring() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("pantheon/rim"), [] {
        return turn_dome(std::to_array<ProfileRing>({
            {12.58F, 1.38F},
            {12.64F, 1.57F},
            {12.79F, 1.57F},
            {12.92F, 1.46F},
            {12.92F, Plan::k_oculus},
            {k_crown, Plan::k_oculus},
        }));
      });
  return mesh;
}

void add_roof_plates(BuildingArchetypeDesc& desc, bool damaged) {
  const BuildingPartLabel label(desc, "bronze roof plates");
  const BuildingPartMaterial metal(desc, k_building_material_metal);
  const QVector3D base(0, k_spring, k_center_z);
  const QVector3D top(0, k_crown, k_center_z);
  desc.add_axial_mesh(dome_cover, base, top, Plan::k_drum, k_patina);
  desc.add_axial_mesh(eye_ring, base, top, Plan::k_drum, Stone::k_bronze);
  constexpr QVector3D seam{0.42F, 0.53F, 0.43F};
  // Only the sloping plates have seams. Both turned hems run continuously.
  constexpr auto slope = std::span(k_plates).subspan<2, 5>();
  for (std::size_t i = 1; i < slope.size(); ++i) {
    const auto [low, outer] = slope[i - 1];
    const auto [high, inner] = slope[i];
    const float run = outer - inner;
    const float rise = high - low;
    const float tilt = -std::atan2(run, rise) / k_radians;
    const QVector3D half(0.025F * outer, 0.5F * std::hypot(run, rise), 0.075F);
    for (int sector = 0; sector < k_sectors; sector += 2) {
      if (damaged && sector == 4 && i < 4) {
        continue;
      }
      const Bay bay{desc, static_cast<float>(sector) * (360.0F / k_sectors)};
      desc.add_tapered_box(bay.point(0, (high + low) * 0.5F, (inner + outer) * 0.5F),
                           half,
                           {.top_x = inner / outer},
                           seam,
                           BuildingStateMask::All,
                           {tilt, bay.yaw, 0});
    }
  }
}

void add_vault(BuildingArchetypeDesc& desc, bool damaged) {
  const BuildingPartLabel label(desc, "coffered dome");
  const QVector3D base(0, k_spring, k_center_z);
  const QVector3D top(0, k_crown, k_center_z);
  desc.add_axial_mesh(dome, base, top, Plan::k_drum, Stone::k_marble_shade);
  for (int sector = 0; sector < k_sectors; ++sector) {
    const Bay bay{desc, static_cast<float>(sector) * (360.0F / k_sectors)};
    for (int row = 0; row < k_rows; ++row) {
      if (damaged && sector == row + 2) {
        continue;
      }
      const float angle = k_start + (static_cast<float>(row) + 0.5F) * k_pitch;
      const float pitch = angle * k_radians;
      const float cosine = std::cos(pitch);
      const float radius = Plan::k_vault - 0.06F;
      desc.add_tapered_box(
          bay.point(0, k_spring + radius * std::sin(pitch), radius * cosine),
          {0.11F * cosine, 0.65F, 0.095F},
          {.top_x = 0.84F},
          Stone::k_marble,
          BuildingStateMask::All,
          {-angle, bay.yaw, 0});
    }
  }
  add_roof_plates(desc, damaged);
}

void add_entry(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "bronze doors");
  constexpr float edge = Plan::k_door_half;
  constexpr float face = Plan::k_facade;
  // Set the stone back behind the open leaves and their bronze panels.
  constexpr float jamb = edge + 0.12F;
  parts.box(-jamb, jamb, Plan::k_lintel, k_spring, 3.95F, face, Stone::k_marble);
  for (const float side : {-1.0F, 1.0F}) {
    const float wing = side * (jamb + Plan::k_porch_half) * 0.5F;
    desc.add_box(
        {wing, (k_floor + k_spring) * 0.5F, face - 0.54F},
        {(Plan::k_porch_half - jamb) * 0.5F, (k_spring - k_floor) * 0.5F, 0.54F},
        Stone::k_limestone);
    desc.add_box(
        {side * 5.075F, 3.61F, 3.22F}, {0.575F, 2.89F, 0.80F}, Stone::k_limestone);
    desc.add_box({side * (edge + 0.14F), 2.71F, face + 0.06F},
                 {0.14F, 1.99F, 0.06F},
                 Stone::k_marble);
    const BuildingPartMaterial bronze(desc, k_building_material_metal);
    const float x = side * jamb;
    desc.add_box({x, 2.71F, 4.49F}, {0.08F, 1.99F, 0.61F}, Stone::k_bronze);
    for (const float y : {1.38F, 2.71F, 4.04F}) {
      desc.add_box({x - side * 0.09F, y, 4.49F}, {0.03F, 0.52F, 0.44F}, k_patina);
    }
    const float niche = side * 3.52F;
    desc.add_box({niche, 2.77F, face + 0.02F}, {0.68F, 1.70F, 0.03F}, k_patina);
    desc.add_cylinder(
        {niche, 3.13F, face}, {niche, 3.13F, face + 0.13F}, 0.46F, Stone::k_gold);
  }
  parts.box(-1.60F, 1.60F, Plan::k_lintel, 4.88F, face, face + 0.22F, Stone::k_marble);
}

void add_portico_columns(LotParts& parts, BuildingState state) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "granite colonnade");
  constexpr float half = Plan::k_column_half;
  for (const auto& column : Plan::k_columns) {
    for (const float side : {-1.0F, 1.0F}) {
      const float x = side * column.x;
      const float z = column.z;
      desc.add_box({x, k_floor + 0.10F, z}, {half, 0.10F, half}, Stone::k_marble);
      parts.post(x, z, 0.92F, 1.07F, 0.29F, Stone::k_marble_shade);
      if (state == BuildingState::Destroyed ||
          (state == BuildingState::Damaged && x > 4.F && z > 7.F)) {
        parts.post(x, z, 1.07F, 1.45F + 0.21F * column.x, 0.22F, k_granite);
        continue;
      }
      desc.add_axial_mesh(
          Column::shaft, {x, 1.07F, z}, {x, 5.14F, z}, 0.23F, k_granite);
      desc.add_axial_mesh(
          Column::echinus, {x, 4.72F, z}, {x, 5.14F, z}, 0.30F, Stone::k_marble);
      for (const float offset : {-0.20F, 0.20F}) {
        parts.cylinder({x + offset, 5.F, z + 0.14F},
                       {x + offset, 5.F, z + 0.30F},
                       0.09F,
                       Stone::k_limestone);
      }
      parts.box(x - half,
                x + half,
                5.14F,
                Plan::k_porch_ceiling,
                z - half,
                z + half,
                Stone::k_marble);
    }
  }
}

// The feathers are cut to the rake of the tympanum. Each wing is one
// casting, with a second layer over the root where it meets the shield.
void add_winged_shield(LotParts& parts) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "winged shield");
  const BuildingPartMaterial metal(desc, k_building_material_metal);
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_extrusion({{side * 0.30F, 7.07F},
                        {side * 0.75F, 7.25F},
                        {side * 4.46F, 6.32F},
                        {side * 3.32F, 6.32F},
                        {side * 2.45F, 6.54F},
                        {side * 2.86F, 6.33F},
                        {side * 2.05F, 6.33F},
                        {side * 1.44F, 6.55F},
                        {side * 1.73F, 6.34F},
                        {side * 1.09F, 6.34F},
                        {side * 0.30F, 6.65F}},
                       {.axis = 2, .from = 7.60F, .to = 7.71F},
                       Stone::k_bronze);
    desc.add_extrusion({{side * 0.28F, 6.86F},
                        {side * 0.76F, 7.18F},
                        {side * 3.10F, 6.55F},
                        {side * 1.28F, 6.79F},
                        {side * 0.82F, 6.70F}},
                       {.axis = 2, .from = 7.68F, .to = 7.76F},
                       Stone::k_gold);
  }
  parts.cylinder({0, 6.86F, 7.62F}, {0, 6.86F, 7.78F}, 0.55F, Stone::k_gold);
  parts.cylinder({0, 6.86F, 7.78F}, {0, 6.86F, 7.83F}, 0.46F, k_patina);
  desc.add_cone({0, 6.86F, 7.83F}, {0, 6.86F, 8.04F}, 0.34F, Stone::k_gold);
}

void add_pediment(LotParts& parts, bool damaged) {
  auto& desc = parts.desc();
  const BuildingPartLabel label(desc, "portico pediment");
  constexpr float half = Plan::k_porch_half;
  parts.box(-5.40F,
            5.40F,
            Plan::k_porch_ceiling,
            5.52F,
            Plan::k_facade,
            7.72F,
            Stone::k_marble);
  parts.box(-5.35F, 5.35F, 5.52F, 5.98F, Plan::k_facade, 7.68F, Stone::k_limestone);
  parts.box(-half, half, 5.98F, 6.21F, Plan::k_facade, 7.88F, Stone::k_marble);
  desc.add_tapered_box({0, 6.94F, 6.09F},
                       {5.50F, 0.73F, 1.53F},
                       {.top_x = 0.0F},
                       Stone::k_limestone_shade);
  for (const float side : {-1.0F, 1.0F}) {
    const QVector3D lean(0, 0, -side * 14.86F);
    desc.add_rotated_box(
        {side * 2.76F, 6.96F, 7.75F}, {2.86F, 0.11F, 0.13F}, lean, Stone::k_marble);
    const BuildingPartMaterial metal(desc, k_building_material_metal);
    desc.add_rotated_box(
        {side * 2.76F, 7.04F, 6.04F}, {2.86F, 0.065F, 1.68F}, lean, k_patina);
    for (int i = 0; i < 10; ++i) {
      const float x = 0.26F + 0.52F * static_cast<float>(i);
      parts.cylinder(
          {side * x, 5.75F, 7.68F}, {side * x, 5.75F, 7.72F}, 0.08F, Stone::k_bronze);
    }
    // Standing seams running down the porch continue the dome's metalwork.
    for (const float z : {5.14F, 5.94F, 6.74F, 7.54F}) {
      desc.add_rotated_box(
          {side * 2.76F, 7.12F, z}, {2.86F, 0.04F, 0.045F}, lean, Stone::k_bronze);
    }
  }
  if (!damaged) {
    add_winged_shield(parts);
  }
}

} // namespace

auto build_pantheon_desc(BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc("roman_pantheon_0");
  desc.set_material(k_building_material_stone);
  LotParts parts(desc);
  add_podium(parts);
  add_pavement(parts);
  add_drum(desc, state);
  add_portico_columns(parts, state);
  if (state != BuildingState::Destroyed) {
    const bool damaged = state == BuildingState::Damaged;
    add_entry(parts);
    add_pediment(parts, damaged);
    add_vault(desc, damaged);
  }
  desc.scale_uniformly(1.0F /
                       Game::Units::building_spawn_scale("marketplace").horizontal);
  return desc;
}

} // namespace Render::GL
