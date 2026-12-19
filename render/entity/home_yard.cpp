#include "render/entity/home_yard.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "render/entity/building_decay.h"

namespace Render::GL {
namespace {

constexpr std::array<QVector3D, 4> k_leaf_greens{QVector3D(0.13F, 0.43F, 0.12F),
                                                 QVector3D(0.30F, 0.56F, 0.13F),
                                                 QVector3D(0.075F, 0.30F, 0.11F),
                                                 QVector3D(0.44F, 0.63F, 0.15F)};
constexpr std::array<QVector3D, 3> k_blossoms{QVector3D(0.80F, 0.26F, 0.22F),
                                              QVector3D(0.90F, 0.74F, 0.28F),
                                              QVector3D(0.86F, 0.84F, 0.78F)};
const QVector3D k_earth_dark{0.30F, 0.23F, 0.16F};
const QVector3D k_log_bark{0.353F, 0.177F, 0.081F};
const QVector3D k_log_end{0.761F, 0.508F, 0.251F};
const QVector3D k_plank{0.545F, 0.302F, 0.15F};
const QVector3D k_sack{0.74F, 0.64F, 0.46F};

auto jitter(int seed, int salt) -> float {
  return decay_hash(seed * 131 + salt * 17) - 0.5F;
}

auto leaf(int seed, int salt) -> QVector3D {
  auto const index = static_cast<std::size_t>(decay_hash(seed * 7 + salt) * 3.99F);
  return k_leaf_greens[index % k_leaf_greens.size()] *
         (0.92F + decay_hash(seed * 11 + salt * 3) * 0.16F);
}

void add_jar(BuildingArchetypeDesc& desc,
             const QVector3D& foot,
             float scale,
             const QVector3D& clay,
             const QVector3D& band) {
  auto const at = [&](float y) {
    return foot + QVector3D(0.0F, y * scale, 0.0F);
  };
  float const r = 0.070F * scale;
  desc.add_cone(at(0.050F), at(-0.004F), r * 0.95F, clay, k_building_state_mask_intact);
  desc.add_cylinder(at(0.048F), at(0.180F), r, clay, k_building_state_mask_intact);
  desc.add_cylinder(
      at(0.118F), at(0.132F), r * 1.02F, band, k_building_state_mask_intact);
  desc.add_cone(at(0.178F), at(0.262F), r, clay, k_building_state_mask_intact);
  desc.add_cylinder(
      at(0.226F), at(0.288F), r * 0.36F, clay, k_building_state_mask_intact);
  desc.add_cylinder(
      at(0.280F), at(0.296F), r * 0.52F, band, k_building_state_mask_intact);
}

void add_wall_foot_wear(BuildingArchetypeDesc& desc, const HomeYardStyle& style) {
  float const face = style.wall_face + 0.006F;
  float const depth = 0.045F;
  float const half_y = 0.0375F;
  float const y = style.wall_foot_y + half_y + 0.002F;
  float const gap = std::max(style.wall_foot_door_gap, 0.05F);
  float const front_half = face;
  float const segment = (front_half - gap) * 0.5F;
  for (float const side : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(side * (gap + segment), y, face - depth),
                 QVector3D(segment, half_y, depth),
                 style.wall_foot,
                 k_building_state_mask_intact);
  }
  desc.add_box(QVector3D(0.0F, y - 0.002F, -(face - depth)),
               QVector3D(front_half, half_y - 0.002F, depth),
               style.wall_foot * 0.96F,
               k_building_state_mask_intact);
  for (float const side : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(side * (face - depth), y + 0.002F, 0.0F),
                 QVector3D(depth, half_y - 0.004F, face - 2.0F * depth - 0.006F),
                 style.wall_foot * 1.03F,
                 k_building_state_mask_intact);
  }
}

