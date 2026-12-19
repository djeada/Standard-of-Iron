#include "render/entity/wall_gate_authoring.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>

#include "game/core/component_gameplay.h"
#include "game/core/entity.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/roman/building_palette.h"

namespace Render::GL {

namespace {

constexpr float k_jamb_offset = Engine::Core::GateComponent::k_passage_half_width;
constexpr float k_structure_half_span =
    Engine::Core::GateComponent::k_structure_half_span;
constexpr float k_jamb_depth = 0.30F;

constexpr float k_tower_center_x = k_jamb_offset + 0.50F;
constexpr float k_tower_half_x = 0.46F;
constexpr float k_tower_half_z = 0.44F;
constexpr float k_tower_rise = 0.90F;
constexpr float k_leaf_thickness = 0.075F;
constexpr float k_leaf_board_width = 0.27F;

constexpr float k_leaf_height_ratio = 0.82F;

constexpr auto k_mask_intact = k_building_state_mask_intact;

auto leaf_height(const WallGeometry& geometry) -> float {
  return geometry.stake_height * k_leaf_height_ratio;
}

auto lintel_height(const WallGeometry& geometry) -> float {
  return leaf_height(geometry) + 0.24F;
}

auto tower_top(const WallGeometry& geometry) -> float {
  return geometry.stake_height + geometry.post_extra_height + k_tower_rise;
}

void add_gate_tower(BuildingArchetypeDesc& desc,
                    const WallPalette& palette,
                    const WallGeometry& geometry,
                    float side) {
  const float cx = side * k_tower_center_x;
  const float bottom = geometry.earthwork_base ? geometry.berm_height * 0.5F : 0.02F;
  const float top = tower_top(geometry);
  const float half_height = (top - bottom) * 0.5F;
  const QVector3D plank = palette.wood_mid;
  const QVector3D seam = palette.wood_dark;

  desc.add_box(QVector3D(cx, bottom + half_height, 0.0F),
               QVector3D(k_tower_half_x, half_height, k_tower_half_z),
               plank,
               k_mask_intact);
  desc.add_box(QVector3D(cx, bottom + half_height * 0.32F, 0.0F),
               QVector3D(k_tower_half_x, half_height * 0.32F, k_tower_half_z),
               palette.wood_dark * 0.7F,
               BuildingStateMask::Destroyed);

  for (const float t : {0.30F, 0.55F, 0.80F}) {
    desc.add_box(QVector3D(cx, bottom + (top - bottom) * t, 0.0F),
                 QVector3D(k_tower_half_x + 0.045F, 0.049F, k_tower_half_z + 0.045F),
                 seam,
                 k_mask_intact);
  }

  for (const float pz : {-1.0F, 1.0F}) {
    const float riser = top - bottom;
    desc.add_box(QVector3D(cx, bottom + riser * 0.675F, pz * (k_tower_half_z + 0.01F)),
                 QVector3D(0.055F, 0.25F, 0.02F),
                 palette.wood_dark * 0.35F,
                 BuildingStateMask::Normal);
    // Opposed diagonal knees brace the lower two bays of the gatehouse.
    for (int bay = 0; bay < 2; ++bay) {
      desc.add_rotated_box(
          {cx, bottom + riser * (0.175F + bay * 0.25F), pz * (k_tower_half_z + 0.018F)},
          {0.58F, 0.057F, 0.032F},
          {0, 0, (bay == 0 ? side : -side) * 47.0F},
          palette.wood_dark,
          k_mask_intact);
    }
  }

  const float post_radius = geometry.post_radius * 0.40F;
  for (const float px : {-1.0F, 1.0F}) {
    for (const float pz : {-1.0F, 1.0F}) {
      const QVector3D foot(cx + px * k_tower_half_x, 0.02F, pz * k_tower_half_z);
      desc.add_cylinder(foot,
                        QVector3D(foot.x(), top + 0.34F, foot.z()),
                        post_radius,
                        palette.wood_dark,
                        k_mask_intact);
      desc.add_cone(
          QVector3D(foot.x(), top + 0.33F, foot.z()),
          QVector3D(foot.x(), top + 0.34F + geometry.tip_height * 0.7F, foot.z()),
          post_radius * 1.02F,
          palette.wood_dark,
          BuildingStateMask::Normal);
      desc.add_cylinder(foot,
                        QVector3D(foot.x() + px * 0.05F, top * 0.30F, foot.z()),
                        post_radius,
                        palette.wood_dark,
                        BuildingStateMask::Destroyed);
    }
  }

  desc.add_box(QVector3D(cx, top + 0.03F, 0.0F),
               QVector3D(k_tower_half_x + 0.08F, 0.035F, k_tower_half_z + 0.08F),
               palette.wood_light,
               k_mask_intact);
  for (const float depth : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(cx, top - 0.12F, depth * (k_tower_half_z + 0.025F)),
                 QVector3D(k_tower_half_x + 0.04F, 0.035F, 0.025F),
                 palette.masonry_accent,
                 k_mask_intact);
  }
  const float parapet_y = top + 0.21F;
  for (const float pz : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(cx, parapet_y, pz * (k_tower_half_z + 0.06F)),
                 QVector3D(k_tower_half_x + 0.08F, 0.15F, 0.025F),
                 plank,
                 BuildingStateMask::Normal);
  }
  for (const float px : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(cx + px * (k_tower_half_x + 0.06F), parapet_y, 0.0F),
                 QVector3D(0.025F, 0.15F, k_tower_half_z + 0.08F),
                 plank,
                 BuildingStateMask::Normal);
  }
}

