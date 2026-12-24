#include "render/entity/nations/carthage/temple_authoring.h"

#include <QVector3D>

#include <array>
#include <cmath>
#include <cstdint>

#include "game/visuals/town_layout.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_battlements.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_state.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/frame/render_archetype.h"

namespace Render::GL::Carthage {

using namespace temple_detail;

namespace {

struct CarthageTemplePalette {
  QVector3D sandstone = BuildingPalette::k_sandstone;
  QVector3D sandstone_light = BuildingPalette::k_sandstone_light;
  QVector3D sandstone_dark = BuildingPalette::k_sandstone_dark;
  QVector3D screed{0.77F, 0.71F, 0.59F};
  QVector3D basalt{0.22F, 0.21F, 0.22F};
  QVector3D basalt_light{0.34F, 0.33F, 0.34F};
  QVector3D cedar = BuildingPalette::k_wood;
  QVector3D cedar_light = BuildingPalette::k_wood_light;
  QVector3D bronze = BuildingPalette::k_bronze;
  QVector3D gold = BuildingPalette::k_saffron;
  QVector3D indigo = BuildingPalette::k_indigo;
  QVector3D saffron = BuildingPalette::k_saffron;
  QVector3D soot{0.15F, 0.13F, 0.12F};
};

constexpr std::uint8_t k_temple_team_slot = 1;

constexpr float k_shrine_x = 0.47F;
constexpr float k_shrine_half_x = 0.77F;
constexpr float k_shrine_half_z = 0.92F;
constexpr float k_wall_batter = 0.052F;
// The ground he climbs is laid out from the same shrine.
static_assert((k_shrine_x - k_shrine_half_x) * k_temple_mesh_scale + 0.001F >
                  Game::Visuals::Town::PunicTempleLot::k_shrine_front &&
              (k_shrine_x - k_shrine_half_x) * k_temple_mesh_scale - 0.001F <
                  Game::Visuals::Town::PunicTempleLot::k_shrine_front);

auto wall_half_x_at(float t) -> float {
  return k_shrine_half_x - (k_wall_batter * t);
}

auto wall_half_z_at(float t) -> float {
  return k_shrine_half_z - (k_wall_batter * t);
}

// One of the pair of pillars that stood free before a Phoenician sanctuary.
// Each carries a bowl of pale fire in place of a capital's load.
void add_votive_pillar(BuildingArchetypeDesc& desc,
                       const CarthageTemplePalette& c,
                       float x,
                       float z,
                       float base_y,
                       float height) {
  constexpr float k_radius = 0.085F;
  const QVector3D foot(x, base_y, z);
  Battlement::add_battered_block(desc, foot, 0.135F, 0.135F, 0.10F, 0.03F, c.basalt);

  const float shaft_top = base_y + height - 0.17F;
  desc.add_cylinder(foot + QVector3D(0.0F, 0.10F, 0.0F),
                    QVector3D(x, shaft_top, z),
                    k_radius,
                    c.sandstone_light);
  {
    BuildingPartMaterial const metal(desc, k_building_material_metal);
    for (const float band_y : {base_y + 0.16F, shaft_top - 0.05F}) {
      desc.add_cylinder(QVector3D(x, band_y, z),
                        QVector3D(x, band_y + 0.035F, z),
                        k_radius + 0.008F,
                        c.bronze,
                        k_building_state_mask_intact);
    }
  }
  // A palm capital opens from the shaft to the slab the fire stands on.
  desc.add_tapered_box(QVector3D(x, shaft_top + 0.065F, z),
                       QVector3D(0.15F, 0.065F, 0.15F),
                       BuildingTaper{.bottom_x = 0.56F, .bottom_z = 0.56F},
                       c.sandstone_light,
                       k_building_state_mask_intact);
  desc.add_box(QVector3D(x, shaft_top + 0.15F, z),
               QVector3D(0.165F, 0.02F, 0.165F),
               c.sandstone,
               k_building_state_mask_intact);
}

void add_pylon_doorway(BuildingArchetypeDesc& desc,
                       const CarthageTemplePalette& c,
                       float podium_y,
                       float wall_h) {
  float const jamb_h = wall_h * 0.35F;

  desc.add_box(QVector3D(-0.282F, podium_y + jamb_h, 0.0F),
               QVector3D(0.030F, jamb_h + 0.024F, 0.372F),
               c.sandstone_light,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(-0.300F, podium_y + jamb_h, 0.0F),
               QVector3D(0.018F, jamb_h + 0.006F, 0.340F),
               c.sandstone_dark,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(-0.290F, podium_y + (jamb_h * 2.0F) + 0.048F, 0.0F),
               QVector3D(0.040F, 0.026F, 0.412F),
               c.basalt,
               k_building_state_mask_intact);
  desc.add_cylinder(QVector3D(-0.312F, podium_y + (jamb_h * 2.0F) + 0.086F, -0.392F),
                    QVector3D(-0.312F, podium_y + (jamb_h * 2.0F) + 0.086F, 0.392F),
                    0.026F,
                    c.sandstone_dark,
                    k_building_state_mask_intact);

  desc.add_box(QVector3D(-0.286F, podium_y + (jamb_h * 0.96F), 0.0F),
               QVector3D(0.026F, jamb_h * 0.96F, 0.300F),
               c.soot,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(-0.302F, podium_y + (jamb_h * 0.92F), 0.0F),
               QVector3D(0.024F, jamb_h * 0.92F, 0.272F),
               c.cedar,
               k_building_state_mask_intact);
  for (int stud = 0; stud < 4; ++stud) {
    float const stud_y =
        podium_y + (jamb_h * (0.28F + (0.44F * static_cast<float>(stud))));
    desc.add_box(QVector3D(-0.330F, stud_y, 0.0F),
                 QVector3D(0.008F, 0.016F, 0.252F),
                 c.bronze,
                 k_building_state_mask_intact);
  }
  for (float const leaf : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(-0.332F, podium_y + (jamb_h * 0.92F), leaf * 0.024F),
                 QVector3D(0.008F, jamb_h * 0.88F, 0.012F),
                 c.bronze,
                 k_building_state_mask_intact);
  }

