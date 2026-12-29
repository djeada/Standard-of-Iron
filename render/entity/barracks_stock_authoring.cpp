#include "render/entity/barracks_stock_authoring.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "game/visuals/town_layout.h"
#include "render/entity/building_decay.h"
#include "render/entity/market_goods.h"
#include "render/entity/pottery.h"
#include "render/entity/turned_profile.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

namespace Yard = Game::Visuals::Town::StockYardLot;

using Yard::k_floor;
using Yard::k_open_x;
using Yard::k_rear_x;
using Yard::k_side_z;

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
  BuildingPartMaterial const wood(desc, k_building_material_wood);
  for (int i = 0; i < pieces; ++i) {
    auto const& log = Yard::k_logs.at(static_cast<std::size_t>(i));
    const QVector3D middle(log.x, log.y, log.z);
    const QVector3D reach(0.0F, 0.0F, i % 2 == 0 ? log.half_z : -log.half_z);
    desc.add_palette_axial_mesh(
        trunk, middle - reach, middle + reach, log.half_x, k_stock_main_slot);
    for (const float end : {-1.0F, 1.0F}) {
      const QVector3D face = middle + (reach * end);
      desc.add_palette_axial_mesh(cut_face,
                                  face - (reach * (end * 0.02F)),
                                  face + (reach * (end * 0.012F)),
                                  log.half_x * 0.84F,
                                  k_stock_second_slot);
    }
  }
}

void add_blocks(BuildingArchetypeDesc& desc, int pieces) {
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  for (int i = 0; i < pieces; ++i) {
    auto const& block = Yard::k_stones.at(static_cast<std::size_t>(i));
    desc.add_palette_rotated_box(
        {block.x, block.y, block.z},
        {block.half_x, block.half_y, block.half_z},
        {0.0F, block.yaw, 0.0F},
        i % 3 == 1 ? k_stock_second_slot : k_stock_main_slot);
  }
}

void add_ore(BuildingArchetypeDesc& desc, int pieces) {
  auto const heap = Yard::ore_heap(pieces);
  const QVector3D base(heap.x, heap.base, heap.z);
  const float radius = heap.radius;
  const float height = heap.height;
  BuildingPartMaterial const stone(desc, k_building_material_stone);
  desc.add_palette_axial_mesh(spoil,
                              base,
                              base + QVector3D(0.0F, height, 0.0F),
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
        base +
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
  for (int i = 0; i < pieces; ++i) {
    auto const& sack = Yard::k_sacks.at(static_cast<std::size_t>(i));
    add_stock_sack(desc,
                   {sack.x, sack.base, sack.z},
                   sack.radius,
                   sack.height,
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
  Yard::for_each_boundary(wall, pillar);

  if (!standing) {
    return desc;
  }
  for (auto const& jar : Yard::k_jars) {
    const QVector3D foot(jar.x, jar.base, jar.z);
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
