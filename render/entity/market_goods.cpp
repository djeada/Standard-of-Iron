#include "render/entity/market_goods.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <vector>

#include "render/entity/building_outlines.h"
#include "render/entity/pottery.h"
#include "render/entity/turned_profile.h"
#include "render/geom/primitives.h"
#include "render/geom/shared_geometry_cache.h"
#include "render/geom/transforms.h"

namespace Render::GL {
namespace {

constexpr float k_tau = 2.0F * std::numbers::pi_v<float>;

const QVector3D k_up{0.0F, 1.0F, 0.0F};

auto intact_goods() -> BuildingStateMask {
  return BuildingStateMask::Normal;
}

// Keep the small wares cheap even when repeated across an entire stall. Only
// the dimensions and colours vary per instance, never the source geometry.
template <std::size_t N>
auto goods_mesh(std::uint64_t key,
                const std::array<ProfileRing, N>& rings,
                unsigned sides) -> Mesh* {
  return SharedGeometryCache::instance().get_or_build(
      key, [&] { return turned_profile(rings, sides); });
}

auto fruit_mesh() -> Mesh* {
  // Rounded shoulders roll in towards the stem.
  constexpr std::array<ProfileRing, 5> rings{
      {{0.F, .36F}, {.20F, .81F}, {.55F, 1.F}, {.88F, .81F}, {1.F, .38F}}};
  static auto* mesh = goods_mesh(geometry_key("market/fruit"), rings, 7);
  return mesh;
}

auto basket_mesh() -> Mesh* {
  // Shallow steps separate the courses of reeds on the flaring wall.
  constexpr std::array<ProfileRing, 9> rings{{{0.F, .72F},
                                              {.12F, .82F},
                                              {.31F, .88F},
                                              {.36F, .85F},
                                              {.49F, .92F},
                                              {.65F, .96F},
                                              {.70F, .93F},
                                              {.84F, .99F},
                                              {1.F, 1.F}}};
  static auto* mesh = goods_mesh(geometry_key("market/basket"), rings, 10);
  return mesh;
}

auto binding_mesh() -> Mesh* {
  constexpr std::array<ProfileRing, 6> rings{{{0.F, .88F},
                                              {.22F, .97F},
                                              {.60F, 1.F},
                                              {1.F, .95F},
                                              {.97F, .86F},
                                              {.42F, .79F}}};
  static auto* mesh = goods_mesh(geometry_key("market/binding"), rings, 10);
  return mesh;
}

auto open_sack_mesh() -> Mesh* {
  // A soft belly below the folded cuff, with the mouth turned back inside.
  constexpr std::array<ProfileRing, 10> rings{{{0.F, .71F},
                                               {.08F, .93F},
                                               {.28F, 1.F},
                                               {.60F, .93F},
                                               {.81F, .87F},
                                               {.84F, .98F},
                                               {.94F, 1.F},
                                               {1.F, .94F},
                                               {.99F, .84F},
                                               {.83F, .81F}}};
  static auto* mesh = goods_mesh(geometry_key("market/sack/open"), rings, 10);
  return mesh;
}

auto tied_sack_mesh() -> Mesh* {
  constexpr std::array<ProfileRing, 7> rings{{{0.F, .71F},
                                              {.07F, .94F},
                                              {.23F, 1.F},
                                              {.60F, .93F},
                                              {.78F, .82F},
                                              {.95F, .31F},
                                              {1.F, .22F}}};
  static auto* mesh = goods_mesh(geometry_key("market/sack/tied"), rings, 10);
  return mesh;
}

auto grain_mesh() -> Mesh* {
  constexpr std::array<ProfileRing, 4> rings{
      {{0.F, 1.F}, {.38F, .83F}, {.87F, .38F}, {1.F, .14F}}};
  static auto* mesh = goods_mesh(geometry_key("market/grain"), rings, 10);
  return mesh;
}

} // namespace

void add_market_fruit(BuildingArchetypeDesc& desc,
                      const QVector3D& centre,
                      float radius,
                      const QVector3D& colour) {
  desc.add_axial_mesh(fruit_mesh,
                      centre - k_up * (radius * 0.90F),
                      centre + k_up * (radius * 0.95F),
                      radius,
                      colour,
                      intact_goods());
}

void add_market_amphora(BuildingArchetypeDesc& desc,
                        const QVector3D& base,
                        const QVector3D& clay,
                        const QVector3D& band,
                        float scale,
                        bool slender) {
  add_pottery(desc,
              slender ? VesselForm::Punic : VesselForm::Italic,
              base,
              base + k_up * ((slender ? .276F : .298F) * scale),
              (slender ? .057F : .063F) * scale,
              clay,
              band,
              intact_goods());
}

void add_market_basket(BuildingArchetypeDesc& desc,
                       const QVector3D& base,
                       float radius,
                       const MarketGoodsPalette& palette,
                       const QVector3D& goods_a,
                       const QVector3D& goods_b) {
  const float h = radius * 0.85F;
  const BuildingStateMask mask = intact_goods();
  {
    BuildingPartMaterial wicker(desc, k_building_material_wood);
    desc.add_axial_mesh(basket_mesh,
                        base,
                        base + k_up * (h * 0.90F),
                        radius * 0.96F,
                        palette.wicker,
                        mask);
    desc.add_axial_mesh(binding_mesh,
                        base + k_up * (h * 0.06F),
                        base + k_up * (h * 0.21F),
                        radius * 0.85F,
                        palette.wicker_dark,
                        mask);
    desc.add_axial_mesh(binding_mesh,
                        base + k_up * (h * 0.82F),
                        base + k_up * (h * 1.05F),
                        radius * 1.05F,
                        palette.wicker_dark,
                        mask);
  }

  // Seat five pieces inside the rim with one resting on their shoulders.
  BuildingPartMaterial produce(desc, k_building_material_leather);
  const float bed = h * 0.91F;
  const float fruit = radius * 0.28F;
  const float seed_angle = (base.x() * 7.3F + base.z() * 3.1F);
  for (int i = 0; i < 5; ++i) {
    const float angle = seed_angle + static_cast<float>(i) * (k_tau / 5.0F);
    const float size = fruit * (1.0F + 0.06F * std::sin(angle * 3.0F));
    const QVector3D centre = base + QVector3D(std::cos(angle) * radius * 0.49F,
                                              bed + size * 0.88F,
                                              std::sin(angle) * radius * 0.49F);
    const QVector3D colour = ((i % 2) == 0 ? goods_a : goods_b) *
                             (0.92F + 0.04F * static_cast<float>(i % 3));
    add_market_fruit(desc, centre, size, colour);
  }
  add_market_fruit(desc, base + k_up * (bed + fruit * 1.81F), fruit, goods_b);
}

void add_market_sack(BuildingArchetypeDesc& desc,
                     const QVector3D& base,
                     float radius,
                     float height,
                     const MarketGoodsPalette& palette,
                     const QVector3D& content,
                     bool open,
                     BuildingStateMask mask) {
  BuildingPartMaterial cloth(desc, k_building_material_cloth);
  const auto at = [&](float t) {
    return base + k_up * (height * t);
  };
  if (open) {
    desc.add_axial_mesh(open_sack_mesh, base, at(0.80F), radius, palette.burlap, mask);
    BuildingPartMaterial goods(desc, k_building_material_leather);
    desc.add_axial_mesh(grain_mesh,
                        at(0.70F),
                        at(0.78F) + k_up * (radius * 0.53F),
                        radius * 0.87F,
                        content,
                        mask);
    return;
  }

  // Let the spare cloth above the tie flop to one side. The loaded part
  // stays level so the broad foot sits flat even on the short counter sacks.
  desc.add_axial_mesh(tied_sack_mesh, base, at(0.92F), radius, palette.burlap, mask);
  desc.add_axial_mesh(binding_mesh,
                      at(0.90F),
                      at(1.09F) + QVector3D(radius * 0.16F, 0.F, radius * 0.08F),
                      radius * 0.34F,
                      palette.burlap * 0.87F,
                      mask);
  desc.add_cylinder(at(0.88F), at(0.94F), radius * 0.35F, palette.rope * 0.78F, mask);
}

void add_stock_sack(BuildingArchetypeDesc& desc,
                    const QVector3D& base,
                    float radius,
                    float height,
                    std::uint8_t cloth_slot,
                    std::uint8_t rope_slot) {
  BuildingPartMaterial const cloth(desc, k_building_material_cloth);
  const auto at = [&](float t) {
    return base + k_up * (height * t);
  };
  desc.add_palette_axial_mesh(tied_sack_mesh, base, at(0.92F), radius, cloth_slot);
  desc.add_palette_axial_mesh(binding_mesh,
                              at(0.90F),
                              at(1.09F) +
                                  QVector3D(radius * 0.16F, 0.F, radius * 0.08F),
                              radius * 0.34F,
                              cloth_slot);
  desc.add_palette_cylinder(at(0.88F), at(0.94F), radius * 0.35F, rope_slot);
}

void add_market_crate(BuildingArchetypeDesc& desc,
                      const QVector3D& center,
                      const QVector3D& half,
                      const MarketGoodsPalette& palette,
                      bool lidded) {
  BuildingPartMaterial wood(desc, k_building_material_wood);
  const BuildingStateMask mask = BuildingStateMask::Normal | BuildingStateMask::Damaged;
  constexpr float k_proud = 0.006F;
  constexpr float k_post = 0.022F;
  desc.add_box(center, half, palette.timber * 0.82F, mask);
  for (float const sy : {-0.48F, 0.48F}) {
    for (float const s : {-1.0F, 1.0F}) {
      desc.add_box(center +
                       QVector3D(s * (half.x() + k_proud * 0.5F), sy * half.y(), 0.0F),
                   QVector3D(k_proud * 0.5F, half.y() * 0.28F, half.z() - k_post),
                   palette.timber,
                   mask);
      desc.add_box(center +
                       QVector3D(0.0F, sy * half.y(), s * (half.z() + k_proud * 0.5F)),
                   QVector3D(half.x() - k_post, half.y() * 0.28F, k_proud * 0.5F),
                   palette.timber * 0.95F,
                   mask);
    }
  }
  for (float const sx : {-1.0F, 1.0F}) {
    for (float const sz : {-1.0F, 1.0F}) {
      desc.add_box(center + QVector3D(sx * (half.x() - 0.005F),
                                      0.002F,
                                      sz * (half.z() - 0.005F)),
                   QVector3D(0.011F, half.y() + 0.002F, 0.011F),
                   palette.timber_dark,
                   mask);
    }
  }
  if (lidded) {
    const float plank = (half.x() - 0.004F) / 3.0F;
    for (int i = -1; i <= 1; ++i) {
      desc.add_box(center + QVector3D(2.0F * plank * static_cast<float>(i),
                                      half.y() + 0.004F,
                                      0.0F),
                   QVector3D(plank - 0.001F, 0.004F, half.z() - 0.004F),
                   palette.timber * (i == 0 ? 0.94F : 1.05F),
                   mask);
    }
  }
}

void add_shop_wares(BuildingArchetypeDesc& desc,
                    const QVector3D& spot,
                    const MarketGoodsPalette& palette,
                    int trade) {
  constexpr QVector3D k_grain{0.86F, 0.72F, 0.40F};
  constexpr QVector3D k_spice{0.80F, 0.38F, 0.10F};
  constexpr QVector3D k_olive{0.36F, 0.42F, 0.16F};
  const auto at = [&](float x, float z) {
    return spot + QVector3D(x, 0.0F, z);
  };
  switch (((trade % 3) + 3) % 3) {
  case 0:
    for (const float x : {-0.15F, 0.0F, 0.15F}) {
      add_market_amphora(desc,
                         at(x, std::abs(x) * 0.5F),
                         palette.clay,
                         palette.clay_dark,
                         x == 0.0F ? 1.42F : 1.22F,
                         true);
    }
    break;
  case 1:
    add_market_sack(desc, at(-0.13F, 0.05F), 0.088F, 0.20F, palette, k_grain, true);
    add_market_sack(desc, at(0.09F, 0.06F), 0.080F, 0.17F, palette, k_spice, true);
    add_market_sack(desc, at(0.0F, -0.11F), 0.092F, 0.27F, palette, k_olive, false);
    break;
  default: {
    // Rolls of cloth, piled on a low bench.
    {
      BuildingPartMaterial const wood(desc, k_building_material_wood);
      desc.add_box(at(0.0F, 0.0F) + (k_up * 0.075F),
                   {0.215F, 0.075F, 0.12F},
                   palette.timber,
                   intact_goods());
    }
    BuildingPartMaterial const cloth(desc, k_building_material_cloth);
    constexpr float k_roll = 0.052F;
    const auto roll = [&](float x, float y, const QVector3D& color) {
      desc.add_extrusion(
          Outline::arc(
              {spot.x() + x, spot.y() + 0.15F + y}, {k_roll, k_roll}, 0, 342, 19),
          {2, spot.z() - 0.14F, spot.z() + 0.15F},
          color,
          intact_goods());
    };
    roll(-0.108F, k_roll, {0.52F, 0.10F, 0.20F});
    roll(0.0F, k_roll, {0.86F, 0.80F, 0.66F});
    roll(0.108F, k_roll, {0.10F, 0.36F, 0.38F});
    roll(-0.054F, k_roll * 2.73F, {0.80F, 0.56F, 0.16F});
    roll(0.054F, k_roll * 2.73F, {0.30F, 0.14F, 0.34F});
    break;
  }
  }
}

} // namespace Render::GL
