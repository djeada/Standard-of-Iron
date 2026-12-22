#include "render/entity/market_goods.h"

#include <QMatrix4x4>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <vector>

#include "render/entity/civilian_actor.h"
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

// A single turned shell from the foot to the folded lip and down into the
// neck. The carrier maps unit Y to the vessel height and reverses winding.
struct PotRing {
  float height;
  float radius;
};

template <bool Slender>
auto market_vessel() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("market/amphora", Slender), [] {
        constexpr unsigned sides = 12;
        constexpr std::array<PotRing, 13> rings{{{0.0F, .44F},
                                                 {.047F, .48F},
                                                 {.086F, .45F},
                                                 {.24F, Slender ? .82F : .90F},
                                                 {.42F, 1.F},
                                                 {.56F, 1.F},
                                                 {.68F, Slender ? .99F : .90F},
                                                 {.776F, .74F},
                                                 {.83F, .37F},
                                                 {.927F, .35F},
                                                 {.95F, .49F},
                                                 {1.F, .48F},
                                                 {1.F, .30F}}};
        std::vector<Vertex> vertices;
        std::vector<unsigned> indices;
        vertices.reserve(sides * rings.size() + 1);
        for (unsigned j = 0; j < rings.size(); ++j) {
          auto const r = rings[j];
          auto const prev = rings[j == 0 ? 0 : j - 1];
          auto const next =
              rings[std::min(j + 1U, static_cast<unsigned>(rings.size() - 1U))];
          for (unsigned i = 0; i < sides; ++i) {
            float const a = k_tau * i / sides;
            float const c = std::cos(a), s = std::sin(a);
            float const dy = next.height - prev.height;
            auto const normal =
                QVector3D(c * dy, prev.radius - next.radius, s * dy).normalized();
            vertices.push_back({{c * r.radius, r.height - .5F, s * r.radius},
                                {normal.x(), normal.y(), normal.z()},
                                {static_cast<float>(i) / sides, r.height}});
            if (j == 0)
              continue;
            unsigned const bottom = (j - 1) * sides;
            unsigned const u = bottom + i, v = bottom + (i + 1) % sides;
            indices.insert(indices.end(), {u, v, u + sides, u + sides, v, v + sides});
          }
        }
        auto const bottom = static_cast<unsigned>(vertices.size());
        vertices.push_back({{0, -.5F, 0}, {0, -1, 0}, {}});
        for (unsigned i = 0; i < sides; ++i)
          indices.insert(indices.end(), {bottom, (i + 1) % sides, i});
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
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

void add_market_fruit(BuildingArchetypeDesc& desc,
                      const QVector3D& centre,
                      float radius,
                      const QVector3D& colour) {
  desc.add_cone(
      centre, centre + k_up * (radius * 0.95F), radius, colour, intact_goods());
  desc.add_cone(
      centre, centre - k_up * (radius * 0.85F), radius, colour * 0.84F, intact_goods());
}

void add_market_amphora(BuildingArchetypeDesc& desc,
                        const QVector3D& base,
                        const QVector3D& clay,
                        const QVector3D& band,
                        float scale,
                        bool slender) {
  BuildingPartMaterial ceramic(desc, k_building_material_ceramic);
  float const radius = (slender ? .057F : .063F) * scale;
  float const height = (slender ? .276F : .298F) * scale;
  auto const mask = intact_goods();
  auto p = [&](float x, float y) {
    return base + QVector3D(x * radius, y * height, 0);
  };
  auto const source = slender ? &market_vessel<true> : &market_vessel<false>;
  desc.add_axial_mesh(*source, base, p(0, 1), radius, clay, mask);
  // A recessed opening, a dyed slip band and a narrow line of pale clay.
  desc.add_cylinder(p(0, .955F), p(0, .98F), .355F * radius, clay * .19F, mask);
  desc.add_cylinder(p(0, .454F), p(0, .511F), 1.019F * radius, band, mask);
  desc.add_cylinder(p(0, .524F), p(0, .537F), 1.014F * radius, clay * 1.27F, mask);
  // Leave daylight under both handles. Seat the lower ends in the shoulder.
  for (float side : {-1.F, 1.F}) {
    auto const a = p(side * .33F, .901F);
    auto const b = p(side * .85F, .907F);
    auto const c = p(side * 1.023F, .838F);
    auto const d = p(side * .84F, .666F);
    desc.add_cylinder(a, b, .12F * radius, clay, mask);
    desc.add_cylinder(b, c, .122F * radius, clay, mask);
    desc.add_cylinder(c, d, .125F * radius, clay, mask);
  }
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
    desc.add_cylinder(
        base, base + k_up * (h * 0.42F), radius * 0.86F, palette.wicker, mask);
    desc.add_cylinder(base + k_up * (h * 0.40F),
                      base + k_up * h,
                      radius * 0.95F,
                      palette.wicker * 1.06F,
                      mask);
    desc.add_cylinder(base + k_up * (h * 0.16F),
                      base + k_up * (h * 0.16F + 0.008F),
                      radius * 0.86F + 0.003F,
                      palette.wicker_dark,
                      mask);
    desc.add_cylinder(base + k_up * (h * 0.64F),
                      base + k_up * (h * 0.64F + 0.008F),
                      radius * 0.95F + 0.003F,
                      palette.wicker_dark,
                      mask);
    desc.add_cylinder(base + k_up * (h - 0.010F),
                      base + k_up * (h + 0.006F),
                      radius * 0.95F + 0.009F,
                      palette.wicker_dark,
                      mask);
  }
  BuildingPartMaterial produce(desc, k_building_material_leather);
  desc.add_cone(base + k_up * (h - 0.004F),
                base + k_up * (h + radius * 0.34F),
                radius * 0.92F,
                goods_a * 0.80F,
                mask);
  const float fruit = radius * 0.27F;
  const float seed_angle = (base.x() * 7.3F + base.z() * 3.1F);
  for (int i = 0; i < 5; ++i) {
    const float angle = seed_angle + static_cast<float>(i) * (k_tau / 5.0F);
    const QVector3D centre = base + QVector3D(std::cos(angle) * radius * 0.54F,
                                              h + fruit * 0.85F,
                                              std::sin(angle) * radius * 0.54F);
    const QVector3D colour = ((i % 2) == 0 ? goods_a : goods_b) *
                             (0.92F + 0.04F * static_cast<float>(i % 3));
    const float size = fruit * (0.96F + 0.12F * std::sin(angle * 3.0F));
    add_market_fruit(desc, centre + k_up * (size - fruit), size, colour);
  }
  add_market_fruit(
      desc, base + k_up * (h + radius * 0.34F + fruit * 0.35F), fruit, goods_b);
}