void add_vine(BuildingArchetypeDesc& desc, const HomeYardStyle& style) {
  // The espalier wraps around the corner, with each cluster on a branch.
  const float w = style.wall_half;
  const QVector3D root(-w - 0.024F, 0.08F, w + 0.024F);
  desc.add_cylinder(root,
                    root + QVector3D(0, 0.82F, 0),
                    0.016F,
                    k_log_bark,
                    k_building_state_mask_intact);
  const BuildingPartMaterial leaves(desc, k_building_material_plant);
  for (int i = 0; i < 6; ++i) {
    const bool front = i % 2 == 0;
    const QVector3D lateral = front ? QVector3D(1, 0, 0) : QVector3D(0, 0, -1);
    const auto node = root + QVector3D(0, 0.14F + i * 0.11F, 0);
    const auto sprig =
        lateral * (0.13F + 0.08F * decay_hash(style.seed + i)) + QVector3D(0, 0.12F, 0);
    desc.add_cylinder(
        node, node + sprig, 0.012F, leaf(style.seed, 2), k_building_state_mask_intact);
    for (float position : {0.36F, 0.91F}) {
      const auto extent =
          front ? QVector3D(0.089F, 0.056F, 0.025F) : QVector3D(0.025F, 0.056F, 0.089F);
      const auto turn = front ? QVector3D(0, 0, 31) : QVector3D(31, 0, 0);
      desc.add_rotated_box(node + sprig * position,
                           extent,
                           turn,
                           leaf(style.seed, i + 30),
                           k_building_state_mask_intact);
    }
  }
}

} // namespace

auto home_visual_variant(std::uint32_t seed) -> int {
  std::uint32_t const parity = seed & 1U;
  std::uint32_t mixed = seed >> 1U;
  mixed ^= mixed >> 16U;
  mixed *= 0x7FEB352DU;
  mixed ^= mixed >> 15U;
  constexpr std::uint32_t k_per_parity = k_home_visual_variant_count / 2;
  return static_cast<int>(((mixed % k_per_parity) * 2U) + parity);
}

