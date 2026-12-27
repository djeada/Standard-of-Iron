#include "render/entity/barracks_stock_authoring.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/visuals/town_layout.h"
#include "render/entity/building_decay.h"
#include "render/entity/market_goods.h"
#include "render/entity/pottery.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

namespace Yard = Game::Visuals::Town::StockYardLot;

constexpr float k_floor = 0.07F;
// The middle line of the wall round it.
constexpr float k_wall_half = 0.11F;
constexpr float k_rear_x = Yard::k_center_x - Yard::k_half_width + k_wall_half;
constexpr float k_side_z = Yard::k_half_depth - k_wall_half - 0.02F;
constexpr float k_open_x = Yard::k_center_x + Yard::k_half_width - 0.17F;
// Two low walls part the three bays.
constexpr float k_part_z = 0.66F;
constexpr float k_part_half = 0.085F;
constexpr float k_part_end = Yard::k_center_x + 0.02F;

constexpr float k_bay_x = (k_rear_x + k_wall_half + k_part_end) * 0.5F;
constexpr float k_bay_z = (k_part_z + k_part_half + k_side_z - k_wall_half) * 0.5F;
constexpr QVector3D k_wood_bay{k_bay_x, k_floor, Yard::k_center_z - k_bay_z};
constexpr QVector3D k_stone_bay{k_bay_x, k_floor, Yard::k_center_z};
constexpr QVector3D k_iron_bay{k_bay_x, k_floor, Yard::k_center_z + k_bay_z};
// What the soldiers eat stands by itself, in the corner beside the gate.
constexpr QVector3D k_food_corner{k_open_x - 0.62F, k_floor, Yard::k_center_z - 1.42F};
constexpr QVector3D k_jar_corner{k_open_x - 0.50F, k_floor, Yard::k_center_z + 1.50F};

constexpr QVector3D k_clay{0.66F, 0.38F, 0.25F};
constexpr QVector3D k_clay_dark{0.44F, 0.23F, 0.16F};

auto trunk() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("stock/trunk"), [] {
        constexpr std::array<ProfileRing, 6> rings{{
            {0, .90F},
            {.02F, .98F},
            {.34F, .95F},
            {.70F, 1},
            {.98F, .94F},
            {1, .87F},
        }};
        return turned_profile(rings, 11);
      });
  return mesh;
}

// A cut face, a little hollow between its heart and its bark.
auto cut_face() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("stock/cut-face"), [] {
        constexpr std::array<ProfileRing, 4> rings{
            {{0, 1}, {1, .96F}, {.7F, .5F}, {.9F, .1F}}};
        return turned_profile(rings, 11);
      });
  return mesh;
}

auto spoil() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("stock/spoil"), [] {
        constexpr std::array<ProfileRing, 7> rings{{
            {0, 1},
            {.20F, .95F},
            {.46F, .80F},
            {.70F, .57F},
            {.87F, .35F},
            {.97F, .16F},
            {1, .03F},
        }};
        return turned_profile(rings, 14);
      });
  return mesh;
}

auto lump() -> Mesh* {
  static auto* mesh =
      SharedGeometryCache::instance().get_or_build(geometry_key("stock/lump"), [] {
        constexpr std::array<ProfileRing, 4> rings{
            {{0, .62F}, {.28F, 1}, {.68F, .84F}, {1, .38F}}};
        return turned_profile(rings, 6);
      });
  return mesh;
}

void add_timber(BuildingArchetypeDesc& desc, int pieces) {
  constexpr float k_radius = 0.105F;
  constexpr float k_half = 0.50F;
  constexpr float k_pitch = 0.224F;
  constexpr float k_row = 0.184F;
  BuildingPartMaterial const wood(desc, k_building_material_wood);
  int laid = 0;
  for (int row = 0; row < 3; ++row) {
    const int count = 4 - row;
    for (int i = 0; i < count && laid < pieces; ++i, ++laid) {
      const float across =
          (static_cast<float>(i) - (static_cast<float>(count - 1) * 0.5F));
      const float radius = k_radius * (0.91F + (0.12F * decay_hash(laid + 3)));
      const float shift = 0.07F * (decay_hash(laid + 31) - 0.5F);
      const QVector3D middle =
          k_wood_bay + QVector3D(across * k_pitch,
                                 k_radius + (static_cast<float>(row) * k_row),
                                 shift);
      const QVector3D reach(0.0F, 0.0F, laid % 2 == 0 ? k_half : -k_half);
      desc.add_palette_axial_mesh(
          trunk, middle - reach, middle + reach, radius, k_stock_main_slot);
      for (const float end : {-1.0F, 1.0F}) {
        const QVector3D face = middle + (reach * end);
        desc.add_palette_axial_mesh(cut_face,
                                    face - (reach * (end * 0.02F)),
                                    face + (reach * (end * 0.012F)),
                                    radius * 0.84F,
                                    k_stock_second_slot);
      }
    }
  }
}

