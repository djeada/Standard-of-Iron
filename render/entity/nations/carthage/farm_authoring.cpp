#include "render/entity/nations/carthage/farm_authoring.h"

#include <QVector3D>

#include <array>
#include <cmath>
#include <string>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_state.h"
#include "render/entity/farm_meshes.h"
#include "render/entity/market_goods.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/frame/render_archetype.h"

namespace Render::GL::Carthage {

using namespace farm_detail;

namespace {

struct CarthageFarmPalette {
  QVector3D sandstone_light = BuildingPalette::k_sandstone_light;
  QVector3D sandstone = BuildingPalette::k_sandstone;
  QVector3D sandstone_shade = BuildingPalette::k_sandstone_shade;
  QVector3D sandstone_dark = BuildingPalette::k_sandstone_dark;
  QVector3D mudbrick = BuildingPalette::k_brick;
  QVector3D mudbrick_dark = BuildingPalette::k_brick_dark;
  QVector3D lime_wash = BuildingPalette::k_plaster;
  QVector3D basalt{0.24F, 0.23F, 0.22F};
  QVector3D palm_wood = BuildingPalette::k_wood;
  QVector3D palm_dark = BuildingPalette::k_wood_dark;
  QVector3D indigo = BuildingPalette::k_indigo;
  QVector3D oxblood = BuildingPalette::k_oxblood;
  QVector3D clay{0.63F, 0.40F, 0.24F};
  QVector3D grain{0.91F, 0.70F, 0.31F};
  QVector3D sack{0.72F, 0.62F, 0.44F};
  QVector3D straw{0.77F, 0.67F, 0.43F};
  QVector3D water{0.14F, 0.29F, 0.32F};
};

void add_mudbrick_boundary(BuildingArchetypeDesc& desc, const CarthageFarmPalette& c) {
  constexpr float k_wall_h = 0.075F;
  auto add_run = [&](const QVector3D& start, const QVector3D& end, int seed) {
    QVector3D const mid = (start + end) * 0.5F;
    QVector3D const span = end - start;
    QVector3D const half(span.x() != 0.0F ? std::abs(span.x()) * 0.5F : 0.032F,
                         k_wall_h * 0.5F,
                         span.z() != 0.0F ? std::abs(span.z()) * 0.5F : 0.032F);
    desc.add_box(mid + QVector3D(0.0F, k_wall_h * 0.5F, 0.0F),
                 half,
                 c.mudbrick,
                 BuildingStateMask::All);

    constexpr float k_coping_corner_setback = 0.040F;
    QVector3D const coping_half(
        span.x() != 0.0F ? std::max(half.x() - k_coping_corner_setback, 0.02F)
                         : half.x() + 0.004F,
        0.008F,
        span.z() != 0.0F ? std::max(half.z() - k_coping_corner_setback, 0.02F)
                         : half.z() + 0.004F);
    desc.add_box(mid + QVector3D(0.0F, k_wall_h + 0.008F, 0.0F),
                 coping_half,
                 c.lime_wash,
                 k_building_state_mask_intact);

    int const posts =
        static_cast<int>(std::max(std::abs(span.x()), std::abs(span.z())) / 0.31F);
    for (int i = 0; i <= posts; ++i) {
      float const t =
          posts > 0 ? static_cast<float>(i) / static_cast<float>(posts) : 0.5F;
      QVector3D const post = start + span * t;
      float const rise = 0.11F + (decay_hash(seed + i) - 0.5F) * 0.02F;
      desc.add_rotated_box(
          post + QVector3D(0.0F, rise * 0.5F, 0.0F),
          QVector3D(0.045F, rise * 0.5F, 0.045F),
          QVector3D(0.0F, (decay_hash(seed + i * 5) - 0.5F) * 4.0F, 0.0F),
          c.mudbrick_dark * (0.94F + decay_hash(seed + i * 7) * 0.10F),
          BuildingStateMask::All);
    }
  };

  add_run(QVector3D(-0.94F, 0.0F, -0.94F), QVector3D(0.94F, 0.0F, -0.94F), 13);
  add_run(QVector3D(-0.94F, 0.0F, -0.94F), QVector3D(-0.94F, 0.0F, 0.94F), 43);
  add_run(QVector3D(0.94F, 0.0F, -0.94F), QVector3D(0.94F, 0.0F, 0.18F), 73);
  add_run(QVector3D(0.94F, 0.0F, 0.44F), QVector3D(0.94F, 0.0F, 0.94F), 93);
  add_run(QVector3D(-0.94F, 0.0F, 0.94F), QVector3D(0.94F, 0.0F, 0.94F), 123);
}

void add_storehouse(BuildingArchetypeDesc& desc, const CarthageFarmPalette& c) {
  QVector3D const centre(0.50F, 0.0F, 0.68F);
  constexpr float k_half_x = 0.30F;
  constexpr float k_half_z = 0.20F;
  constexpr float k_wall_h = 0.32F;

  desc.add_box(centre + QVector3D(0.0F, 0.03F, 0.0F),
               QVector3D(k_half_x + 0.05F, 0.03F, k_half_z + 0.05F),
               c.sandstone_dark,
               BuildingStateMask::All);
  desc.add_box(centre + QVector3D(0.0F, 0.075F, 0.0F),
               QVector3D(k_half_x + 0.02F, 0.018F, k_half_z + 0.02F),
               c.sandstone,
               BuildingStateMask::All);

  desc.add_box(centre + QVector3D(0.0F, 0.09F + k_wall_h * 0.5F, 0.0F),
               QVector3D(k_half_x, k_wall_h * 0.5F, k_half_z),
               c.lime_wash,
               k_building_state_mask_intact);
  desc.add_box(centre + QVector3D(0.0F, 0.09F + 0.06F, 0.0F),
               QVector3D(k_half_x + 0.004F, 0.06F, k_half_z + 0.004F),
               c.mudbrick,
               k_building_state_mask_intact);
  desc.add_box(centre + QVector3D(0.0F, 0.09F + k_wall_h - 0.05F, 0.0F),
               QVector3D(k_half_x + 0.004F, 0.022F, k_half_z + 0.004F),
               BuildingPalette::k_teal,
               k_building_state_mask_intact);
  desc.add_box(centre + QVector3D(0.0F, 0.09F + k_wall_h - 0.095F, 0.0F),
               QVector3D(k_half_x + 0.003F, 0.012F, k_half_z + 0.003F),
               c.oxblood,
               k_building_state_mask_intact);
  desc.add_box(centre + QVector3D(0.0F, 0.09F + 0.08F, 0.0F),
               QVector3D(k_half_x * 0.9F, 0.08F, k_half_z * 0.9F),
               c.mudbrick_dark,
               BuildingStateMask::Destroyed);

  add_granary_front(
      desc, centre + QVector3D(0.0F, 0.093F, -k_half_z), c.palm_wood, c.palm_dark);

  float const roof_y = 0.09F + k_wall_h;
  desc.add_box(centre + QVector3D(0.0F, roof_y + 0.012F, 0.0F),
               QVector3D(k_half_x + 0.03F, 0.012F, k_half_z + 0.03F),
               c.palm_wood,
               k_building_state_mask_intact);
  for (int i = 0; i < 6; ++i) {
    float const x = centre.x() - k_half_x + 0.03F + static_cast<float>(i) * 0.108F;
    desc.add_cylinder(QVector3D(x, roof_y + 0.024F, centre.z() - k_half_z - 0.05F),
                      QVector3D(x, roof_y + 0.024F, centre.z() + k_half_z + 0.05F),
                      0.012F,
                      c.palm_dark,
                      k_building_state_mask_intact);
  }
  desc.add_box(centre + QVector3D(0.0F, roof_y + 0.045F, 0.0F),
               QVector3D(k_half_x + 0.03F, 0.014F, k_half_z + 0.03F),
               c.lime_wash,
               k_building_state_mask_intact);

  for (const float x : {-0.18F, 0.0F, 0.18F}) {
    desc.add_box(centre + QVector3D(x, roof_y + 0.063F, 0.0F),
                 QVector3D(0.016F, 0.009F, k_half_z + 0.04F),
                 c.palm_dark,
                 k_building_state_mask_intact);
  }

  const float eave_x_inner = k_half_x + 0.015F - 0.022F;
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_box(centre + QVector3D(side * (k_half_x + 0.015F), roof_y + 0.085F, 0.0F),
                 QVector3D(0.022F, 0.035F, k_half_z + 0.04F),
                 c.sandstone_light,
                 k_building_state_mask_intact);
    desc.add_box(centre + QVector3D(0.0F, roof_y + 0.085F, side * (k_half_z + 0.015F)),
                 QVector3D(eave_x_inner, 0.035F, 0.022F),
                 c.sandstone_light,
                 k_building_state_mask_intact);
  }