void add_gate_bridge(BuildingArchetypeDesc& desc,
                     const WallPalette& palette,
                     const WallGeometry& geometry) {
  const float y = tower_top(geometry) - 0.30F;
  const float half_length = k_tower_center_x - k_tower_half_x;
  const float half_depth = 0.40F;

  desc.add_box(QVector3D(0.0F, y, 0.0F),
               QVector3D(half_length, 0.035F, half_depth),
               palette.wood_dark,
               k_mask_intact);
  for (const float pz : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(0.0F, y - 0.09F, pz * (half_depth - 0.08F)),
                 QVector3D(half_length, 0.05F, 0.05F),
                 palette.wood_dark,
                 k_mask_intact);
    desc.add_box(QVector3D(0.0F, y + 0.21F, pz * half_depth),
                 QVector3D(half_length, 0.16F, 0.025F),
                 palette.wood_mid,
                 BuildingStateMask::Normal);
    desc.add_box(QVector3D(0.0F, y + 0.50F, pz * half_depth),
                 QVector3D(half_length, 0.037F, 0.037F),
                 palette.wood_dark,
                 BuildingStateMask::Normal);
    for (float px = -2.4F; px <= 2.41F; px += 0.8F) {
      desc.add_box(QVector3D(px, y + 0.27F, pz * half_depth),
                   QVector3D(0.035F, 0.26F, 0.035F),
                   palette.wood_dark,
                   BuildingStateMask::Normal);
    }
  }

  // The deck seams are cut between boards rather than raised over the walkway.
  constexpr int k_boards = 12;
  const float board_width = 2.0F * half_length / k_boards;
  for (int i = 0; i < k_boards; ++i) {
    const float px = -half_length + board_width * (i + 0.5F);
    desc.add_box({px, y + 0.045F, 0},
                 {board_width * 0.483F, 0.025F, half_depth},
                 weathered(palette.wood_light, i, 0.11F),
                 k_mask_intact);
  }
}