void add_blocks(BuildingArchetypeDesc& desc, int pieces) {
  constexpr float k_pitch = 0.262F;
  constexpr float k_course = 0.158F;
  constexpr QVector3D k_block{0.250F, 0.077F, 0.123F};
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  int laid = 0;
  for (int course = 0; course < 4; ++course) {
    const int count = 4 - course;
    for (int i = 0; i < count && laid < pieces; ++i, ++laid) {
      const float across =
          (static_cast<float>(i) - (static_cast<float>(count - 1) * 0.5F));
      desc.add_palette_rotated_box(
          k_stone_bay + QVector3D(0.05F * (decay_hash(laid + 7) - 0.5F),
                                  k_block.y() + (static_cast<float>(course) * k_course),
                                  across * k_pitch),
          k_block,
          {0.0F, 5.0F * (decay_hash(laid + 41) - 0.5F), 0.0F},
          laid % 3 == 1 ? k_stock_second_slot : k_stock_main_slot);
    }
  }
}

void add_ore(BuildingArchetypeDesc& desc, int pieces) {
  const float share =
      static_cast<float>(pieces) / static_cast<float>(stock_pieces(StockLoad::Iron));
  const float radius = 0.32F + (0.20F * share);
  const float height = 0.13F + (0.27F * share);
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  desc.add_palette_axial_mesh(spoil,
                              k_iron_bay,
                              k_iron_bay + QVector3D(0.0F, height, 0.0F),
                              radius,
                              k_stock_main_slot);
  const int lumps = 3 + pieces;
  for (int i = 0; i < lumps; ++i) {
    // They lie where they have rolled to, evenly round the heap.
    const float turn = (static_cast<float>(i) * 2.39996F) + 0.4F;
    const float down =
        std::sqrt((static_cast<float>(i) + 0.5F) / static_cast<float>(lumps));
    const float size = 0.075F + (0.045F * decay_hash(i + 57));
    const QVector3D foot =
        k_iron_bay +
        QVector3D(std::cos(turn) * radius * down * 0.92F,
                  std::max(0.0F, height * (1.0F - (down * down)) - (size * 0.5F)),
                  std::sin(turn) * radius * down * 0.92F);
    const QVector3D lean(std::cos(turn) * 0.35F, 1.0F, std::sin(turn) * 0.35F);
    desc.add_palette_axial_mesh(lump,
                                foot,
                                foot + (lean * (size * 1.25F)),
                                size,
                                i % 3 == 1 ? k_stock_second_slot : k_stock_main_slot);
  }
}

void add_sacks(BuildingArchetypeDesc& desc, int pieces) {
  constexpr float k_radius = 0.165F;
  constexpr float k_height = 0.35F;
  constexpr std::array<QVector3D, 6> k_places{{{-0.18F, 0.0F, -0.16F},
                                               {0.19F, 0.0F, -0.13F},
                                               {0.02F, 0.0F, 0.17F},
                                               {-0.36F, 0.0F, 0.16F},
                                               {0.39F, 0.0F, 0.18F},
                                               {0.02F, 0.72F, -0.02F}}};
  for (int i = 0; i < pieces; ++i) {
    const QVector3D& place = k_places.at(static_cast<std::size_t>(i));
    add_stock_sack(desc,
                   k_food_corner +
                       QVector3D(place.x(), place.y() * k_height, place.z()),
                   k_radius * (0.94F + (0.12F * decay_hash(i + 71))),
                   k_height * (0.92F + (0.16F * decay_hash(i + 83))),
                   k_stock_main_slot,
                   k_stock_second_slot);
  }
}

} // namespace