  for (int step = 0; step < 2; ++step) {
    float const t = static_cast<float>(step);
    desc.add_box(QVector3D(-0.340F - (0.056F * t),
                           podium_y + 0.012F + (0.026F * (1.0F - t)),
                           0.0F),
                 QVector3D(0.056F, 0.014F, 0.340F + (0.024F * t)),
                 c.sandstone_light,
                 k_building_state_mask_intact);
  }
}

void add_carthage_temple_ruin(BuildingArchetypeDesc& desc,
                              const CarthageTemplePalette& c,
                              float podium_y,
                              float wall_h) {
  constexpr auto k_ruin = BuildingStateMask::Destroyed;
  float const wall_top = podium_y + wall_h;
  QVector3D const ash = (c.soot * 0.45F) + (c.sandstone * 0.55F);
  QVector3D const ash_dark = (c.soot * 0.70F) + (c.sandstone * 0.30F);

  constexpr std::array<float, 6> k_rise{0.14F, 0.05F, 0.20F, 0.08F, 0.16F, 0.03F};
  for (int i = 0; i < 9; ++i) {

    float const px = -0.26F + (0.16F * static_cast<float>(i));
    for (float const side : {-1.0F, 1.0F}) {
      float const rise =
          k_rise[static_cast<std::size_t>(i + (side > 0 ? 2 : 0)) % k_rise.size()];
      if (rise < 0.04F) {
        continue;
      }

      desc.add_box(QVector3D(px, wall_top + (rise * 0.5F), side * 0.86F),
                   QVector3D(0.062F, rise * 0.5F, 0.062F),
                   c.sandstone,
                   k_ruin);
    }
  }
  for (int i = 0; i < 7; ++i) {
    float const pz = -0.78F + (0.26F * static_cast<float>(i));
    float const rise = k_rise[static_cast<std::size_t>(i + 3) % k_rise.size()];
    if (rise < 0.04F) {
      continue;
    }
    desc.add_box(QVector3D(1.18F, wall_top + (rise * 0.5F), pz),
                 QVector3D(0.062F, rise * 0.5F, 0.088F),
                 c.sandstone,
                 k_ruin);
  }

  desc.add_box(QVector3D(0.47F, wall_top + 0.010F, 0.0F),
               QVector3D(0.70F, 0.010F, 0.84F),
               ash,
               k_ruin);

  struct Block {
    float x;
    float y;
    float z;
    float yaw;
    float roll;
    float sx;
    float sy;
    float sz;
    bool on_wall;
  };
  constexpr std::array<Block, 9> k_blocks{
      Block{0.30F, 0.0F, -0.28F, 31.0F, 8.0F, 0.17F, 0.070F, 0.13F, true},
      Block{0.78F, 0.0F, 0.34F, 69.0F, -7.0F, 0.14F, 0.085F, 0.12F, true},
      Block{1.02F, 0.0F, -0.44F, 12.0F, 13.0F, 0.12F, 0.055F, 0.15F, true},
      Block{0.44F, 0.0F, 0.52F, 84.0F, -5.0F, 0.15F, 0.065F, 0.11F, true},
      Block{-1.34F, 0.10F, 0.44F, 24.0F, 10.0F, 0.17F, 0.080F, 0.12F, false},
      Block{-0.48F, 0.09F, -1.22F, 57.0F, -9.0F, 0.14F, 0.068F, 0.14F, false},
      Block{0.58F, 0.10F, 1.28F, 16.0F, 15.0F, 0.19F, 0.072F, 0.11F, false},
      Block{1.46F, 0.09F, -0.62F, 78.0F, -12.0F, 0.13F, 0.060F, 0.13F, false},
      Block{-1.08F, 0.09F, -0.96F, 42.0F, 6.0F, 0.15F, 0.064F, 0.12F, false}};
  for (const auto& block : k_blocks) {
    desc.add_rotated_box(
        QVector3D(block.x,
                  block.y + (block.on_wall ? wall_top + block.sy + 0.010F : block.sy),
                  block.z),
        QVector3D(block.sx, block.sy, block.sz),
        QVector3D(block.roll, block.yaw, 0.0F),
        (block.yaw > 50.0F) ? ash_dark : c.sandstone_dark,
        k_ruin);
  }

  for (float const side : {-1.0F, 1.0F}) {
    float const yaw = side > 0.0F ? 0.35F : -0.62F;
    QVector3D const mid(-1.30F, 0.085F, side * 0.66F);
    QVector3D const axis(std::cos(yaw) * 0.42F, 0.0F, std::sin(yaw) * 0.42F);
    desc.add_cylinder(mid - axis, mid + axis, 0.079F, c.sandstone, k_ruin);
    desc.add_box(mid + axis + QVector3D(0.0F, 0.006F, 0.0F),
                 QVector3D(0.086F, 0.026F, 0.086F),
                 c.basalt,
                 k_ruin);
  }

  for (float const sx : {-0.90F, 0.30F, 1.10F}) {
    desc.add_box(QVector3D(sx, podium_y + 0.010F, -0.42F),
                 QVector3D(0.24F, 0.008F, 0.20F),
                 ash,
                 k_ruin);
  }
}

auto build_temple_desc_impl(BuildingState state) -> BuildingArchetypeDesc {
  CarthageTemplePalette const c;
  float height_multiplier = 1.0F;
  if (state == BuildingState::Damaged) {
    height_multiplier = 0.74F;
  } else if (state == BuildingState::Destroyed) {
    height_multiplier = 0.42F;
  }

  BuildingArchetypeDesc desc("carthage_temple");

  desc.add_box(
      QVector3D(0.0F, 0.055F, 0.0F), QVector3D(1.38F, 0.055F, 1.16F), c.basalt);
  desc.add_box(QVector3D(0.0F, 0.195F, 0.0F),
               QVector3D(1.33F, 0.085F, 1.11F),
               BuildingPalette::k_sandstone_shade);
  desc.add_box(
      QVector3D(0.0F, 0.345F, 0.0F), QVector3D(1.29F, 0.065F, 1.07F), c.sandstone);
  desc.add_box(
      QVector3D(0.0F, 0.428F, 0.0F), QVector3D(1.25F, 0.030F, 1.03F), c.sandstone);
  desc.add_box(QVector3D(0.0F, 0.464F, 0.0F),
               QVector3D(1.30F, 0.014F, 1.08F),
               c.sandstone_light);
  desc.add_box(QVector3D(0.0F, 0.482F, 0.0F),
               QVector3D(1.27F, 0.008F, 1.05F),
               c.sandstone_light);

  namespace Lot = Game::Visuals::Town::PunicTempleLot;
  float const podium_y = Lot::k_podium / k_temple_mesh_scale;

  for (int step = 0; step < 6; ++step) {
    float const step_index = static_cast<float>(step);

    float const top = 0.082F * (step_index + 1.0F);
    float const riser_top = top - 0.012F;
    desc.add_box(QVector3D(-1.700F + (0.078F * step_index), riser_top * 0.5F, 0.0F),
                 QVector3D(0.041F, riser_top * 0.5F, 0.66F),
                 c.sandstone,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(-1.700F + (0.078F * step_index), top - 0.006F, 0.0F),
                 QVector3D(0.043F, 0.006F, 0.665F),
                 c.sandstone_light,
                 k_building_state_mask_intact);
  }
  for (float const cheek : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(-1.50F, 0.24F, cheek * 0.715F),
                 QVector3D(0.25F, 0.24F, 0.055F),
                 BuildingPalette::k_sandstone_shade,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(-1.50F, 0.492F, cheek * 0.715F),
                 QVector3D(0.26F, 0.012F, 0.062F),
                 c.sandstone_light,
                 k_building_state_mask_intact);
  }