void add_jamb(BuildingArchetypeDesc& desc,
              const WallPalette& palette,
              const WallGeometry& geometry,
              float x,
              float z) {
  const float radius = geometry.post_radius * 1.05F;
  const float top = geometry.stake_height + geometry.post_extra_height + 0.18F;

  const float lean =
      (decay_hash(static_cast<int>((x * 31.0F) + (z * 7.0F))) - 0.5F) * 0.16F;

  desc.add_cylinder(QVector3D(x, 0.02F, z),
                    QVector3D(x, top, z),
                    radius,
                    palette.wood_mid,
                    BuildingStateMask::Normal);
  desc.add_cylinder(QVector3D(x, 0.02F, z),
                    QVector3D(x + lean, top * 0.94F, z + (lean * 0.5F)),
                    radius,
                    palette.wood_mid,
                    BuildingStateMask::Damaged);
  desc.add_cylinder(QVector3D(x, 0.02F, z),
                    QVector3D(x + (lean * 2.6F), top * 0.42F, z + (lean * 1.4F)),
                    radius * 0.96F,
                    palette.wood_dark,
                    BuildingStateMask::Destroyed);
  desc.add_cone(QVector3D(x, top - 0.01F, z),
                QVector3D(x, top + geometry.tip_height, z),
                radius * 1.02F,
                palette.wood_light,
                BuildingStateMask::Normal);

  BuildingPartMaterial const binding(desc, wall_binding_material(geometry));
  for (const float band : {geometry.lower_rail_y, geometry.upper_rail_y}) {
    desc.add_cylinder(QVector3D(x, band - 0.05F, z),
                      QVector3D(x, band + 0.05F, z),
                      radius * 1.12F,
                      wall_binding_color(palette, geometry),
                      band > geometry.lower_rail_y ? BuildingStateMask::Normal
                                                   : k_mask_intact);
  }
}

void add_piers(BuildingArchetypeDesc& desc,
               const WallPalette& palette,
               const WallGeometry& geometry) {
  constexpr int k_stakes_per_pier = 2;
  const float pier_inner = k_tower_center_x + k_tower_half_x + 0.02F;
  const float pier_outer = k_structure_half_span;
  const float span = pier_outer - pier_inner;
  const float spacing = span / static_cast<float>(k_stakes_per_pier);
  const float stake_radius = geometry.post_radius * 0.82F;

  for (const float side : {-1.0F, 1.0F}) {
    for (int i = 0; i < k_stakes_per_pier; ++i) {
      const float x = side * (pier_inner + (spacing * (static_cast<float>(i) + 0.5F)));
      const float height = geometry.stake_height * (i % 2 == 0 ? 1.0F : 0.94F);
      const float roll = decay_hash((i * 13) + static_cast<int>(side * 5.0F) + 2);
      const bool snaps = roll < 0.45F;
      const BuildingStateMask upright =
          snaps ? BuildingStateMask::Normal : k_mask_intact;

      desc.add_cylinder(QVector3D(x, 0.0F, 0.0F),
                        QVector3D(x, height, 0.0F),
                        stake_radius,
                        (i % 2 == 0) ? palette.wood_mid : palette.wood_light,
                        upright);
      desc.add_cone(QVector3D(x, height - 0.01F, 0.0F),
                    QVector3D(x, height + geometry.tip_height, 0.0F),
                    stake_radius * 1.02F,
                    palette.wood_light,
                    upright);
      if (snaps) {
        desc.add_cylinder(QVector3D(x, 0.0F, 0.0F),
                          QVector3D(x, height * (0.35F + (roll * 0.6F)), 0.0F),
                          stake_radius,
                          palette.wood_dark,
                          BuildingStateMask::Damaged);
      }
      if (roll > 0.72F) {
        desc.add_cylinder(QVector3D(x, 0.0F, 0.0F),
                          QVector3D(x, height * (0.2F + (roll * 0.25F)), 0.0F),
                          stake_radius * 0.95F,
                          palette.wood_dark,
                          BuildingStateMask::Destroyed);
      }
    }

    const float mid = side * (pier_inner + (span * 0.5F));
    for (const float rail : {geometry.lower_rail_y, geometry.upper_rail_y}) {
      BuildingPartMaterial const binding(desc, wall_binding_material(geometry));
      desc.add_box(QVector3D(mid, rail, 0.0F),
                   QVector3D(span * 0.5F, 0.05F, stake_radius * 1.25F),
                   wall_binding_color(palette, geometry),
                   rail > geometry.lower_rail_y ? BuildingStateMask::Normal
                                                : k_mask_intact);
    }

    if (geometry.earthwork_base) {
      BuildingPartMaterial const earth(desc, k_building_material_stone);
      desc.add_box(QVector3D(mid, geometry.berm_height * 0.5F, 0.0F),
                   QVector3D(span * 0.5F, geometry.berm_height * 0.5F, 0.34F),
                   palette.earth_light);
    }
  }
}