  desc.add_cylinder(centre + QVector3D(-k_half_x - 0.10F, 0.0F, 0.06F),
                    centre + QVector3D(-k_half_x + 0.03F, roof_y + 0.09F, 0.06F),
                    0.012F,
                    c.palm_wood,
                    k_building_state_mask_intact);
  desc.add_cylinder(centre + QVector3D(-k_half_x - 0.10F, 0.0F, -0.02F),
                    centre + QVector3D(-k_half_x + 0.03F, roof_y + 0.09F, -0.02F),
                    0.012F,
                    c.palm_wood,
                    k_building_state_mask_intact);
  for (int i = 1; i < 6; ++i) {
    float const t = static_cast<float>(i) / 6.0F;
    QVector3D const rung =
        centre + QVector3D(-k_half_x - 0.10F + 0.13F * t, (roof_y + 0.09F) * t, 0.02F);
    desc.add_cylinder(rung + QVector3D(0.0F, 0.0F, -0.04F),
                      rung + QVector3D(0.0F, 0.0F, 0.04F),
                      0.0045F,
                      c.palm_dark,
                      k_building_state_mask_intact);
  }

  for (int i = 0; i < 4; ++i) {
    const auto base =
        centre + QVector3D(0.342F, 0.06F, -0.13F + static_cast<float>(i) * 0.086F);
    add_market_amphora(desc,
                       base,
                       c.clay,
                       i % 2 == 0 ? c.indigo : c.oxblood,
                       i % 2 == 0 ? 0.58F : 0.47F,
                       true);
  }

