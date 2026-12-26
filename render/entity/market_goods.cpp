#include "render/entity/market_goods.h"

#include <QMatrix4x4>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <vector>

#include "render/entity/civilian_actor.h"
#include "render/entity/pottery.h"
#include "render/entity/turned_profile.h"
#include "render/geom/primitives.h"
#include "render/geom/shared_geometry_cache.h"
#include "render/geom/transforms.h"

namespace Render::GL {
namespace {

constexpr float k_tau = 2.0F * std::numbers::pi_v<float>;

auto unit_hash(std::uint32_t value) -> float {
  return static_cast<float>(ambient_hash(value)) * (1.0F / 4294967296.0F);
}

const QVector3D k_up{0.0F, 1.0F, 0.0F};

auto intact_goods() -> BuildingStateMask {
  return BuildingStateMask::Normal;
}

} // namespace

void add_market_paving(BuildingArchetypeDesc& desc, const MarketPaving& paving) {
  BuildingPartMaterial stone(desc, k_building_material_stone);
  const float span_x = paving.max_x - paving.min_x;
  const float span_z = paving.max_z - paving.min_z;
  if (span_x <= 0.0F || span_z <= 0.0F || paving.cell <= 0.0F) {
    return;
  }
  const int cols = std::max(1, static_cast<int>(std::lround(span_x / paving.cell)));
  const int rows = std::max(1, static_cast<int>(std::lround(span_z / paving.cell)));
  const float col_width = span_x / static_cast<float>(cols);
  const float row_depth = span_z / static_cast<float>(rows);
  const auto seed = static_cast<std::uint32_t>(paving.seed);

  for (int r = 0; r < rows; ++r) {
    const float z0 = paving.min_z + row_depth * static_cast<float>(r);
    const float offset = (r % 2 == 0) ? 0.0F : col_width * 0.5F;
    for (int k = -1; k < cols; ++k) {
      float x0 = paving.min_x + offset + col_width * static_cast<float>(k);
      float x1 = x0 + col_width;
      x0 = std::max(x0, paving.min_x);
      x1 = std::min(x1, paving.max_x);
      if (x1 - x0 < paving.gap * 4.0F) {
        continue;
      }
      const std::uint32_t h =
          ambient_hash(seed * 7919U + static_cast<std::uint32_t>(r) * 131U +
                       static_cast<std::uint32_t>(k + 1) * 17U);
      const float rise_t = unit_hash(h);
      const float tint = unit_hash(h ^ 0x9E3779B9U);
      const float rise = paving.min_rise + (paving.max_rise - paving.min_rise) * rise_t;
      const QVector3D tone = paving.tones[h % 3U] * (0.94F + 0.10F * tint);
      desc.add_box(QVector3D((x0 + x1) * 0.5F,
                             paving.base_y + rise * 0.5F,
                             z0 + row_depth * 0.5F),
                   QVector3D((x1 - x0) * 0.5F - paving.gap * 0.5F,
                             rise * 0.5F,
                             row_depth * 0.5F - paving.gap * 0.5F),
                   tone);
    }
  }
}

namespace {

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

auto pan_mesh() -> Mesh* {
  constexpr std::array<ProfileRing, 8> rings{{{0.F, .34F},
                                              {.21F, .62F},
                                              {.68F, .89F},
                                              {.89F, 1.F},
                                              {1.F, .99F},
                                              {1.F, .90F},
                                              {.36F, .55F},
                                              {.14F, .30F}}};
  static auto* mesh = goods_mesh(geometry_key("market/scale/pan"), rings, 12);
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
  const auto at = [&](float t) { return base + k_up * (height * t); };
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

void add_market_scale(BuildingArchetypeDesc& desc,
                      const QVector3D& base,
                      const MarketGoodsPalette& palette) {
  BuildingPartMaterial metal(desc, k_building_material_metal);
  const BuildingStateMask mask = intact_goods();
  desc.add_cylinder(base, base + k_up * 0.012F, 0.034F, palette.metal * 0.78F, mask);
  desc.add_cylinder(base, base + k_up * 0.232F, 0.0075F, palette.metal, mask);
  desc.add_cone(
      base + k_up * 0.230F, base + k_up * 0.256F, 0.012F, palette.metal, mask);
  const QVector3D end_a = base + QVector3D(0.0F, 0.222F, -0.118F);
  const QVector3D end_b = base + QVector3D(0.0F, 0.206F, 0.118F);
  desc.add_cylinder(end_a, end_b, 0.0048F, palette.metal * 1.08F, mask);
  for (const QVector3D& end : {end_a, end_b}) {
    // Suspend each dished pan at three points on the rolled rim.
    const QVector3D bottom = end - k_up * 0.115F;
    desc.add_axial_mesh(
        pan_mesh, bottom, bottom + k_up * 0.016F, 0.044F, palette.metal, mask);
    for (int i = 0; i < 3; ++i) {
      const float a = static_cast<float>(i) * (k_tau / 3.0F);
      const QVector3D rim(std::cos(a) * 0.041F, 0.015F, std::sin(a) * 0.041F);
      desc.add_cylinder(end, bottom + rim, 0.0018F, palette.metal * 0.7F, mask);
    }
  }
  // A small bronze weight accounts for the tilt of the beam.
  const QVector3D weight = end_b - k_up * 0.113F;
  desc.add_cylinder(
      weight, weight + k_up * 0.014F, 0.012F, palette.metal * 0.65F, mask);
  desc.add_cylinder(weight + k_up * 0.013F,
                    weight + k_up * 0.021F,
                    0.005F,
                    palette.metal,
                    mask);
}

void add_market_stall(BuildingArchetypeDesc& desc,
                      const MarketStall& s,
                      const MarketGoodsPalette& palette) {
  const float g = s.ground_y;
  const float top = s.counter_top;
  const float zb = s.cz + s.side * 0.22F;
  const float zf = s.cz - s.side * 0.22F;
  const float front = s.cz - s.side * 0.14F;
  const BuildingStateMask counter_mask =
      BuildingStateMask::Normal | BuildingStateMask::Damaged;

  BuildingPartMaterial wood(desc, k_building_material_wood);
  desc.add_box(QVector3D(s.cx, top - 0.012F, s.cz),
               QVector3D(0.27F, 0.012F, 0.14F),
               s.board,
               counter_mask);
  desc.add_box(QVector3D(s.cx, top - 0.005F, front - s.side * 0.004F),
               QVector3D(0.275F, 0.009F, 0.006F),
               palette.timber_dark,
               counter_mask);
  desc.add_box(QVector3D(s.cx, top - 0.10F, front + s.side * 0.004F),
               QVector3D(0.255F, 0.07F, 0.006F),
               s.apron,
               counter_mask);
  {
    BuildingPartMaterial paint(desc, k_building_material_cloth);
    for (float const px : {-0.125F, 0.125F}) {
      desc.add_box(QVector3D(s.cx + px, top - 0.10F, front - s.side * 0.004F),
                   QVector3D(0.105F, 0.052F, 0.002F),
                   s.apron_panel,
                   BuildingStateMask::Normal);
    }
  }
  desc.add_box(QVector3D(s.cx, g + 0.100F, s.cz + s.side * 0.02F),
               QVector3D(0.20F, 0.007F, 0.085F),
               palette.timber,
               counter_mask);

  for (float const lx : {-0.22F, 0.22F}) {
    desc.add_cylinder(QVector3D(s.cx + lx, g, s.cz - 0.10F),
                      QVector3D(s.cx + lx, top - 0.024F, s.cz + 0.10F),
                      0.012F,
                      palette.timber_dark,
                      k_building_state_mask_intact);
    desc.add_cylinder(QVector3D(s.cx + lx, g, s.cz + 0.10F),
                      QVector3D(s.cx + lx, top - 0.024F, s.cz - 0.10F),
                      0.012F,
                      palette.timber_dark,
                      k_building_state_mask_intact);
  }
  desc.add_cylinder(QVector3D(s.cx - 0.23F, g + 0.090F, s.cz),
                    QVector3D(s.cx + 0.23F, g + 0.090F, s.cz),
                    0.010F,
                    palette.timber_dark,
                    k_building_state_mask_intact);

  for (float const lx : {-0.26F, 0.26F}) {
    desc.add_cylinder(QVector3D(s.cx + lx, g, zb),
                      QVector3D(s.cx + lx, s.back_post_top, zb),
                      0.017F,
                      palette.timber_dark,
                      k_building_state_mask_intact);
    desc.add_cylinder(QVector3D(s.cx + lx, g, zf),
                      QVector3D(s.cx + lx, s.front_post_top, zf),
                      0.016F,
                      palette.timber_dark,
                      k_building_state_mask_intact);
    desc.add_cylinder(QVector3D(s.cx + lx, g, zb),
                      QVector3D(s.cx + lx, g + 0.020F, zb),
                      0.028F,
                      palette.clay_dark,
                      BuildingStateMask::All);
    desc.add_cylinder(QVector3D(s.cx + lx, g, zf),
                      QVector3D(s.cx + lx, g + 0.020F, zf),
                      0.027F,
                      palette.clay_dark,
                      BuildingStateMask::All);
    desc.add_cylinder(QVector3D(s.cx + lx, s.back_post_top - 0.020F, zb),
                      QVector3D(s.cx + lx, s.front_post_top - 0.020F, zf),
                      0.010F,
                      palette.timber,
                      k_building_state_mask_intact);
    desc.add_cylinder(QVector3D(s.cx + lx, s.back_post_top - 0.15F, zb),
                      QVector3D(s.cx + lx * 0.60F, s.back_post_top - 0.012F, zb),
                      0.0075F,
                      palette.timber_dark,
                      k_building_state_mask_intact);
    desc.add_cylinder(QVector3D(s.cx + lx, s.front_post_top - 0.13F, zf),
                      QVector3D(s.cx + lx * 0.60F, s.front_post_top - 0.012F, zf),
                      0.0075F,
                      palette.timber_dark,
                      k_building_state_mask_intact);
  }
  desc.add_cylinder(QVector3D(s.cx - 0.29F, s.back_post_top - 0.012F, zb),
                    QVector3D(s.cx + 0.29F, s.back_post_top - 0.012F, zb),
                    0.013F,
                    palette.timber,
                    k_building_state_mask_intact);
  desc.add_cylinder(QVector3D(s.cx - 0.29F, s.front_post_top - 0.012F, zf),
                    QVector3D(s.cx + 0.29F, s.front_post_top - 0.012F, zf),
                    0.013F,
                    palette.timber,
                    k_building_state_mask_intact);
  {
    BuildingPartMaterial const cloth(desc, k_building_material_cloth);
    // Hang the valance from the front cord, clear of the counter.
    for (int panel = -2; panel <= 2; ++panel) {
      const float drop = panel % 2 == 0 ? 0.066F : 0.050F;
      desc.add_box(QVector3D(s.cx + static_cast<float>(panel) * 0.096F,
                             s.front_post_top - 0.024F - drop * 0.5F,
                             zf),
                   QVector3D(0.047F, drop * 0.5F, 0.003F),
                   panel % 2 == 0 ? s.apron : s.apron_panel,
                   BuildingStateMask::Normal);
    }
  }
  desc.add_cylinder(QVector3D(s.cx - 0.24F, s.front_post_top - 0.024F, zf),
                    QVector3D(s.cx + 0.24F, s.front_post_top - 0.024F, zf),
                    0.0035F,
                    palette.rope,
                    k_building_state_mask_intact);
}

} // namespace Render::GL