void add_stone_gatehouse(BuildingArchetypeDesc& desc,
                         const WallPalette& palette,
                         const WallGeometry& geometry) {
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  const float wall_top = geometry.masonry_height;
  const float top = wall_top + 1.25F;
  constexpr float k_half_x = 0.80F;
  const float half_z = geometry.masonry_half_width + 0.34F;
  const float tower_x = k_jamb_offset + k_half_x;
  const QVector3D slit = palette.wood_dark * 0.30F;

  for (const float side : {-1.0F, 1.0F}) {
    const float cx = side * tower_x;
    desc.add_box(QVector3D(cx, 0.14F, 0.0F),
                 QVector3D(k_half_x + 0.06F, 0.14F, half_z + 0.06F),
                 palette.wood_dark);
    desc.add_box(QVector3D(cx, top * 0.5F, 0.0F),
                 QVector3D(k_half_x, top * 0.5F, half_z),
                 palette.wood_mid,
                 k_mask_intact);
    desc.add_box(QVector3D(cx, 0.40F, 0.0F),
                 QVector3D(k_half_x + 0.028F, 0.12F, half_z + 0.028F),
                 palette.masonry_accent,
                 k_mask_intact);
    desc.add_box(QVector3D(cx, top - 0.14F, 0.0F),
                 QVector3D(k_half_x + 0.03F, 0.06F, half_z + 0.03F),
                 palette.wood_dark,
                 k_mask_intact);
    desc.add_box(QVector3D(cx, wall_top, 0.0F),
                 QVector3D(k_half_x + 0.04F, 0.05F, half_z + 0.04F),
                 palette.masonry_accent,
                 k_mask_intact);
    desc.add_box(QVector3D(cx, top + 0.035F, 0.0F),
                 QVector3D(k_half_x + 0.06F, 0.035F, half_z + 0.06F),
                 palette.wood_light,
                 k_mask_intact);

    for (int mx = -1; mx <= 1; ++mx) {
      for (int mz = -1; mz <= 1; ++mz) {
        if (mx == 0 && mz == 0) {
          continue;
        }
        const bool falls =
            decay_hash((mx * 7) + (mz * 3) + (static_cast<int>(side) * 11) + 40) < 0.4F;
        desc.add_box(QVector3D(cx + (static_cast<float>(mx) * (k_half_x - 0.10F)),
                               top + 0.07F + 0.13F,
                               static_cast<float>(mz) * (half_z - 0.10F)),
                     QVector3D(0.14F, 0.13F, 0.14F),
                     palette.wood_light,
                     falls ? BuildingStateMask::Normal : k_mask_intact);
      }
    }

    for (const float face : {-1.0F, 1.0F}) {
      for (const float y : {wall_top * 0.52F, wall_top + 0.60F}) {
        desc.add_box(QVector3D(cx, y, face * (half_z + 0.004F)),
                     QVector3D(0.045F, 0.20F, 0.006F),
                     slit,
                     k_mask_intact);
      }
    }

    desc.add_box(QVector3D(cx, 0.45F, 0.0F),
                 QVector3D(k_half_x * 0.92F,
                           0.45F + (0.35F * decay_hash(static_cast<int>(side) + 9)),
                           half_z * 0.92F),
                 palette.wood_dark,
                 BuildingStateMask::Destroyed);
  }

  const float crown = leaf_height(geometry) + 0.10F;
  const float spring = crown - 0.50F;
  const float curtain_top = wall_top + 0.45F;
  const float curtain_half_z = geometry.masonry_half_width + 0.10F;
  desc.add_box(
      QVector3D(0.0F, (crown + curtain_top) * 0.5F, 0.0F),
      QVector3D(k_jamb_offset + 0.10F, (curtain_top - crown) * 0.5F, curtain_half_z),
      palette.wood_mid,
      k_mask_intact);
  constexpr int k_steps = 4;
  constexpr float k_step = 0.30F;
  for (const float side : {-1.0F, 1.0F}) {
    for (int step = 0; step < k_steps; ++step) {
      const float low = spring + ((crown - spring) * static_cast<float>(step) /
                                  static_cast<float>(k_steps));
      desc.add_box(QVector3D(side * (k_jamb_offset -
                                     (k_step * (static_cast<float>(step) + 0.5F))),
                             (low + crown) * 0.5F,
                             0.0F),
                   QVector3D(k_step * 0.5F, (crown - low) * 0.5F, curtain_half_z),
                   (step % 2 == 0) ? palette.wood_light : palette.wood_mid,
                   k_mask_intact);
    }
  }

  for (int merlon = -3; merlon <= 3; ++merlon) {
    for (const float face : {-1.0F, 1.0F}) {
      desc.add_box(QVector3D(static_cast<float>(merlon) * 0.78F,
                             curtain_top + 0.14F,
                             face * (curtain_half_z - 0.09F)),
                   QVector3D(0.20F, 0.14F, 0.09F),
                   palette.wood_light,
                   (merlon % 2 == 0) ? k_mask_intact : BuildingStateMask::Normal);
    }
  }
}

