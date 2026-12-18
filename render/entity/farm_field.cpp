#include "render/entity/farm_field.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "render/entity/civilian_actor.h"
#include "render/entity/farm_activity.h"
#include "render/entity/farm_meshes.h"

namespace Render::GL {
namespace {

constexpr float k_tau = 6.2831853F;
constexpr float k_bed_top = 0.034F;

auto hash01(int seed) -> float {
  return static_cast<float>(ambient_hash(static_cast<std::uint32_t>(seed)) & 0xFFFFU) /
         65536.0F;
}

auto wave(float u, float v, float freq, float phase) -> float {
  return std::sin(u * freq + phase) * std::cos(v * freq * 0.83F - phase * 0.61F);
}

auto lerp(const QVector3D& a, const QVector3D& b, float t) -> QVector3D {
  return a + (b - a) * std::clamp(t, 0.0F, 1.0F);
}

auto radial(float angle, float length) -> QVector3D {
  return {std::cos(angle) * length, 0.0F, std::sin(angle) * length};
}

// Ridges, stubble and standing grain all follow the same slightly wandering
// drill lines. Keep planting positions independent of the growth stage.
struct FieldRows {
  const FarmFieldSpec& spec;
  int rows = std::max(1, spec.rows);
  int per_row = std::max(1, spec.stalks_per_row);
  float span = spec.rows_along_x ? spec.half_z : spec.half_x;
  float run = spec.rows_along_x ? spec.half_x : spec.half_z;
  float spacing = 2.0F * span / static_cast<float>(rows);
  float pitch = 2.0F * run / static_cast<float>(per_row);

  auto at(int row, float along, float jitter = 0.0F) const -> QVector3D {
    const float line = static_cast<float>(row) + 0.5F;
    const float drift = 0.08F * std::sin(along * 6.7F + line * 1.4F);
    const float across = -span + (line + drift + jitter) * spacing;
    const float y = spec.ground_y + k_bed_top;
    return spec.center + (spec.rows_along_x ? QVector3D(along, y, across)
                                            : QVector3D(across, y, along));
  }