  constexpr float k_gorge = 0.30F;
  float const wall_h =
      ((Lot::k_roof / k_temple_mesh_scale) - podium_y - k_gorge) * height_multiplier;

  constexpr float k_dado = 0.17F;
  const auto wall = [&](float t0, float t1, const QVector3D& color) {
    desc.add_tapered_box(
        QVector3D(k_shrine_x, podium_y + wall_h * (t0 + t1) * 0.5F, 0.0F),
        QVector3D(wall_half_x_at(t0), wall_h * (t1 - t0) * 0.5F, wall_half_z_at(t0)),
        BuildingTaper{.top_x = wall_half_x_at(t1) / wall_half_x_at(t0),
                      .top_z = wall_half_z_at(t1) / wall_half_z_at(t0)},
        color);
  };
  wall(0.0F, k_dado, c.sandstone);
  wall(k_dado, 1.0F, c.sandstone_light);

  for (float const side : {-1.0F, 1.0F}) {
    desc.add_box(
        QVector3D(-0.565F,
                  podium_y + (wall_h * 0.5F),
                  side * Lot::k_side_wall_z / k_temple_mesh_scale),
        QVector3D(0.315F, wall_h * 0.5F, Lot::k_side_wall_half_z / k_temple_mesh_scale),
        c.sandstone);
    desc.add_box(QVector3D(-0.86F, podium_y + (wall_h * 0.5F), side * 0.80F),
                 QVector3D(0.026F, wall_h * 0.5F, 0.14F),
                 c.sandstone_light,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(-0.58F, podium_y + wall_h + 0.030F, side * 0.80F),
                 QVector3D(0.33F, 0.030F, 0.15F),
                 c.sandstone_light,
                 k_building_state_mask_intact);
  }