// A painted frieze sits on the fixed lintel, clear of the moving doors.
void add_gate_crest(BuildingArchetypeDesc& desc,
                    std::string_view nation,
                    const WallGeometry& geometry) {
  const bool roman = nation.starts_with("roman");
  if (!roman && !nation.starts_with("carthage")) {
    return;
  }
  const auto paint =
      roman ? Roman::BuildingPalette::k_blue_light : Carthage::BuildingPalette::k_teal;
  const auto gilt =
      roman ? Roman::BuildingPalette::k_gold : Carthage::BuildingPalette::k_saffron;
  const float y = geometry.stone_gatehouse ? geometry.masonry_height + 0.11F
                                           : lintel_height(geometry) + 0.21F;
  const float front = geometry.stone_gatehouse ? geometry.masonry_half_width + 0.10F
                                               : k_jamb_depth + 0.065F;
  BuildingPartLabel const label(desc, "gate_frieze");
  BuildingPartMaterial const timber(desc, k_building_material_wood);
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box(
        {0, y, side * front}, {k_jamb_offset, 0.176F, 0.046F}, paint, k_mask_intact);
    BuildingPartMaterial const bronze(desc, k_building_material_metal);
    for (const float edge : {-1.0F, 1.0F}) {
      desc.add_box({0, y + edge * 0.17F, side * (front + 0.04F)},
                   {k_jamb_offset, 0.026F, 0.024F},
                   gilt,
                   k_mask_intact);
    }
    const QVector3D plate(0, y, side * (front + 0.09F));
    desc.add_box(plate, {0.42F, 0.315F, 0.055F}, paint * 0.74F, k_mask_intact);
    const auto face = plate + QVector3D(0, 0, side * 0.055F);
    if (!roman) {
      add_punic_tanit_relief(
          desc, face, BuildingFacadePlane::XY, 0.42F, gilt, paint, k_mask_intact, side);
    } else if (side > 0) {
      add_roman_aquila_relief(desc, face, BuildingFacadePlane::XY, 0.56F, gilt, paint);
    } else {
      desc.add_cylinder(
          face, face + QVector3D(0, 0, -0.035F), 0.185F, gilt, k_mask_intact);
    }
  }
}

} // namespace