auto stock_load_name(StockLoad load, int pieces) -> std::string {
  constexpr std::array k_names{
      "stock_wood_", "stock_stone_", "stock_iron_", "stock_food_"};
  return k_names.at(static_cast<std::size_t>(load)) + std::to_string(pieces);
}

auto build_stock_load_desc(StockLoad load, int pieces) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(stock_load_name(load, pieces));
  switch (load) {
  case StockLoad::Wood:
    add_timber(desc, pieces);
    break;
  case StockLoad::Stone:
    add_blocks(desc, pieces);
    break;
  case StockLoad::Iron:
    add_ore(desc, pieces);
    break;
  case StockLoad::Food:
    add_sacks(desc, pieces);
    break;
  }
  return desc;
}

auto build_stock_yard_desc(const Dress::Style& style,
                           BuildingState state) -> BuildingArchetypeDesc {
  BuildingArchetypeDesc desc(std::string(style.punic() ? "carthage" : "roman") +
                             "_barracks_stock_yard");
  const bool intact = state == BuildingState::Normal;
  const bool standing = state != BuildingState::Destroyed;
  Dress::add_paving(desc,
                    style,
                    {.x0 = k_rear_x,
                     .x1 = k_open_x + 0.15F,
                     .z0 = Yard::k_center_z - k_side_z,
                     .z1 = Yard::k_center_z + k_side_z,
                     .foot = -0.12F,
                     .top = k_floor,
                     .across = 5,
                     .deep = 7,
                     .seed = 27});

  const auto wall =
      [&](int axis, float across, float from, float to, float half, float top) {
        const bool broken =
            !standing ||
            (!intact &&
             decay_hash(axis + (static_cast<int>(across * 9.0F) * 7)) < 0.4F);
        Dress::add_yard_wall(desc,
                             style,
                             {.axis = axis,
                              .across = across,
                              .from = from,
                              .to = to,
                              .top = broken ? top * 0.55F : top,
                              .half = half,
                              .broken = broken});
      };
  constexpr float k_wall_top = 0.62F;
  constexpr float k_part_top = 0.44F;
  wall(2,
       k_rear_x,
       Yard::k_center_z - k_side_z,
       Yard::k_center_z + k_side_z,
       k_wall_half,
       k_wall_top);
  for (const float side : {-1.0F, 1.0F}) {
    wall(0,
         Yard::k_center_z + (side * k_side_z),
         k_rear_x,
         k_open_x,
         k_wall_half,
         k_wall_top);
    const float part = Yard::k_center_z + (side * k_part_z);
    wall(0, part, k_rear_x, k_part_end, k_part_half, k_part_top);
    const auto pillar = [&](float x, float z, float half, float top) {
      Dress::add_pillar(desc,
                        style,
                        {.foot = {x, 0.0F, z},
                         .half = half,
                         .top = standing ? top : top * 0.6F,
                         .socle = half * 0.95F,
                         .crown = standing ? half * 0.80F : 0.0F,
                         .flare = half * 0.36F});
    };
    pillar(k_part_end, part, 0.115F, 0.46F);
    pillar(k_open_x, Yard::k_center_z + (side * k_side_z), 0.145F, 0.74F);
    pillar(k_rear_x, Yard::k_center_z + (side * k_side_z), 0.145F, 0.68F);
  }

  if (!standing) {
    return desc;
  }
  struct Jar {
    float x;
    float z;
    float radius;
    float height;
  };
  constexpr std::array k_jars{Jar{0.0F, 0.12F, 0.185F, 0.56F},
                              Jar{-0.42F, 0.17F, 0.165F, 0.48F},
                              Jar{0.10F, -0.30F, 0.150F, 0.44F}};
  for (const Jar& jar : k_jars) {
    const QVector3D foot = k_jar_corner + QVector3D(jar.x, 0.0F, jar.z);
    add_pottery(desc,
                VesselForm::StoreJar,
                foot,
                foot + QVector3D(0.0F, jar.height, 0.0F),
                jar.radius,
                k_clay,
                k_clay_dark,
                k_building_state_mask_intact);
  }
  return desc;
}

} // namespace Render::GL