void add_home_yard(BuildingArchetypeDesc& desc, const HomeYardStyle& style) {
  float const p = style.plinth_half;
  float const w = style.wall_half;
  int const seed = style.seed;

  for (int stone = 0; stone < 3; ++stone) {
    float const z = p + 0.082F + 0.135F * static_cast<float>(stone);
    desc.add_box(QVector3D(jitter(seed, stone) * 0.036F, 0.003F + 0.001F * stone, z),
                 QVector3D(0.167F - 0.015F * stone, 0.012F, 0.059F),
                 style.stone * (0.92F + decay_hash(seed + stone) * 0.12F),
                 k_building_state_mask_intact);
  }

  float const pile_x = -(p + 0.05F);
  constexpr std::array<int, 3> k_logs_per_row{3, 2, 1};
  constexpr float k_log_r = 0.042F;
  for (std::size_t row = 0; row < k_logs_per_row.size(); ++row) {
    for (int log = 0; log < k_logs_per_row[row]; ++log) {
      int const log_seed = seed * 29 + static_cast<int>(row) * 5 + log;
      float const x =
          pile_x - (static_cast<float>(log) + 0.5F * static_cast<float>(row)) *
                       (k_log_r * 2.05F);
      float const y = k_log_r + static_cast<float>(row) * k_log_r * 1.78F;
      float const z0 = -0.58F + jitter(log_seed, 1) * 0.05F;
      float const z1 = 0.12F + jitter(log_seed, 2) * 0.05F;
      float const r = k_log_r * (0.88F + decay_hash(log_seed) * 0.22F);
      desc.add_cylinder(QVector3D(x, y, z0),
                        QVector3D(x, y, z1),
                        r,
                        k_log_bark * (0.9F + decay_hash(log_seed + 3) * 0.2F),
                        k_building_state_mask_intact);
      for (float const end : {z0 - 0.004F, z1 + 0.004F}) {
        desc.add_cylinder(QVector3D(x, y, end - 0.003F),
                          QVector3D(x, y, end + 0.003F),
                          r * 0.86F,
                          k_log_end,
                          k_building_state_mask_intact);
      }
    }
  }
  float const bed_x = p + 0.10F;
  desc.add_box(QVector3D(bed_x, 0.050F, 0.0F),
               QVector3D(0.075F, 0.050F, 0.52F),
               k_plank,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(bed_x, 0.1015F, 0.0F),
               QVector3D(0.062F, 0.0025F, 0.50F),
               k_earth_dark,
               k_building_state_mask_intact);
  for (int plant = 0; plant < 8; ++plant) {
    int const plant_seed = seed * 41 + plant;
    float const z =
        -0.44F + 0.125F * static_cast<float>(plant) + jitter(plant_seed, 1) * 0.03F;
    float const height = 0.07F + decay_hash(plant_seed) * 0.08F;
    QVector3D const base(bed_x + jitter(plant_seed, 2) * 0.03F, 0.102F, z);
    desc.add_cone(base,
                  base + QVector3D(0.0F, height, 0.0F),
                  0.050F + decay_hash(plant_seed + 5) * 0.022F,
                  leaf(seed, plant),
                  k_building_state_mask_intact);
    if (decay_hash(plant_seed + 9) > 0.55F) {
      auto const bloom =
          k_blossoms[static_cast<std::size_t>(plant) % k_blossoms.size()];
      desc.add_cylinder(base + QVector3D(0.0F, height * 0.82F, 0.0F),
                        base + QVector3D(0.0F, height * 0.82F + 0.012F, 0.0F),
                        0.018F,
                        bloom,
                        k_building_state_mask_intact);
    }
  }

  add_vine(desc, style);

  // Group the two water jars on the same side of the entrance as the herb bed.
  float const jar_x = style.door_half_width + 0.17F;
  add_jar(desc, QVector3D(jar_x, 0, p + 0.07F), 0.90F, style.clay, style.clay_dark);
  add_jar(desc,
          QVector3D(jar_x + 0.139F, 0, p + 0.058F),
          0.69F,
          style.clay,
          style.clay_dark);
  QVector3D const pithos(w * 0.55F, 0.0F, -(p + 0.12F));
  desc.add_cylinder(pithos,
                    pithos + QVector3D(0.0F, 0.15F, 0.0F),
                    0.105F,
                    style.clay,
                    k_building_state_mask_intact);
  desc.add_cone(pithos + QVector3D(0.0F, 0.148F, 0.0F),
                pithos + QVector3D(0.0F, 0.215F, 0.0F),
                0.105F,
                style.clay,
                k_building_state_mask_intact);
  desc.add_cylinder(pithos + QVector3D(0.0F, 0.196F, 0.0F),
                    pithos + QVector3D(0.0F, 0.208F, 0.0F),
                    0.060F,
                    k_plank,
                    k_building_state_mask_intact);
  for (int sack = 0; sack < 3; ++sack) {
    QVector3D const at(w * 0.55F - 0.20F - 0.11F * static_cast<float>(sack % 2),
                       0.0F,
                       -(p + 0.08F + 0.05F * static_cast<float>(sack / 2)));
    float const lift = sack == 2 ? 0.085F : 0.0F;
    desc.add_cylinder(at + QVector3D(0.0F, lift, 0.0F),
                      at + QVector3D(0.0F, lift + 0.09F, 0.0F),
                      0.055F,
                      k_sack * (0.94F + decay_hash(seed + sack * 3) * 0.10F),
                      k_building_state_mask_intact);
    desc.add_cone(at + QVector3D(0.0F, lift + 0.088F, 0.0F),
                  at + QVector3D(0.0F, lift + 0.118F, 0.0F),
                  0.050F,
                  k_sack * 0.92F,
                  k_building_state_mask_intact);
  }

  add_wall_foot_wear(desc, style);

  QVector3D const flue(style.vent.x(), style.chimney_base_y, style.vent.z());

  float const top =
      style.clay_oven_chimney ? style.vent.y() - 0.10F : style.vent.y() + 0.02F;
  if (style.clay_oven_chimney) {
    desc.add_cylinder(flue,
                      QVector3D(flue.x(), top, flue.z()),
                      0.085F,
                      style.clay,
                      k_building_state_mask_intact);
    desc.add_cylinder(QVector3D(flue.x(), top - 0.012F, flue.z()),
                      QVector3D(flue.x(), top + 0.012F, flue.z()),
                      0.100F,
                      style.clay_dark,
                      k_building_state_mask_intact);
  } else {
    float const half_h = (top - flue.y()) * 0.5F;
    desc.add_box(QVector3D(flue.x(), flue.y() + half_h, flue.z()),
                 QVector3D(0.085F, half_h, 0.085F),
                 style.chimney,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(flue.x(), top + 0.014F, flue.z()),
                 QVector3D(0.092F, 0.014F, 0.092F),
                 style.chimney * 0.82F,
                 k_building_state_mask_intact);
  }
}

} // namespace Render::GL