auto build_wall_gate_desc(std::string_view name_prefix,
                          const WallPalette& palette,
                          const WallGeometry& geometry) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(name_prefix) + "_gate");
  desc.set_material(k_building_material_wood);

  if (geometry.stone_gatehouse) {
    add_stone_gatehouse(desc, palette, geometry);
    add_gate_crest(desc, name_prefix, geometry);
    desc.set_material(k_building_material_stone);
    add_rubble_field(desc,
                     RubbleField{.center = QVector3D(0.0F, 0.0F, 0.0F),
                                 .extent = QVector3D(k_structure_half_span * 0.85F,
                                                     0.0F,
                                                     k_jamb_depth * 1.6F),
                                 .stone = palette.rubble,
                                 .stone_dark = palette.earth_dark,
                                 .count = 7,
                                 .seed = 73,
                                 .states = BuildingStateMask::Damaged});
    add_rubble_field(desc,
                     RubbleField{.center = QVector3D(0.0F, 0.0F, 0.0F),
                                 .extent = QVector3D(
                                     k_structure_half_span, 0.0F, k_jamb_depth * 2.4F),
                                 .stone = palette.rubble,
                                 .stone_dark = palette.earth_dark,
                                 .chunk_scale = 1.4F,
                                 .count = 16,
                                 .seed = 313,
                                 .states = BuildingStateMask::Destroyed});
    return desc;
  }

  if (geometry.earthwork_base) {
    BuildingPartMaterial const earth(desc, k_building_material_stone);
    constexpr float k_sink = 0.03F;
    const float half_height = (geometry.berm_height + k_sink) * 0.5F;
    const float center_y = (geometry.berm_height - k_sink) * 0.5F;
    for (const float side : {-1.0F, 1.0F}) {
      desc.add_box(QVector3D(side * k_jamb_offset, center_y, 0.0F),
                   QVector3D(0.30F, half_height, 0.34F),
                   palette.earth_light);
    }
  }

  for (const float side : {-1.0F, 1.0F}) {
    for (const float depth : {-k_jamb_depth, k_jamb_depth}) {
      add_jamb(desc, palette, geometry, side * k_jamb_offset, depth);
    }
  }

  const float lintel_y = lintel_height(geometry);
  for (const float depth : {-k_jamb_depth, k_jamb_depth}) {
    desc.add_box(QVector3D(0.0F, lintel_y, depth),
                 QVector3D(k_jamb_offset + 0.18F, 0.095F, 0.08F),
                 palette.wood_dark,
                 k_mask_intact);
  }

  for (const float side : {-1.0F, 1.0F}) {
    add_gate_tower(desc, palette, geometry, side);
  }
  add_gate_bridge(desc, palette, geometry);
  add_gate_crest(desc, name_prefix, geometry);

  desc.add_rotated_box(QVector3D(0.35F, 0.10F, k_jamb_depth * 1.6F),
                       QVector3D(k_jamb_offset * 0.9F, 0.075F, 0.16F),
                       QVector3D(0.0F, 14.0F, 6.0F),
                       palette.wood_dark,
                       BuildingStateMask::Destroyed);

  add_piers(desc, palette, geometry);

  desc.set_material(k_building_material_stone);
  add_rubble_field(
      desc,
      RubbleField{
          .center = QVector3D(0.0F, 0.0F, 0.0F),
          .extent = QVector3D(k_structure_half_span * 0.85F, 0.0F, k_jamb_depth * 1.4F),
          .stone = palette.rubble,
          .stone_dark = palette.earth_dark,
          .count = 6,
          .seed = 71,
          .states = BuildingStateMask::Damaged});
  add_rubble_field(
      desc,
      RubbleField{.center = QVector3D(0.0F, 0.0F, 0.0F),
                  .extent = QVector3D(k_structure_half_span, 0.0F, k_jamb_depth * 1.9F),
                  .stone = palette.rubble,
                  .stone_dark = palette.earth_dark,
                  .chunk_scale = 1.2F,
                  .count = 13,
                  .seed = 311,
                  .states = BuildingStateMask::Destroyed});
  desc.set_material(k_building_material_wood);
  add_charred_beams(desc,
                    CharredBeams{.center = QVector3D(0.0F, 0.0F, 0.0F),
                                 .extent = QVector3D(k_jamb_offset, 0.0F, 0.35F),
                                 .timber = palette.wood_dark * 0.45F,
                                 .length = 0.8F,
                                 .count = 4,
                                 .seed = 209,
                                 .states = BuildingStateMask::Destroyed});
  desc.set_material(k_building_material_stone);
  add_scorch_patch(
      desc,
      ScorchPatch{.center = QVector3D(0.0F, 0.0F, 0.0F),
                  .radius = k_jamb_offset * 1.3F,
                  .count = 5,
                  .seed = 407,
                  .states = static_cast<BuildingStateMask>(
                      static_cast<std::uint8_t>(BuildingStateMask::Damaged) |
                      static_cast<std::uint8_t>(BuildingStateMask::Destroyed))});

  return desc;
}