void add_market_sack(BuildingArchetypeDesc& desc,
                     const QVector3D& base,
                     float radius,
                     float height,
                     const MarketGoodsPalette& palette,
                     const QVector3D& content,
                     bool open) {
  const BuildingStateMask mask = intact_goods();
  const QVector3D dark = palette.burlap * 0.78F;
  BuildingPartMaterial cloth(desc, k_building_material_cloth);
  desc.add_cylinder(base, base + k_up * (height * 0.16F), radius * 1.07F, dark, mask);
  desc.add_cylinder(base + k_up * (height * 0.14F),
                    base + k_up * (height * 0.72F),
                    radius,
                    palette.burlap,
                    mask);
  if (open) {
    desc.add_cylinder(base + k_up * (height * 0.66F),
                      base + k_up * (height * 0.80F),
                      radius * 1.08F,
                      dark,
                      mask);
    BuildingPartMaterial goods(desc, k_building_material_leather);
    desc.add_cone(base + k_up * (height * 0.78F),
                  base + k_up * (height * 0.78F + radius * 0.62F),
                  radius * 0.98F,
                  content,
                  mask);
    return;
  }
  desc.add_cone(base + k_up * (height * 0.70F),
                base + k_up * (height * 1.02F),
                radius,
                palette.burlap,
                mask);
  desc.add_cylinder(base + k_up * (height * 0.88F),
                    base + k_up * (height * 0.94F),
                    radius * 0.26F,
                    palette.rope,
                    mask);
  desc.add_cone(base + k_up * (height * 0.93F),
                base + k_up * (height * 1.12F),
                radius * 0.30F,
                dark,
                mask);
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
    const float pan_y = end.y() - 0.115F;
    for (float const dx : {-0.030F, 0.030F}) {
      desc.add_cylinder(end,
                        QVector3D(end.x() + dx, pan_y + 0.008F, end.z()),
                        0.0018F,
                        palette.metal * 0.7F,
                        mask);
    }
    desc.add_cylinder(QVector3D(end.x(), pan_y, end.z()),
                      QVector3D(end.x(), pan_y + 0.008F, end.z()),
                      0.044F,
                      palette.metal,
                      mask);
  }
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