  auto cleared(const QVector3D& point) const -> bool {
    if (spec.worker_clearings && farm_activity_clearing(point, spec.rows_along_x)) {
      return true;
    }
    for (const auto& gap : spec.clearings) {
      const auto d = point - gap.center;
      if (d.x() * d.x() + d.z() * d.z() < gap.radius * gap.radius) {
        return true;
      }
    }
    return false;
  }
};

void add_soil_bed(BuildingArchetypeDesc& desc,
                  const FieldRows& field,
                  const FarmFieldPalette& palette) {
  BuildingPartMaterial const soil_material(desc, k_building_material_stone);
  const auto& spec = field.spec;
  const float y = spec.ground_y;
  // The foundation on a slope supplies only the four retaining walls.
  // Close the yard under the cart, the field margins and the gate as well.
  desc.add_box(QVector3D(0.0F, y - 0.010F, 0.017F),
               QVector3D(0.952F, 0.017F, 0.970F),
               lerp(palette.soil_dark, palette.soil, 0.35F),
               BuildingStateMask::All);
  desc.add_box(spec.center + QVector3D(0.0F, y + 0.012F, 0.0F),
               QVector3D(spec.half_x + 0.05F, 0.012F, spec.half_z + 0.05F),
               palette.soil_dark,
               BuildingStateMask::All);
  desc.add_box(spec.center + QVector3D(0.0F, y + 0.028F, 0.0F),
               QVector3D(spec.half_x, 0.006F, spec.half_z),
               lerp(palette.soil_dark, palette.soil, 0.48F),
               k_building_state_mask_intact);
  desc.add_box(spec.center + QVector3D(0.0F, y + 0.028F, 0.0F),
               QVector3D(spec.half_x, 0.006F, spec.half_z),
               palette.ash,
               BuildingStateMask::Destroyed);

  constexpr int k_segments = 5;
  const float step = 2.0F * field.run / static_cast<float>(k_segments);
  for (int row = 0; row < field.rows; ++row) {
    for (int segment = 0; segment < k_segments; ++segment) {
      const int seed = spec.seed * 31 + row * 11 + segment;
      const float start = -field.run + step * static_cast<float>(segment);
      const float end = start + step;
      const auto from = field.at(row, std::max(-field.run, start - 0.06F * step));
      const auto to = field.at(row, std::min(field.run, end + 0.06F * step));
      const float radius =
          std::min(0.036F, field.spacing * (0.41F + hash01(seed) * 0.07F));
      const auto soil =
          lerp(palette.soil, palette.soil_light, 0.20F + hash01(seed + 11) * 0.42F);
      if (!field.cleared((from + to) * 0.5F)) {
        desc.add_axial_mesh(
            FarmMesh::ridge, from, to, radius, soil, k_building_state_mask_intact);
      }
      desc.add_axial_mesh(FarmMesh::ridge,
                          from,
                          to,
                          radius,
                          palette.ash * 1.24F,
                          BuildingStateMask::Destroyed);
    }
  }

  // Break up the ploughed edges and the beaten paths with small clods.
  for (int i = 0; i < 32; ++i) {
    const int seed = spec.seed * 613 + i * 37;
    const auto center =
        spec.center + QVector3D((hash01(seed) - 0.5F) * 1.94F * spec.half_x,
                                y + k_bed_top,
                                (hash01(seed + 5) - 0.5F) * 1.94F * spec.half_z);
    const auto half =
        radial(hash01(seed + 7) * k_tau, 0.009F + hash01(seed + 11) * 0.018F);
    desc.add_axial_mesh(FarmMesh::ridge,
                        center - half,
                        center + half,
                        0.006F + hash01(seed + 17) * 0.011F,
                        lerp(palette.soil_dark, palette.soil_light, hash01(seed + 23)),
                        k_building_state_mask_intact);
  }
}

void add_stubble(BuildingArchetypeDesc& desc,
                 const QVector3D& base,
                 const FarmFieldPalette& palette,
                 int seed) {
  for (int cut = 0; cut < 2; ++cut) {
    const float angle = hash01(seed + cut) * k_tau;
    const auto foot = base + radial(angle, 0.007F);
    const auto end = foot + radial(angle, 0.006F) +
                     QVector3D(0, 0.025F + hash01(seed + cut + 3) * 0.023F, 0);
    desc.add_axial_mesh(FarmMesh::stem,
                        foot,
                        end,
                        0.0040F,
                        palette.stubble * (0.80F + hash01(seed + cut + 7) * 0.35F),
                        k_building_state_mask_intact);
  }
  // A few broken stalks lie across the furrows after the harvest.
  if (hash01(seed + 13) < 0.32F) {
    const auto start = base + QVector3D(0, 0.010F, 0);
    const auto broken =
        radial(hash01(seed + 14) * k_tau, 0.032F + hash01(seed + 15) * 0.034F);
    desc.add_axial_mesh(FarmMesh::stem,
                        start,
                        base + broken + QVector3D(0, 0.001F, 0),
                        0.0025F,
                        palette.stubble * 1.08F,
                        k_building_state_mask_intact);
  }
}

void add_leaves(BuildingArchetypeDesc& desc,
                const QVector3D& base,
                const FarmFieldPalette& palette,
                int stage,
                int seed,
                float vigor) {
  const bool sprout = stage == 1;
  const bool ripe = stage == 4;
  const int count = stage == 2 ? 6 : 3;
  const auto dark = ripe ? palette.stalk_gold_dark : palette.leaf_dark;
  const auto light =
      sprout ? palette.sprout : (ripe ? palette.stalk_gold : palette.leaf);
  const float start = hash01(seed + 43) * k_tau;
  for (int i = 0; i < count; ++i) {
    const int leaf = seed + i * 13;
    const float angle = start + static_cast<float>(i) * 2.40F;
    const float reach = (sprout ? 0.027F : 0.053F) * (0.72F + hash01(leaf + 1) * 0.52F);
    const float height = (sprout ? 0.042F : 0.096F) * vigor *
                         (i == 0 ? 1.06F : 0.40F + hash01(leaf + 2) * 0.59F);
    const auto tip = base + radial(angle, reach) + QVector3D(0, height, 0);
    desc.add_axial_mesh(FarmMesh::leaf,
                        base,
                        tip,
                        sprout ? 0.007F : 0.009F,
                        lerp(dark, light, 0.30F + hash01(leaf + 4) * 0.70F),
                        k_building_state_mask_intact);
  }
}

void add_wheat(BuildingArchetypeDesc& desc,
               const QVector3D& root,
               const FarmFieldPalette& palette,
               bool ripe,
               int seed,
               float vigor,
               float prevailing,
               float patch) {
  // Adjacent plants bow in the same direction. Each crown fans out into
  // several differently sized tillers so the ears don't hide one another.
  const float first = hash01(seed + 47) * k_tau;
  const auto bend = radial(prevailing, ripe ? 0.023F : 0.014F);
  const int count = hash01(seed + 31) < 0.48F ? 2 : 3;
  for (int i = 0; i < count; ++i) {
    const int stalk = seed + i * 113;
    const float angle =
        first + k_tau * static_cast<float>(i) / static_cast<float>(count);
    const auto spread = radial(angle, 0.012F + hash01(stalk + 3) * 0.013F);
    const auto foot = root + spread * 0.28F;
    const auto lean = bend * (0.50F + hash01(stalk + 5)) + spread;
    const float scale = vigor * (i == 0 ? 1.0F : 0.78F + hash01(stalk + 7) * 0.23F);
    const float height = (ripe ? 0.132F : 0.114F) * scale;
    const auto top = foot + lean + QVector3D(0, height, 0);
    const float tone = 0.05F + hash01(stalk + 11) * 0.86F + 0.27F * patch;
    const auto straw =
        ripe ? lerp(palette.stalk_gold_dark, palette.stalk_gold, 0.30F + tone)
             : lerp(palette.leaf, palette.stalk_green, tone);
    desc.add_axial_mesh(
        FarmMesh::stem, foot, top, 0.0040F, straw, k_building_state_mask_intact);

    if (i == 0) {
      const auto collar = foot + (top - foot) * 0.60F;
      const auto tip =
          collar + radial(angle + 1.4F, 0.057F) + QVector3D(0, height * 0.13F, 0);
      desc.add_axial_mesh(
          FarmMesh::leaf, collar, tip, 0.008F, straw, k_building_state_mask_intact);
    }

    const float nod = (ripe ? 0.021F : 0.010F) * (0.52F + hash01(stalk + 13));
    const auto direction =
        (radial(prevailing, nod) + spread * 0.65F + QVector3D(0, 0.042F, 0))
            .normalized();
    const float length = (ripe ? 0.061F : 0.048F) *
                         (0.80F + hash01(stalk + 17) * 0.34F) * std::sqrt(scale);
    const float radius =
        (ripe ? 0.0084F : 0.0070F) * (0.84F + hash01(stalk + 19) * 0.28F);
    const auto tip = top + direction * length;
    const auto gold =
        tone < 0.5F
            ? lerp(palette.head_gold_dark, palette.head_gold, tone * 2.0F)
            : lerp(palette.head_gold, palette.head_gold_light, tone * 2.0F - 1.0F);
    const auto ear = ripe ? gold : lerp(palette.head_green, gold, tone * 0.52F);
    desc.add_axial_mesh(
        FarmMesh::ear, top, tip, radius, ear, k_building_state_mask_intact);
    if (i == 0 || hash01(stalk + 23) < 0.38F) {
      const float beard =
          (ripe ? 0.028F : 0.017F) * (0.60F + hash01(stalk + 29) * 0.65F);
      desc.add_axial_mesh(FarmMesh::awns,
                          top + direction * (length * 0.68F),
                          tip + direction * beard,
                          radius,
                          ripe ? palette.awn : ear,
                          k_building_state_mask_intact);
    }
  }
}

void add_crop(BuildingArchetypeDesc& desc,
              const FieldRows& field,
              const FarmFieldPalette& palette,
              int stage) {
  BuildingPartMaterial const crop_material(desc, k_building_material_plant);
  const float phase = hash01(field.spec.seed * 173) * k_tau;
  for (int row = 0; row < field.rows; ++row) {
    for (int i = 0; i < field.per_row; ++i) {
      const int seed = field.spec.seed * 977 + (row * field.per_row + i) * 397;
      const float along = -field.run + field.pitch * (static_cast<float>(i) + 0.20F +
                                                      hash01(seed) * 0.60F);
      const auto root = field.at(row, along, (hash01(seed + 17) - 0.5F) * 0.42F);
      if (field.cleared(root)) {
        continue;
      }
      if (stage == 0) {
        if (hash01(seed + 37) < 0.62F) {
          add_stubble(desc, root, palette, seed);
        }
        continue;
      }
      const float patch = wave(root.x(), root.z(), 4.7F, phase);
      const float gust = wave(root.x(), root.z(), 7.3F, phase);
      const bool edge =
          i == 0 || i == field.per_row - 1 || row == 0 || row == field.rows - 1;
      const float vigor =
          (0.91F + hash01(seed + 53) * 0.18F + 0.09F * patch) * (edge ? 0.83F : 1.0F);
      add_leaves(desc, root, palette, stage, seed, vigor);
      if (stage >= 3) {
        add_wheat(
            desc, root, palette, stage == 4, seed, vigor, phase + 0.75F * gust, patch);
      }
    }
  }
}

void add_field_margin(BuildingArchetypeDesc& desc, const FarmFieldSpec& spec) {
  BuildingPartMaterial const grass_material(desc, k_building_material_plant);
  constexpr float k_fence_half = 0.94F;
  constexpr float k_fence_clearance = 0.035F;
  static const std::array<QVector3D, 3> k_grass{QVector3D(0.20F, 0.33F, 0.11F),
                                                QVector3D(0.27F, 0.38F, 0.13F),
                                                QVector3D(0.17F, 0.28F, 0.10F)};
  static const std::array<QVector3D, 3> k_flowers{QVector3D(0.82F, 0.18F, 0.14F),
                                                  QVector3D(0.92F, 0.90F, 0.82F),
                                                  QVector3D(0.34F, 0.44F, 0.82F)};
  const float min_x = spec.center.x() - spec.half_x;
  const float max_x = spec.center.x() + spec.half_x;
  const float min_z = spec.center.z() - spec.half_z;
  const float max_z = spec.center.z() + spec.half_z;

  struct Strip {
    float x0, x1, z0, z1;
  };
  const std::array<Strip, 3> strips{{
      {min_x, max_x, -k_fence_half + k_fence_clearance, min_z - 0.012F},
      {max_x + 0.012F, k_fence_half - k_fence_clearance, min_z, max_z},
      {-k_fence_half + k_fence_clearance, min_x - 0.012F, min_z, max_z},
  }};
  const auto headland = farm_activity_lane(spec.rows_along_x, k_farm_headland_lane);
  const auto stook = farm_activity_stook_anchor();
  int seed = spec.seed * 389;
  for (const Strip& strip : strips) {
    const float width = strip.x1 - strip.x0;
    const float depth = strip.z1 - strip.z0;
    if (width < 0.02F || depth < 0.02F) {
      continue;
    }
    const int tufts = static_cast<int>((width * depth) / 0.0016F);
    for (int i = 0; i < std::min(tufts, 48); ++i) {
      ++seed;
      const QVector3D base(strip.x0 + hash01(seed) * width,
                           spec.ground_y + 0.004F,
                           strip.z0 + hash01(seed + 3) * depth);
      if (spec.worker_clearings &&
          ((std::abs(base.x() - headland.from.x()) < 0.055F &&
            base.z() >= headland.from.z() && base.z() <= headland.to.z()) ||
           std::hypot(base.x() - stook.x(), base.z() - stook.z()) < 0.083F)) {
        continue;
      }
      const float height = 0.030F + hash01(seed + 5) * 0.030F;
      const QVector3D green =
          k_grass[static_cast<std::size_t>(hash01(seed + 7) * 2.99F)] *
          (0.92F + hash01(seed + 9) * 0.16F);
      for (int blade = 0; blade < 3; ++blade) {
        const float angle = hash01(seed + 23 + blade) * k_tau;
        const float splay = 0.011F + hash01(seed + 29 + blade) * 0.021F;
        const auto tip =
            base + radial(angle, splay) +
            QVector3D(0, height * (0.60F + 0.14F * static_cast<float>(blade)), 0);
        desc.add_axial_mesh(FarmMesh::leaf,
                            base,
                            tip,
                            0.005F,
                            green * (0.94F + 0.05F * static_cast<float>(blade)),
                            k_building_state_mask_intact);
      }
      if (hash01(seed + 17) < 0.32F) {
        const auto bloom = base + QVector3D(0.0F, height * 1.12F, 0.0F);
        desc.add_axial_mesh(
            FarmMesh::stem, base, bloom, 0.0025F, green, k_building_state_mask_intact);
        desc.add_cone(bloom + QVector3D(0, 0.006F, 0),
                      bloom,
                      0.009F,
                      k_flowers[static_cast<std::size_t>(hash01(seed + 19) * 2.99F)],
                      k_building_state_mask_intact);
      }
    }
  }
}

} // namespace

void add_farm_field(BuildingArchetypeDesc& desc,
                    const FarmFieldSpec& spec,
                    const FarmFieldPalette& palette,
                    int stage) {
  const int clamped_stage = std::clamp(stage, 0, k_farm_render_stage_count - 1);
  const FieldRows field{spec};
  add_soil_bed(desc, field, palette);
  add_field_margin(desc, spec);
  add_crop(desc, field, palette, clamped_stage);
}

void add_granary_front(BuildingArchetypeDesc& desc,
                       const QVector3D& doorstep,
                       const QVector3D& boards,
                       const QVector3D& timber) {
  BuildingPartMaterial const wood(desc, k_building_material_wood);
  const auto box =
      [&](const QVector3D& offset, const QVector3D& half, const QVector3D& color) {
        desc.add_box(doorstep + offset, half, color, k_building_state_mask_intact);
      };
  const auto shade = timber * 0.46F;
  box({0, 0.10F, -0.005F}, {0.074F, 0.10F, 0.005F}, shade);
  box({0, 0.213F, -0.009F}, {0.105F, 0.013F, 0.014F}, timber);
  for (const float side : {-1.0F, 1.0F}) {
    box({side * 0.083F, 0.10F, -0.010F}, {0.010F, 0.10F, 0.011F}, timber);
    for (int i = 0; i < 3; ++i) {
      const float x = side * (0.013F + 0.024F * static_cast<float>(i));
      box({x, 0.10F, -0.012F},
          {0.011F, 0.098F, 0.004F},
          boards * (i == 1 ? 0.86F : 1.0F));
    }
    for (const float y : {0.043F, 0.157F}) {
      box({side * 0.037F, y, -0.019F}, {0.034F, 0.009F, 0.004F}, timber);
    }
    // Narrow, slatted vents let air reach the stored grain.
    const float x = side * 0.206F;
    box({x, 0.157F, -0.004F}, {0.034F, 0.031F, 0.005F}, shade);
    for (const float y : {0.146F, 0.168F}) {
      box({x, y, -0.012F}, {0.035F, 0.004F, 0.005F}, boards);
    }
    box({x, 0.120F, -0.008F}, {0.041F, 0.006F, 0.010F}, timber);
  }
}

void add_farm_scarecrow(BuildingArchetypeDesc& desc,
                        const QVector3D& base,
                        const QVector3D& timber,
                        const QVector3D& cloth,
                        const QVector3D& straw) {

  constexpr float k_up = 0.425F;
  constexpr float k_across = k_up * (5.1F / 7.14F);
  constexpr auto intact = k_building_state_mask_intact;
  auto const at = [&](float x, float y, float z) {
    return base + QVector3D(x * k_across, y * k_up, z * k_across);
  };
  desc.add_cylinder(at(0, 0, 0), at(0, 0.52F, 0), 0.019F * k_across, timber, intact);
  desc.add_cylinder(
      at(-0.19F, 0.40F, 0), at(0.19F, 0.40F, 0), 0.014F * k_across, timber, intact);
  {
    BuildingPartMaterial const shirt(desc, k_building_material_cloth);
    desc.add_box(at(0, 0.36F, 0),
                 QVector3D(0.075F * k_across, 0.085F * k_up, 0.045F * k_across),
                 cloth,
                 intact);
    desc.add_box(at(0, 0.31F, 0),
                 QVector3D(0.077F * k_across, 0.009F * k_up, 0.047F * k_across),
                 timber,
                 intact);
    for (const float side : {-1.0F, 1.0F}) {
      const auto wrist = at(side * 0.16F, 0.393F, 0);
      desc.add_cylinder(
          at(side * 0.055F, 0.40F, 0), wrist, 0.041F * k_across, cloth * 0.88F, intact);
      desc.add_cone(
          at(side * 0.20F, 0.345F, 0), wrist, 0.032F * k_across, straw, intact);
    }
  }
  desc.add_cylinder(
      at(0, 0.44F, 0), at(0, 0.535F, 0), 0.053F * k_across, straw, intact);
  desc.add_cylinder(
      at(0, 0.52F, 0), at(0, 0.531F, 0), 0.105F * k_across, straw * 0.82F, intact);
  desc.add_cylinder(
      at(0, 0.53F, 0), at(0, 0.553F, 0), 0.064F * k_across, cloth * 0.72F, intact);
  desc.add_cone(at(0, 0.552F, 0), at(0, 0.605F, 0), 0.067F * k_across, straw, intact);
  desc.add_cylinder(at(0.0F, 0.0F, 0.0F),
                    at(0.06F, 0.18F, 0.02F),
                    0.018F * k_across,
                    timber * 0.6F,
                    BuildingStateMask::Destroyed);
}

} // namespace Render::GL