auto build_wall_gate_leaf_desc(std::string_view name_prefix,
                               const WallPalette& palette,
                               const WallGeometry& geometry) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(name_prefix) + "_gate_leaf");
  desc.set_material(k_building_material_wood);
  const float length = k_jamb_offset;
  const float face = k_leaf_thickness + 0.03F;

  struct LeafState {
    BuildingStateMask mask;
    float scale;
  };
  constexpr std::array<LeafState, 3> k_states{
      LeafState{.mask = BuildingStateMask::Normal, .scale = 1.0F},
      LeafState{.mask = BuildingStateMask::Damaged, .scale = 0.86F},
      LeafState{.mask = BuildingStateMask::Destroyed, .scale = 0.55F}};
  for (const LeafState& leaf : k_states) {
    const float height = leaf_height(geometry) * leaf.scale;
    const float base = 0.03F;

    desc.add_box(QVector3D(-length * 0.5F, base + height * 0.5F, 0.0F),
                 QVector3D(length * 0.5F - 0.03F,
                           height * 0.5F - 0.06F,
                           k_leaf_thickness * 0.55F),
                 palette.wood_dark * 0.55F,
                 leaf.mask);
    const int boards = static_cast<int>(std::ceil(length / k_leaf_board_width));
    const float pitch = length / static_cast<float>(boards);
    for (int board = 0; board < boards; ++board) {
      const float roll = decay_hash((board * 17) + 5);
      const float board_height = height * (0.985F + roll * 0.015F);
      desc.add_box(QVector3D(-pitch * (static_cast<float>(board) + 0.5F),
                             base + board_height * 0.5F,
                             0.0F),
                   QVector3D(pitch * 0.5F - 0.009F,
                             board_height * 0.5F,
                             k_leaf_thickness * (0.90F + roll * 0.10F)),
                   palette.wood_mid + (palette.wood_light - palette.wood_mid) * roll,
                   leaf.mask);
    }

    const float low = base + height * 0.17F;
    const float high = base + height * 0.83F;
    const float ledge_half = length * 0.5F - 0.03F;
    const float rise = high - low;
    const float run = length - 0.16F;
    const float brace_half = std::sqrt(rise * rise + run * run) * 0.5F - 0.05F;
    const float brace_degrees =
        std::atan2(rise, run) * 180.0F / std::numbers::pi_v<float>;
    for (const float side : {-1.0F, 1.0F}) {
      for (const float y : {low, high}) {
        desc.add_box(QVector3D(-length * 0.5F, y, side * (face - 0.015F)),
                     QVector3D(ledge_half, 0.090F, 0.035F),
                     palette.wood_dark,
                     leaf.mask);
      }
      desc.add_rotated_box(
          QVector3D(-length * 0.5F, (low + high) * 0.5F, side * (face - 0.02F)),
          QVector3D(brace_half, 0.071F, 0.025F),
          QVector3D(0.0F, 0.0F, -brace_degrees),
          palette.wood_dark,
          leaf.mask);
    }
    desc.add_box(QVector3D(-(length - 0.06F), base + height * 0.5F, 0.0F),
                 QVector3D(0.06F, height * 0.47F, face),
                 palette.wood_dark,
                 leaf.mask);

    BuildingPartMaterial const iron(desc, k_building_material_metal);
    for (const float side : {-1.0F, 1.0F}) {
      for (const float y : {low, high}) {
        desc.add_box(QVector3D(-length * 0.30F, y, side * (face + 0.029F)),
                     QVector3D(length * 0.30F, 0.044F, 0.013F),
                     palette.iron * 0.8F,
                     leaf.mask);
        desc.add_cylinder({-0.18F, y - 0.135F, side * (face + 0.035F)},
                          {-0.18F, y + 0.135F, side * (face + 0.035F)},
                          0.065F,
                          palette.iron,
                          leaf.mask);
      }
      desc.add_box(
          QVector3D(-(length - 0.06F), base + height * 0.55F, side * (face + 0.012F)),
          QVector3D(0.035F, 0.07F, 0.012F),
          palette.iron,
          leaf.mask);
    }
  }
  return desc;
}

} // namespace Render::GL
