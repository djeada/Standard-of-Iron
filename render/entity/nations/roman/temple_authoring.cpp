#include "render/entity/nations/roman/temple_authoring.h"

#include <QVector3D>

#include <array>
#include <cmath>
#include <cstdint>

#include "game/visuals/town_layout.h"
#include "render/entity/armoury.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_state.h"
#include "render/entity/classical_column.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/standard_pole.h"
#include "render/entity/temple_parts.h"
#include "render/entity/town_dress.h"
#include "render/frame/render_archetype.h"

namespace Render::GL::Roman {

using namespace temple_detail;

namespace {

constexpr float k_pi = 3.14159265F;
constexpr float k_rad_to_deg = 180.0F / k_pi;

struct RomanTemplePalette {
  QVector3D marble = BuildingPalette::k_marble;
  QVector3D marble_shade = BuildingPalette::k_marble_shade;
  QVector3D limestone = BuildingPalette::k_limestone;
  QVector3D limestone_dark = BuildingPalette::k_limestone_dark;
  QVector3D mortar{0.56F, 0.52F, 0.45F};
  QVector3D terracotta = BuildingPalette::k_terracotta;
  QVector3D terracotta_light = BuildingPalette::k_terracotta_light;
  QVector3D terracotta_dark = BuildingPalette::k_terracotta_dark;
  QVector3D cloth_red = BuildingPalette::k_blue_light;
  QVector3D gold = BuildingPalette::k_gold;
  QVector3D bronze = BuildingPalette::k_bronze;
  QVector3D blue_accent = BuildingPalette::k_blue_accent;
  QVector3D soot{0.16F, 0.14F, 0.12F};
  QVector3D flame{0.88F, 0.47F, 0.12F};
};

constexpr float k_shaft_radius = 0.072F;

// The masses the commander collides with are the ones drawn here.
namespace Lot = Game::Visuals::Town::RomanTempleLot;
constexpr float k_super_x = Lot::k_roof_x;
constexpr float k_pediment_half_z = Lot::k_roof_half_z;
constexpr float k_pediment_rise = Lot::k_roof_rise;
constexpr float k_roof_half_span_x = Lot::k_roof_half_x;
constexpr float k_roof_half_thick = 0.026F;
constexpr float k_roof_overhang = 0.030F;

// A smooth tapered shaft on a moulded foot. The abacus meets the underside
// of the architrave, and the broken columns retain their bases.
void add_column(BuildingArchetypeDesc& desc,
                const RomanTemplePalette& c,
                float x,
                float z,
                float base,
                float height) {
  constexpr auto intact = k_building_state_mask_intact;
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  auto const at = [&](float y) {
    return QVector3D(x, base + y, z);
  };
  desc.add_box(at(.024F), {Lot::k_column_half, .024F, Lot::k_column_half},
               c.marble_shade);
  desc.add_axial_mesh(Column::echinus, at(.132F), at(.048F), .103F, c.marble);
  float const neck = std::max(height - .16F, .17F);
  desc.add_axial_mesh(Column::shaft, at(.128F), at(neck), k_shaft_radius, c.marble);
  desc.add_axial_mesh(
      Column::echinus, at(neck - .008F), at(neck + .108F), .098F, c.marble, intact);
  desc.add_box(at(neck + .128F), {.112F, .020F, .112F}, c.marble_shade, intact);
  desc.add_box(at(neck + .161F), {.120F, .013F, .120F}, c.marble, intact);
}

void add_roof_field(BuildingArchetypeDesc& desc,
                    const RomanTemplePalette& c,
                    float eave_y) {
  BuildingPartMaterial const roof_material(desc, k_building_material_ceramic);
  add_gable_roof_x(
      [&](const QVector3D& center,
          const QVector3D& scale,
          const QVector3D& euler,
          const QVector3D& color) {
        desc.add_rotated_box(center, scale, euler, color, k_building_state_mask_intact);
      },
      k_super_x,
      0.0F,
      eave_y,
      k_roof_half_span_x,
      k_pediment_half_z,
      k_pediment_rise,
      k_roof_half_thick,
      c.terracotta_dark,
      k_roof_overhang);

  float const theta = std::atan2(k_pediment_rise, k_pediment_half_z);
  float const theta_deg = theta * k_rad_to_deg;
  float const slope_half_len = (std::sqrt((k_pediment_half_z * k_pediment_half_z) +
                                          (k_pediment_rise * k_pediment_rise)) *
                                0.5F) +
                               k_roof_overhang;
  float const pan_lift = (k_roof_half_thick + 0.009F) / std::cos(theta);
  float const cover_lift = (k_roof_half_thick + 0.024F) / std::cos(theta);

  constexpr int k_pans = 19;
  constexpr float k_pan_step = 0.1280F;
  float const pan_start = k_super_x - (k_pan_step * (k_pans - 1) * 0.5F);

  for (float const side : {-1.0F, 1.0F}) {
    float const centre_z = side * k_pediment_half_z * 0.5F;
    float const pan_y = eave_y + (k_pediment_rise * 0.5F) + pan_lift;
    float const cover_y = eave_y + (k_pediment_rise * 0.5F) + cover_lift;

    for (int pan = 0; pan < k_pans; ++pan) {
      float const px = pan_start + (k_pan_step * static_cast<float>(pan));
      desc.add_rotated_box(QVector3D(px, pan_y, centre_z),
                           QVector3D(0.058F, 0.009F, slope_half_len),
                           QVector3D(side * theta_deg, 0.0F, 0.0F),
                           weathered(c.terracotta, pan + 31, 0.045F),
                           k_building_state_mask_intact);
    }
    for (int cover = 0; cover <= k_pans; ++cover) {
      float const px = pan_start + (k_pan_step * (static_cast<float>(cover) - 0.5F));
      desc.add_rotated_box(QVector3D(px, cover_y, centre_z),
                           QVector3D(0.018F, 0.017F, slope_half_len),
                           QVector3D(side * theta_deg, 0.0F, 0.0F),
                           c.terracotta_light,
                           k_building_state_mask_intact);
    }

    for (int course = 1; course < 5; ++course) {
      float const t = static_cast<float>(course) / 5.0F;
      float const cz = side * k_pediment_half_z * t;
      float const cy = eave_y + (k_pediment_rise * (1.0F - t)) + pan_lift + 0.006F;
      desc.add_rotated_box(
          QVector3D(k_super_x, cy, cz),
          QVector3D(k_roof_half_span_x + k_roof_overhang, 0.010F, 0.014F),
          QVector3D(side * theta_deg, 0.0F, 0.0F),
          c.terracotta_dark,
          k_building_state_mask_intact);
    }

    float const eave_z = side * (k_pediment_half_z + 0.046F);
    desc.add_box(
        QVector3D(k_super_x, eave_y - 0.008F, side * (k_pediment_half_z + 0.024F)),
        QVector3D(k_roof_half_span_x + k_roof_overhang, 0.022F, 0.024F),
        c.terracotta_dark,
        k_building_state_mask_intact);
    for (int antefix = 0; antefix < 9; ++antefix) {
      float const px = k_super_x - 1.140F + (0.285F * static_cast<float>(antefix));
      desc.add_box(QVector3D(px, eave_y + 0.030F, eave_z),
                   QVector3D(0.038F, 0.044F, 0.014F),
                   c.terracotta_light,
                   k_building_state_mask_intact);
    }
  }

  float const ridge_y = eave_y + k_pediment_rise + 0.022F;
  desc.add_box(QVector3D(k_super_x, ridge_y, 0.0F),
               QVector3D(k_roof_half_span_x + k_roof_overhang, 0.024F, 0.046F),
               c.terracotta,
               k_building_state_mask_intact);
  for (int tile = 0; tile < k_pans; ++tile) {
    float const px = pan_start + (k_pan_step * static_cast<float>(tile));
    desc.add_cylinder(QVector3D(px - 0.052F, ridge_y + 0.030F, 0.0F),
                      QVector3D(px + 0.052F, ridge_y + 0.030F, 0.0F),
                      0.030F,
                      c.terracotta_light,
                      k_building_state_mask_intact);
  }
}

void add_entablature(BuildingArchetypeDesc& desc,
                     const RomanTemplePalette& c,
                     float base_y) {
  desc.add_box(QVector3D(k_super_x, base_y + 0.030F, 0.0F),
               QVector3D(1.215F, 0.030F, 0.835F),
               c.marble,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(k_super_x, base_y + 0.090F, 0.0F),
               QVector3D(1.228F, 0.030F, 0.848F),
               c.marble,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(k_super_x, base_y + 0.150F, 0.0F),
               QVector3D(1.241F, 0.030F, 0.861F),
               c.marble,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(k_super_x, base_y + 0.192F, 0.0F),
               QVector3D(1.248F, 0.012F, 0.868F),
               c.marble_shade,
               k_building_state_mask_intact);

  desc.add_box(QVector3D(k_super_x, base_y + 0.246F, 0.0F),
               QVector3D(1.254F, 0.042F, 0.874F),
               c.cloth_red,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(k_super_x, base_y + 0.298F, 0.0F),
               QVector3D(1.262F, 0.010F, 0.882F),
               c.marble,
               k_building_state_mask_intact);

  desc.add_box(QVector3D(k_super_x, base_y + 0.334F, 0.0F),
               QVector3D(1.256F, 0.026F, 0.876F),
               c.marble_shade,
               k_building_state_mask_intact);

  desc.add_box(QVector3D(k_super_x, base_y + 0.386F, 0.0F),
               QVector3D(1.290F, 0.026F, 0.910F),
               c.marble,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(k_super_x, base_y + 0.424F, 0.0F),
               QVector3D(1.305F, 0.012F, 0.925F),
               c.marble_shade,
               k_building_state_mask_intact);
}

void add_tympanum(BuildingArchetypeDesc& desc,
                  const RomanTemplePalette& c,
                  float pediment_y,
                  float face_x,
                  float face_dir,
                  const QVector3D& field) {
  // Cut the painted inset to the same slope as the two rakes.
  constexpr auto triangle = BuildingTaper{.top_z = 0.F};
  constexpr auto intact = k_building_state_mask_intact;
  desc.add_tapered_box({face_x, pediment_y + k_pediment_rise * .5F, 0},
                       {.034F, k_pediment_rise * .5F, k_pediment_half_z},
                       triangle,
                       c.marble,
                       intact);
  constexpr float inset = k_pediment_half_z - .17F;
  constexpr float half_rise = k_pediment_rise * inset / (2.F * k_pediment_half_z);
  desc.add_tapered_box({face_x + face_dir * .028F, pediment_y + .032F + half_rise, 0},
                       {.008F, half_rise, inset},
                       triangle,
                       field,
                       intact);

  float const rake_theta =
      std::atan2(k_pediment_rise, k_pediment_half_z) * k_rad_to_deg;
  float const rake_half_len = std::sqrt((k_pediment_half_z * k_pediment_half_z) +
                                        (k_pediment_rise * k_pediment_rise)) *
                              0.5F;
  for (float const side : {-1.0F, 1.0F}) {
    desc.add_rotated_box(QVector3D(face_x + (face_dir * 0.030F),
                                   pediment_y + (k_pediment_rise * 0.5F) + 0.020F,
                                   side * k_pediment_half_z * 0.5F),
                         QVector3D(0.032F, 0.038F, rake_half_len + 0.032F),
                         QVector3D(side * rake_theta, 0.0F, 0.0F),
                         c.marble,
                         k_building_state_mask_intact);
    desc.add_rotated_box(QVector3D(face_x + (face_dir * 0.046F),
                                   pediment_y + (k_pediment_rise * 0.5F) + 0.062F,
                                   side * k_pediment_half_z * 0.5F),
                         QVector3D(0.020F, 0.018F, rake_half_len + 0.038F),
                         QVector3D(side * rake_theta, 0.0F, 0.0F),
                         c.marble_shade,
                         k_building_state_mask_intact);
  }
  desc.add_box(QVector3D(face_x + (face_dir * 0.026F), pediment_y - 0.012F, 0.0F),
               QVector3D(0.028F, 0.024F, k_pediment_half_z + 0.024F),
               c.marble,
               k_building_state_mask_intact);
}

void add_cella(BuildingArchetypeDesc& desc,
               const RomanTemplePalette& c,
               float podium_y,
               float cella_h) {
  desc.add_box(QVector3D(Lot::k_cella_x, podium_y + (cella_h * 0.5F), 0.0F),
               QVector3D(Lot::k_cella_half_x, cella_h * 0.5F, 0.60F),
               c.marble_shade);
  desc.add_box(QVector3D(0.52F, podium_y + 0.030F, 0.0F),
               QVector3D(0.73F, 0.030F, 0.63F),
               c.marble,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(0.52F, podium_y + 0.066F, 0.0F),
               QVector3D(0.715F, 0.014F, 0.615F),
               c.marble_shade,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(0.52F, podium_y + cella_h + 0.024F, 0.0F),
               QVector3D(0.72F, 0.024F, 0.62F),
               c.marble,
               k_building_state_mask_intact);
  desc.add_box(QVector3D(0.52F, podium_y + cella_h + 0.060F, 0.0F),
               QVector3D(0.74F, 0.016F, 0.64F),
               c.marble_shade,
               k_building_state_mask_intact);

  for (int course = 1; course < 7; ++course) {
    float const course_y = podium_y + (cella_h * static_cast<float>(course) / 7.0F);
    for (float const side : {-1.0F, 1.0F}) {
      desc.add_box(QVector3D(0.52F, course_y, side * 0.605F),
                   QVector3D(0.68F, 0.007F, 0.006F),
                   c.mortar,
                   k_building_state_mask_intact);
    }
    desc.add_box(QVector3D(1.225F, course_y, 0.0F),
                 QVector3D(0.006F, 0.007F, 0.58F),
                 c.mortar,
                 k_building_state_mask_intact);
  }

  for (float const px : {-0.06F, 0.32F, 0.70F, 1.08F}) {
    for (float const side : {-1.0F, 1.0F}) {
      desc.add_box(QVector3D(px, podium_y + (cella_h * 0.5F), side * 0.615F),
                   QVector3D(0.046F, cella_h * 0.47F, 0.020F),
                   c.marble,
                   k_building_state_mask_intact);
      desc.add_box(QVector3D(px, podium_y + (cella_h * 0.965F), side * 0.624F),
                   QVector3D(0.060F, cella_h * 0.030F, 0.028F),
                   c.marble,
                   k_building_state_mask_intact);
      desc.add_box(QVector3D(px, podium_y + (cella_h * 0.055F), side * 0.624F),
                   QVector3D(0.060F, cella_h * 0.026F, 0.028F),
                   c.marble_shade,
                   k_building_state_mask_intact);
    }
  }
  for (float const pz : {-0.40F, 0.0F, 0.40F}) {
    desc.add_box(QVector3D(1.235F, podium_y + (cella_h * 0.5F), pz),
                 QVector3D(0.020F, cella_h * 0.47F, 0.046F),
                 c.marble,
                 k_building_state_mask_intact);
  }

  for (float const side : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(0.52F, podium_y + (cella_h * 0.895F), side * 0.612F),
                 QVector3D(0.665F, cella_h * 0.040F, 0.012F),
                 c.cloth_red,
                 BuildingStateMask::Normal);
  }
  desc.add_box(QVector3D(1.232F, podium_y + (cella_h * 0.895F), 0.0F),
               QVector3D(0.012F, cella_h * 0.040F, 0.565F),
               c.cloth_red,
               BuildingStateMask::Normal);
}

void add_roman_temple_ruin(BuildingArchetypeDesc& desc,
                           const RomanTemplePalette& c,
                           float podium_y,
                           float cella_h) {
  constexpr auto k_ruin = BuildingStateMask::Destroyed;

  struct Drum {
    float x;
    float z;
    float yaw;
    float len;
  };
  constexpr std::array<Drum, 6> k_drums{Drum{-0.86F, 0.42F, 18.0F, 0.30F},
                                        Drum{-0.34F, -0.58F, 74.0F, 0.24F},
                                        Drum{0.28F, 0.66F, 122.0F, 0.27F},
                                        Drum{0.94F, -0.30F, 41.0F, 0.22F},
                                        Drum{-1.28F, -0.70F, 96.0F, 0.26F},
                                        Drum{1.18F, 0.52F, 8.0F, 0.20F}};
  for (const auto& drum : k_drums) {
    float const rad = drum.yaw * k_pi / 180.0F;
    QVector3D const axis(std::cos(rad) * drum.len, 0.0F, std::sin(rad) * drum.len);
    QVector3D const mid(drum.x, podium_y + 0.074F, drum.z);
    desc.add_cylinder(mid - axis, mid + axis, 0.070F, c.marble_shade, k_ruin);
  }

  struct Block {
    float x;
    float y;
    float z;
    float yaw;
    float roll;
    float sx;
    float sy;
    float sz;
  };

  constexpr std::array<Block, 7> k_blocks{
      Block{-1.44F, 0.10F, 0.34F, 22.0F, 9.0F, 0.16F, 0.075F, 0.11F},
      Block{-0.62F, 0.09F, -1.16F, 58.0F, -6.0F, 0.13F, 0.065F, 0.13F},
      Block{0.44F, 0.10F, 1.22F, 12.0F, 14.0F, 0.18F, 0.070F, 0.10F},
      Block{1.42F, 0.09F, -0.86F, 81.0F, -11.0F, 0.14F, 0.060F, 0.12F},
      Block{0.10F, 0.09F, -0.34F, 34.0F, 7.0F, 0.15F, 0.070F, 0.12F},
      Block{-0.96F, 0.08F, 0.88F, 66.0F, -8.0F, 0.12F, 0.058F, 0.10F},
      Block{1.02F, 0.10F, 0.16F, 5.0F, 16.0F, 0.19F, 0.080F, 0.13F}};
  int block_index = 0;
  for (const auto& block : k_blocks) {
    bool const on_podium = block_index++ >= 4;
    desc.add_rotated_box(
        QVector3D(block.x, block.y + (on_podium ? podium_y : 0.0F), block.z),
        QVector3D(block.sx, block.sy, block.sz),
        QVector3D(block.roll, block.yaw, 0.0F),
        (block.yaw > 40.0F) ? c.limestone : c.marble_shade,
        k_ruin);
  }

  float const stub_top = podium_y + cella_h;
  constexpr std::array<float, 5> k_stub_z{-0.52F, -0.24F, 0.06F, 0.32F, 0.54F};
  for (std::size_t i = 0; i < k_stub_z.size(); ++i) {
    float const rise = 0.06F + (0.055F * static_cast<float>((i * 3) % 4));
    desc.add_box(QVector3D(1.20F, stub_top + (rise * 0.5F), k_stub_z[i]),
                 QVector3D(0.055F, rise * 0.5F, 0.11F),
                 c.marble_shade,
                 k_ruin);
  }
  for (float const side : {-1.0F, 1.0F}) {
    for (int i = 0; i < 4; ++i) {
      float const px = -0.02F + (0.36F * static_cast<float>(i));
      float const rise = 0.05F + (0.05F * static_cast<float>((i + 1) % 3));
      desc.add_box(QVector3D(px, stub_top + (rise * 0.5F), side * 0.58F),
                   QVector3D(0.13F, rise * 0.5F, 0.052F),
                   c.marble_shade,
                   k_ruin);
    }
  }

  QVector3D const ash = (c.soot * 0.45F) + (c.limestone * 0.55F);
  QVector3D const ash_dark = (c.soot * 0.72F) + (c.limestone * 0.28F);

  desc.add_box(QVector3D(0.52F, stub_top + 0.010F, 0.0F),
               QVector3D(0.62F, 0.010F, 0.52F),
               ash,
               k_ruin);
  struct Debris {
    float x;
    float z;
    float yaw;
    float sx;
    float sy;
    float sz;
  };
  constexpr std::array<Debris, 5> k_debris{
      Debris{0.24F, -0.22F, 27.0F, 0.15F, 0.055F, 0.12F},
      Debris{0.72F, 0.28F, 63.0F, 0.13F, 0.070F, 0.11F},
      Debris{1.00F, -0.30F, 14.0F, 0.11F, 0.048F, 0.14F},
      Debris{0.36F, 0.34F, 88.0F, 0.14F, 0.062F, 0.10F},
      Debris{0.86F, 0.02F, 45.0F, 0.10F, 0.052F, 0.12F}};
  for (const auto& piece : k_debris) {
    desc.add_rotated_box(QVector3D(piece.x, stub_top + piece.sy + 0.010F, piece.z),
                         QVector3D(piece.sx, piece.sy, piece.sz),
                         QVector3D(0.0F, piece.yaw, 0.0F),
                         (piece.yaw > 50.0F) ? ash_dark : c.marble_shade,
                         k_ruin);
  }

  constexpr std::array<Debris, 6> k_roof_shards{
      Debris{-0.94F, 0.62F, 34.0F, 0.14F, 0.016F, 0.10F},
      Debris{-0.28F, -0.86F, 71.0F, 0.12F, 0.016F, 0.12F},
      Debris{0.62F, 0.94F, 19.0F, 0.15F, 0.016F, 0.09F},
      Debris{1.24F, -0.42F, 55.0F, 0.11F, 0.016F, 0.11F},
      Debris{-1.36F, -0.24F, 8.0F, 0.13F, 0.016F, 0.10F},
      Debris{0.16F, 1.08F, 88.0F, 0.10F, 0.016F, 0.12F}};
  for (const auto& shard : k_roof_shards) {
    desc.add_rotated_box(QVector3D(shard.x, shard.sy + 0.006F, shard.z),
                         QVector3D(shard.sx, shard.sy, shard.sz),
                         QVector3D(0.0F, shard.yaw, 0.0F),
                         (shard.yaw > 50.0F) ? c.terracotta_dark : c.terracotta,
                         k_ruin);
  }

  for (float const sx : {-1.10F, -0.20F, 0.86F}) {
    desc.add_box(QVector3D(sx, podium_y + 0.010F, 0.30F),
                 QVector3D(0.26F, 0.008F, 0.22F),
                 ash,
                 k_ruin);
  }
}

auto build_temple_desc_impl(BuildingState state) -> BuildingArchetypeDesc {
  RomanTemplePalette const c;
  float const height_multiplier = TempleParts::height_scale(state);
  BuildingArchetypeDesc desc("roman_temple");

  constexpr float podium_y = Lot::k_podium;
  TempleParts::podium(desc,
                      podium_y,
                      .99F,
                      c.limestone_dark,
                      c.limestone,
                      c.limestone,
                      c.marble_shade,
                      c.marble);

  for (int course = 0; course < 4; ++course) {
    float const course_y = 0.110F + (0.048F * static_cast<float>(course));
    for (float const side : {-1.0F, 1.0F}) {
      desc.add_box(QVector3D(0.0F, course_y, side * 1.035F),
                   QVector3D(1.29F, 0.006F, 0.006F),
                   c.mortar,
                   k_building_state_mask_intact);
    }
    for (float const face : {-1.315F, 1.315F}) {
      desc.add_box(QVector3D(face, course_y, 0.0F),
                   QVector3D(0.006F, 0.006F, 1.03F),
                   c.mortar,
                   k_building_state_mask_intact);
    }
  }
  for (float const joint_x : {-0.90F, -0.30F, 0.30F, 0.90F}) {
    desc.add_box(QVector3D(joint_x, 0.170F, 0.0F),
                 QVector3D(0.007F, 0.052F, 1.035F),
                 c.mortar,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(joint_x, 0.290F, 0.0F),
                 QVector3D(0.007F, 0.046F, 1.035F),
                 c.mortar,
                 k_building_state_mask_intact);
  }
  for (float const joint_z : {-0.62F, 0.0F, 0.62F}) {
    for (float const face : {-1.315F, 1.315F}) {
      desc.add_box(QVector3D(face, 0.170F, joint_z),
                   QVector3D(0.006F, 0.052F, 0.007F),
                   c.mortar,
                   k_building_state_mask_intact);
    }
  }

  namespace Stair = Game::Visuals::Town::TempleStair;
  static_assert(k_temple_mesh_scale == Stair::k_mesh_scale);
  for (int step = 0; step < Stair::k_count; ++step) {
    float const step_index = static_cast<float>(step);

    float const top = Stair::k_rise * (step_index + 1.0F);
    float const x = Stair::k_first + (Stair::k_run * step_index);
    float const riser_top = top - 0.012F;
    desc.add_box(QVector3D(x, riser_top * 0.5F, 0.0F),
                 QVector3D(0.041F, riser_top * 0.5F, 0.80F),
                 (step % 2 == 0) ? c.marble_shade : c.limestone,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(x, top - 0.006F, 0.0F),
                 QVector3D(Stair::k_nosing, 0.006F, Stair::k_roman_half),
                 c.marble,
                 k_building_state_mask_intact);
  }
  for (float const cheek : {-1.0F, 1.0F}) {
    desc.add_box(QVector3D(-1.50F, 0.24F, cheek * 0.855F),
                 QVector3D(0.26F, 0.24F, 0.055F),
                 c.limestone,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(-1.50F, 0.492F, cheek * 0.855F),
                 QVector3D(0.27F, 0.014F, 0.062F),
                 c.marble,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(-1.50F, 0.052F, cheek * 0.862F),
                 QVector3D(0.27F, 0.052F, 0.062F),
                 c.limestone_dark,
                 k_building_state_mask_intact);
    desc.add_box(QVector3D(-1.50F, 0.320F, cheek * 0.868F),
                 QVector3D(0.26F, 0.010F, 0.010F),
                 c.mortar,
                 k_building_state_mask_intact);
  }

  float const column_height = Lot::k_column_height * height_multiplier;
  bool const ruined = state == BuildingState::Destroyed;

  int column_index = 0;
  auto snapped_height = [&](int index) {
    if (!ruined) {
      return column_height;
    }
    constexpr std::array<float, 7> k_breaks{
        1.24F, 0.46F, 0.88F, 0.31F, 1.05F, 0.62F, 0.78F};
    return column_height * k_breaks[static_cast<std::size_t>(index) % k_breaks.size()];
  };

  for (float const cz : Lot::k_porch_z) {
    for (float const cx : Lot::k_porch_x) {
      add_column(desc, c, cx, cz, podium_y, snapped_height(column_index++));
    }
  }
  for (float const cx : {-0.02F, 0.52F, 1.06F}) {
    for (float const cz : {-0.76F, 0.76F}) {
      add_column(desc, c, cx, cz, podium_y, snapped_height(column_index++));
    }
  }

  float const cella_h = 1.12F * height_multiplier;
  add_cella(desc, c, podium_y, cella_h);
  TempleParts::doorway(desc,
                       podium_y,
                       {.face = -.204F,
                        .width = .54F,
                        .height = cella_h * .72F,
                        .stone = c.marble,
                        .shadow = c.soot,
                        .leaf = c.bronze,
                        .strap = c.gold,
                        .material = k_building_material_metal});

  float const entablature_y = podium_y + column_height + 0.014F;
  add_entablature(desc, c, entablature_y);

  float const pediment_y = entablature_y + 0.436F;

  add_tympanum(desc, c, pediment_y, -1.235F, -1.0F, c.cloth_red);
  add_tympanum(desc, c, pediment_y, 1.275F, 1.0F, c.blue_accent);

  add_roof_field(desc, c, pediment_y);

  // The owner's cloths hang from two poles before the steps and between the pilasters.
  for (float side : {-1.F, 1.F}) {
    constexpr auto intact = k_building_state_mask_intact;
    constexpr float k_pole_x = Lot::k_pole_x;
    constexpr float k_pole = 0.024F;
    const float across = side * Lot::k_pole_z;
    const float head = podium_y + (.76F * height_multiplier);
    {
      BuildingPartMaterial const wood(desc, k_building_material_wood);
      desc.add_axial_mesh(BarracksFlagRenderer::standard_pole,
                          {k_pole_x, podium_y, across},
                          {k_pole_x, head, across},
                          k_pole,
                          Dress::roman_style().timber,
                          intact);
    }
    {
      BuildingPartMaterial const metal(desc, k_building_material_metal);
      desc.add_axial_mesh(BarracksFlagRenderer::standard_head,
                          {k_pole_x, head - k_pole, across},
                          {k_pole_x, head + (k_pole * 5.0F), across},
                          k_pole * 1.6F,
                          c.gold,
                          intact);
    }
    Armoury::add_banner(desc,
                        Dress::roman_style(),
                        {.at = across,
                         .half = .125F,
                         .top = head - .05F,
                         .length = .42F * height_multiplier,
                         .face = k_pole_x - (k_pole * 0.8F),
                         .out = -1.F,
                         .axis = 0},
                        intact);
    Armoury::add_banner(desc,
                        Dress::roman_style(),
                        {.at = .52F,
                         .half = .13F,
                         .top = podium_y + (cella_h * .84F),
                         .length = cella_h * .42F,
                         .face = side * .605F,
                         .out = side},
                        intact);
  }

  // The eagle of Jupiter fills the gable and nothing stands above the roof.
  Detail::add_eagle_silhouette(
      desc,
      QVector3D(-1.272F, pediment_y + (k_pediment_rise * 0.30F), 0.0F),
      BuildingFacadePlane::ZY,
      0.56F,
      0.016F,
      c.gold,
      k_building_state_mask_intact,
      -1.0F);

  if (ruined) {
    add_roman_temple_ruin(desc, c, podium_y, cella_h);
  }

  add_ruin_dressing(desc,
                    RuinDressing{.extent = QVector3D(1.18F, 0.0F, 0.92F),
                                 .stone = c.limestone,
                                 .stone_dark = c.limestone_dark,
                                 .timber = c.limestone_dark * 0.5F,
                                 .ground_y = 0.29F,
                                 .scale = 1.15F,
                                 .seed = 269});

  desc.scale_uniformly(k_temple_mesh_scale);

  {
    const Motif::Setter set(desc, state);
    for (const float side : {-1.0F, 1.0F}) {
      Motif::add_roman_tripod_fire(desc, set.at(-3.0F, side * 1.25F, 1.2F), 1.7F);
      if (!ruined) {
        Motif::add_roman_tripod_fire(desc, set.at(-1.66F, side * 1.2F, 1.2F), 1.3F);
      }
    }
  }
  return desc;
}

} // namespace

auto build_temple_desc(BuildingState state) -> BuildingArchetypeDesc {
  return build_temple_desc_impl(state);
}

} // namespace Render::GL::Roman