  add_ruin_dressing(desc,
                    RuinDressing{.center = centre,
                                 .extent = QVector3D(k_half_x, 0.0F, k_half_z),
                                 .stone = c.sandstone,
                                 .stone_dark = c.sandstone_dark,
                                 .timber = c.palm_dark,
                                 .ground_y = 0.09F,
                                 .scale = 0.7F,
                                 .seed = 223,
                                 .collapsed_roof = false});
}

void add_threshing_floor(BuildingArchetypeDesc& desc, const CarthageFarmPalette& c) {
  QVector3D const centre(-0.52F, 0.0F, 0.70F);
  desc.add_cylinder(centre,
                    centre + QVector3D(0.0F, 0.035F, 0.0F),
                    0.24F,
                    c.sandstone_shade,
                    BuildingStateMask::All);
  desc.add_cylinder(centre + QVector3D(0.0F, 0.035F, 0.0F),
                    centre + QVector3D(0.0F, 0.045F, 0.0F),
                    0.215F,
                    c.sandstone,
                    k_building_state_mask_intact);
  for (int i = 0; i < 10; ++i) {
    float const angle = static_cast<float>(i) * 0.6283F;
    QVector3D const stone =
        centre + QVector3D(std::cos(angle) * 0.235F, 0.05F, std::sin(angle) * 0.235F);
    desc.add_box(
        stone, QVector3D(0.03F, 0.02F, 0.03F), c.basalt, BuildingStateMask::All);
  }
  // Lay grain across one side of the floor, leaving room for the rake.
  for (int i = 0; i < 3; ++i) {
    const auto middle = centre + QVector3D(i == 1 ? 0.095F : (i == 0 ? 0.016F : 0.055F),
                                           i == 2 ? 0.135F : 0.080F,
                                           0.0F);
    const QVector3D axis(
        0.016F * static_cast<float>(i - 1), 0.004F, i == 1 ? -0.122F : 0.144F);
    const FarmMesh::Sheaf bundle{middle - axis, middle + axis, 0.041F};
    bundle.add_to(desc, c.grain * (0.87F + static_cast<float>(i) * 0.09F), c.palm_dark);
  }
  BuildingPartMaterial const rake(desc, k_building_material_wood);
  desc.add_cylinder(centre + QVector3D(-0.09F, 0.057F, 0.155F),
                    centre + QVector3D(-0.09F, 0.074F, -0.095F),
                    0.008F,
                    c.palm_wood,
                    k_building_state_mask_intact);
  desc.add_box(centre + QVector3D(-0.09F, 0.074F, -0.095F),
               QVector3D(0.067F, 0.008F, 0.009F),
               c.palm_dark,
               k_building_state_mask_intact);
  for (int i = -2; i <= 2; ++i) {
    desc.add_box(
        centre + QVector3D(-0.09F + static_cast<float>(i) * 0.027F, 0.057F, -0.095F),
        QVector3D(0.004F, 0.013F, 0.004F),
        c.palm_wood,
        k_building_state_mask_intact);
  }
}

void add_well(BuildingArchetypeDesc& desc,
              const CarthageFarmPalette& c,
              const QVector3D& centre) {
  desc.add_cylinder(centre,
                    centre + QVector3D(0.0F, 0.13F, 0.0F),
                    0.11F,
                    c.sandstone_shade,
                    BuildingStateMask::All);
  constexpr int k_coping_stones = 12;
  for (int stone = 0; stone < k_coping_stones; ++stone) {
    float const angle =
        static_cast<float>(stone) * 6.2831853F / static_cast<float>(k_coping_stones);
    QVector3D const stone_center =
        centre + QVector3D(std::cos(angle) * 0.095F,
                           0.14F + (decay_hash(601 + stone) - 0.5F) * 0.006F,
                           std::sin(angle) * 0.095F);
    desc.add_rotated_box(stone_center,
                         QVector3D(0.034F, 0.014F, 0.025F),
                         QVector3D(0.0F, 90.0F - angle * 57.29578F, 0.0F),
                         stone % 3 == 0 ? c.sandstone_shade : c.sandstone,
                         k_building_state_mask_intact);
  }
  desc.add_cylinder(centre + QVector3D(0.0F, 0.11F, 0.0F),
                    centre + QVector3D(0.0F, 0.135F, 0.0F),
                    0.075F,
                    c.water,
                    BuildingStateMask::All);
  for (float const sx : {-1.0F, 1.0F}) {
    desc.add_cylinder(centre + QVector3D(sx * 0.10F, 0.10F, 0.0F),
                      centre + QVector3D(sx * 0.10F, 0.40F, 0.0F),
                      0.014F,
                      c.palm_wood,
                      k_building_state_mask_intact);
  }
  desc.add_cylinder(centre + QVector3D(-0.11F, 0.36F, 0.0F),
                    centre + QVector3D(0.11F, 0.36F, 0.0F),
                    0.02F,
                    c.palm_dark,
                    k_building_state_mask_intact);
  desc.add_cylinder(centre + QVector3D(-0.026F, 0.36F, 0.0F),
                    centre + QVector3D(0.026F, 0.36F, 0.0F),
                    0.024F,
                    c.straw,
                    k_building_state_mask_intact);
  const auto knot = centre + QVector3D(0, 0.249F, 0);
  desc.add_cylinder(centre + QVector3D(0.0F, 0.36F, 0.0F),
                    knot,
                    0.004F,
                    c.palm_dark,
                    k_building_state_mask_intact);
  for (const float side : {-1.0F, 1.0F}) {
    desc.add_cylinder(knot,
                      centre + QVector3D(0.028F * side, 0.206F, 0),
                      0.003F,
                      c.palm_dark,
                      k_building_state_mask_intact);
  }
  desc.add_cylinder(centre + QVector3D(0.0F, 0.16F, 0.0F),
                    centre + QVector3D(0.0F, 0.209F, 0.0F),
                    0.03F,
                    c.palm_wood,
                    k_building_state_mask_intact);
  for (const float y : {0.165F, 0.205F}) {
    desc.add_cylinder(centre + QVector3D(0, y, 0),
                      centre + QVector3D(0, y + 0.006F, 0),
                      0.032F,
                      c.palm_dark,
                      k_building_state_mask_intact);
  }
  desc.add_cylinder(centre + QVector3D(0.0F, 0.208F, 0.0F),
                    centre + QVector3D(0.0F, 0.212F, 0.0F),
                    0.025F,
                    c.water,
                    k_building_state_mask_intact);
}

void add_grain_sacks(BuildingArchetypeDesc& desc, const CarthageFarmPalette& c) {
  MarketGoodsPalette goods{};
  goods.rope = c.palm_dark;
  for (int i = 0; i < 5; ++i) {
    const bool back = i < 3;
    const auto base =
        QVector3D(-0.188F + 0.108F * static_cast<float>(i % 3) + (back ? 0.0F : 0.055F),
                  0,
                  back ? 0.80F : 0.705F);
    goods.burlap = c.sack * (0.90F + 0.18F * decay_hash(507 + i));
    add_market_sack(desc, base, 0.049F, back ? 0.155F : 0.132F, goods, c.grain, !back);
  }
}

auto build_farm_desc_impl(BuildingState state, int stage) -> BuildingArchetypeDesc {
  CarthageFarmPalette const c;
  BuildingArchetypeDesc desc("carthage_farm_stage_" + std::to_string(stage));

  constexpr QVector3D k_scarecrow(-0.62F, 0.03F, -0.62F);
  constexpr QVector3D k_well(0.62F, 0.0F, -0.62F);
  constexpr std::array<FarmFieldClearing, 2> k_clearings{
      {{k_scarecrow, 0.071F}, {k_well, 0.154F}}};
  FarmFieldPalette field_palette;
  field_palette.soil = QVector3D(0.43F, 0.35F, 0.24F);
  field_palette.soil_dark = QVector3D(0.31F, 0.25F, 0.17F);
  field_palette.soil_light = QVector3D(0.53F, 0.44F, 0.31F);
  add_farm_field(desc,
                 FarmFieldSpec{.center = QVector3D(-0.08F, 0.0F, -0.22F),
                               .half_x = 0.80F,
                               .half_z = 0.62F,
                               .ground_y = 0.0F,
                               .rows = 19,
                               .stalks_per_row = 33,
                               .seed = 19,
                               .rows_along_x = false,
                               .worker_clearings = true,
                               .clearings = k_clearings},
                 field_palette,
                 stage);

  add_mudbrick_boundary(desc, c);
  add_storehouse(desc, c);
  add_threshing_floor(desc, c);
  add_well(desc, c, k_well);
  add_grain_sacks(desc, c);
  add_farm_scarecrow(desc, k_scarecrow, c.palm_dark, BuildingPalette::k_teal, c.straw);

  add_scorch_patch(desc,
                   ScorchPatch{.center = QVector3D(-0.08F, 0.0F, -0.2F),
                               .radius = 0.55F,
                               .ground_y = 0.05F,
                               .count = 6,
                               .seed = 431});
  add_charred_beams(desc,
                    CharredBeams{.center = QVector3D(0.50F, 0.0F, 0.68F),
                                 .extent = QVector3D(0.30F, 0.0F, 0.20F),
                                 .timber = c.palm_dark * 0.5F,
                                 .ground_y = 0.10F,
                                 .length = 0.5F,
                                 .radius = 0.02F,
                                 .count = 4,
                                 .seed = 457});

  {

    const Motif::Setter set(desc, state);
    for (const float x : {0.19F, 0.81F}) {
      for (const float z : {0.47F, 0.89F}) {
        Motif::add_punic_horns(desc, set.at(x, z), 0.38F);
      }
    }
    Motif::add_punic_stele(desc, set.at(-0.86F, 0.86F, 0.2F), 0.38F, 1.0F, 9);
  }
  return desc;
}

} // namespace

auto build_farm_desc(BuildingState state, int stage) -> BuildingArchetypeDesc {
  return build_farm_desc_impl(state, stage);
}

} // namespace Render::GL::Carthage