  desc.add_box(QVector3D(-0.58F, podium_y + (wall_h * 0.74F), 0.0F),
               QVector3D(0.30F, wall_h * 0.055F, 0.70F),
               c.cedar,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(-0.58F, podium_y + (wall_h * 0.83F), 0.0F),
               QVector3D(0.32F, wall_h * 0.040F, 0.72F),
               c.sandstone,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(-0.58F, podium_y + (wall_h * 0.90F), 0.0F),
               QVector3D(0.34F, wall_h * 0.030F, 0.74F),
               c.sandstone_light,
               k_building_state_mask_intact);

  desc.add_box(QVector3D(-0.895F, podium_y + (wall_h * 0.845F), 0.0F),
               QVector3D(0.014F, wall_h * 0.070F, 0.74F),
               c.basalt,
               k_building_state_mask_intact);
  for (float const side : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(-0.58F, podium_y + (wall_h * 0.86F), side * 0.752F),
                 QVector3D(0.34F, wall_h * 0.070F, 0.014F),
                 c.basalt,
                 k_building_state_mask_intact);
  }

  for (int rafter = 0; rafter < 5; ++rafter) {
    float const z = -0.56F + (0.28F * static_cast<float>(rafter));
    desc.add_box(QVector3D(-0.58F, podium_y + (wall_h * 0.70F), z),
                 QVector3D(0.284F, wall_h * 0.022F, 0.030F),
                 c.cedar_light,
                 k_building_state_mask_intact);
  }
  for (float const cz : {-0.34F, 0.34F}) {
    desc.add_box(QVector3D(-0.66F, podium_y + 0.030F, cz),
                 QVector3D(0.10F, 0.030F, 0.10F),
                 c.basalt);
    desc.add_cylinder(QVector3D(-0.66F, podium_y + 0.055F, cz),
                      QVector3D(-0.66F, podium_y + (wall_h * 0.60F), cz),
                      0.070F,
                      c.basalt_light);
    desc.add_cylinder(QVector3D(-0.66F, podium_y + (wall_h * 0.60F), cz),
                      QVector3D(-0.66F, podium_y + (wall_h * 0.64F), cz),
                      0.086F,
                      c.bronze,
                      k_building_state_mask_intact);
    desc.add_box(QVector3D(-0.66F, podium_y + (wall_h * 0.67F), cz),
                 QVector3D(0.098F, wall_h * 0.032F, 0.098F),
                 c.basalt,
                 k_building_state_mask_intact);
  }

  auto wrap_band = [&](float band_y,
                       float half_h,
                       float proud,
                       const QVector3D& color,
                       BuildingStateMask states) {
    float const t = (band_y - podium_y) / std::max(wall_h, 0.001F);
    float const half_x = wall_half_x_at(t);
    float const half_z = wall_half_z_at(t);
    for (float const side : {-1.0F, 1.0F}) {
      desc.add_box(QVector3D(k_shrine_x, band_y, side * (half_z + (proud * 0.5F))),
                   QVector3D(half_x + proud, half_h, (proud * 0.5F) + 0.004F),
                   color,
                   states);
    }
    desc.add_box(QVector3D(k_shrine_x + half_x + (proud * 0.5F), band_y, 0.0F),
                 QVector3D((proud * 0.5F) + 0.004F, half_h, half_z + proud),
                 color,
                 states);
  };

  float const register_y = podium_y + (wall_h * 0.845F);
  float const register_half_h = wall_h * 0.082F;
  wrap_band(register_y,
            register_half_h,
            0.026F,
            BuildingPalette::k_teal,
            BuildingStateMask::Normal);
  wrap_band(register_y - (register_half_h * 0.52F),
            wall_h * 0.020F,
            0.034F,
            c.gold,
            BuildingStateMask::Normal);
  for (float const edge : {-1.0F, 1.0F}) {
    wrap_band(register_y + (edge * (register_half_h + (wall_h * 0.024F))),
              wall_h * 0.024F,
              0.044F,
              c.sandstone_light,
              k_building_state_mask_intact);
  }

  add_pylon_doorway(desc, c, podium_y, wall_h);

  float const cornice_y = podium_y + wall_h;
  Battlement::add_cavetto_cornice(desc,
                                  QVector3D(k_shrine_x, cornice_y, 0.0F),
                                  wall_half_x_at(1.0F),
                                  wall_half_z_at(1.0F),
                                  k_gorge,
                                  0.16F,
                                  c.sandstone_light,
                                  c.sandstone_light,
                                  k_building_state_mask_intact);
  const float roof_y = cornice_y + k_gorge;
  desc.add_box(QVector3D(k_shrine_x, roof_y + 0.006F, 0.0F),
               QVector3D(k_shrine_half_x + 0.03F, 0.006F, k_shrine_half_z + 0.03F),
               c.screed,
               k_building_state_mask_intact);

  // The holy of holies stands up through the roof under a gorge of its own.
  constexpr float k_cella_x = 0.62F;
  constexpr float k_cella_half_x = 0.44F;
  constexpr float k_cella_half_z = 0.48F;
  constexpr float k_cella_rise = 0.22F;
  desc.add_box(QVector3D(k_cella_x, roof_y + k_cella_rise * 0.5F, 0.0F),
               QVector3D(k_cella_half_x, k_cella_rise * 0.5F, k_cella_half_z),
               c.sandstone_light,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(k_cella_x, roof_y + 0.05F, 0.0F),
               QVector3D(k_cella_half_x + 0.008F, 0.04F, k_cella_half_z + 0.008F),
               BuildingPalette::k_teal,
               BuildingStateMask::Normal);
  Battlement::add_cavetto_cornice(desc,
                                  QVector3D(k_cella_x, roof_y + k_cella_rise, 0.0F),
                                  k_cella_half_x,
                                  k_cella_half_z,
                                  0.13F,
                                  0.08F,
                                  c.sandstone_light,
                                  c.sandstone_light,
                                  k_building_state_mask_intact);
  const float crown_y = roof_y + k_cella_rise + 0.13F;

  float const pillar_height = 1.86F * height_multiplier;
  add_votive_pillar(desc, c, -1.16F, 0.62F, podium_y, pillar_height);
  add_votive_pillar(desc, c, -1.16F, -0.62F, podium_y, pillar_height);

  desc.add_box(QVector3D(-1.02F, podium_y + 0.024F, 0.0F),
               QVector3D(0.30F, 0.024F, 0.56F),
               c.sandstone_light,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(-1.02F, podium_y + 0.034F, 0.0F),
               QVector3D(0.19F, 0.010F, 0.32F),
               c.indigo,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(-1.02F, podium_y + 0.040F, 0.0F),
               QVector3D(0.09F, 0.010F, 0.15F),
               c.saffron,
               BuildingStateMask::Normal);

  desc.add_palette_box(QVector3D(-0.334F, podium_y + (wall_h * 0.74F), 0.0F),
                       QVector3D(0.014F, 0.042F, 0.30F),
                       k_temple_team_slot,
                       BuildingStateMask::Normal | BuildingStateMask::Damaged);

  desc.add_box(QVector3D(k_shrine_x + wall_half_x_at(0.735F) + 0.028F,
                         podium_y + (wall_h * 0.735F),
                         0.0F),
               QVector3D(0.016F, 0.020F, 0.30F),
               c.bronze,
               k_building_state_mask_intact);
  desc.add_palette_box(QVector3D(k_shrine_x + wall_half_x_at(0.575F) + 0.030F,
                                 podium_y + (wall_h * 0.575F),
                                 0.0F),
                       QVector3D(0.012F, wall_h * 0.145F, 0.255F),
                       k_temple_team_slot,
                       BuildingStateMask::Normal | BuildingStateMask::Damaged);
  desc.add_box(QVector3D(k_shrine_x + wall_half_x_at(0.428F) + 0.032F,
                         podium_y + (wall_h * 0.428F),
                         0.0F),
               QVector3D(0.012F, 0.014F, 0.255F),
               c.gold,
               BuildingStateMask::Normal);
  for (float const side : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(-0.58F, podium_y + (wall_h * 0.62F), side * 0.930F),
                 QVector3D(0.16F, 0.020F, 0.010F),
                 c.bronze,
                 k_building_state_mask_intact);
    desc.add_palette_box(QVector3D(-0.58F, podium_y + (wall_h * 0.44F), side * 0.936F),
                         QVector3D(0.13F, 0.17F, 0.010F),
                         k_temple_team_slot,
                         BuildingStateMask::Normal | BuildingStateMask::Damaged);
    desc.add_box(QVector3D(-0.58F, podium_y + (wall_h * 0.26F), side * 0.938F),
                 QVector3D(0.13F, 0.014F, 0.010F),
                 c.gold,
                 BuildingStateMask::Normal);
  }

  add_punic_tanit_relief(desc,
                         QVector3D(-0.356F, podium_y + (wall_h * 0.44F), 0.0F),
                         BuildingFacadePlane::ZY,
                         0.40F,
                         c.gold,
                         c.basalt,
                         k_building_state_mask_intact,
                         -1.0F);

  add_punic_horned_crown(
      desc, QVector3D(k_cella_x, crown_y, 0.0F), 0.66F, c.basalt, c.gold);

  if (state == BuildingState::Destroyed) {
    add_carthage_temple_ruin(desc, c, podium_y, wall_h);
  }

  add_ruin_dressing(desc,
                    RuinDressing{.extent = QVector3D(1.18F, 0.0F, 0.98F),
                                 .stone = c.sandstone,
                                 .stone_dark = c.basalt,
                                 .timber = c.basalt * 0.7F,
                                 .ground_y = 0.28F,
                                 .scale = 1.15F,
                                 .seed = 311});

  desc.scale_uniformly(k_temple_mesh_scale);

  {

    const Motif::Setter set(desc, state);
    int salt = 0;
    for (const float across : {-1.45F, -0.85F, 0.85F, 1.45F}) {
      Motif::add_punic_stele(
          desc, set.at(-3.05F, across, 1.2F), 2.7F, -1.0F, ++salt, true);
    }
    if (state == BuildingState::Normal) {
      for (const float side : {-1.0F, 1.0F}) {
        Motif::add_punic_incense_stand(
            desc,
            set.at(-1.16F * k_temple_mesh_scale, side * 0.62F * k_temple_mesh_scale),
            1.5F);
      }
    }
  }
  return desc;
}

} // namespace

auto build_temple_desc(BuildingState state) -> BuildingArchetypeDesc {
  return build_temple_desc_impl(state);
}

} // namespace Render::GL::Carthage
