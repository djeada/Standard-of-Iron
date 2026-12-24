#include "render/geom/props/settlement_mesh.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "game/map/world_prop_geometry.h"
#include "render/geom/props/supply_cart_parts.h"

namespace Render::GL::BackendPipelines {

auto build_supply_cart_mesh() -> SettlementMesh {
  PropMeshVerts verts;
  PropMeshIndices idx;

  using namespace Render::GL::BackendPipelines::SupplyCartParts;
  namespace Props = Game::Map::Props;

  append_parts(verts, idx, std::span{k_supply_cart_boxes});
  append_parts(verts, idx, std::span{k_supply_cart_beams});
  append_parts(verts, idx, std::span{k_supply_cart_tapers});

  constexpr int k_wheel_sides = 24;
  constexpr float k_front_wheel_r = 0.26F;
  constexpr float k_rear_wheel_r = 0.34F;
  constexpr float k_front_wheel_t = 0.052F;
  constexpr float k_rear_wheel_t = 0.052F;

  append_spoked_wheel_xaxis(verts,
                            idx,
                            -0.78F,
                            0.26F,
                            -0.50F,
                            k_front_wheel_r,
                            k_front_wheel_t,
                            k_wheel_sides,
                            8);
  append_spoked_wheel_xaxis(verts,
                            idx,
                            0.78F,
                            0.26F,
                            -0.50F,
                            k_front_wheel_r,
                            k_front_wheel_t,
                            k_wheel_sides,
                            8);
  append_spoked_wheel_xaxis(verts,
                            idx,
                            -0.82F,
                            0.34F,
                            0.44F,
                            k_rear_wheel_r,
                            k_rear_wheel_t,
                            k_wheel_sides,
                            10);
  append_spoked_wheel_xaxis(verts,
                            idx,
                            0.82F,
                            0.34F,
                            0.44F,
                            k_rear_wheel_r,
                            k_rear_wheel_t,
                            k_wheel_sides,
                            10);

  for (int plank = 0; plank < 6; ++plank) {
    float const z = -0.545F + 0.180F * static_cast<float>(plank);
    append_box(
        verts, idx, {-0.545F, 0.540F, z}, {0.545F, Props::k_cart_deck, z + 0.150F});
  }

  for (float const side : {-1.0F, 1.0F}) {
    for (float const z : {-0.54F, -0.06F, 0.42F}) {
      append_box(verts,
                 idx,
                 {side * 0.58F - 0.055F, 0.45F, z - 0.045F},
                 {side * 0.58F + 0.055F, 1.02F, z + 0.045F});
    }
  }

  // Wine and oil travel in clay: a deep belly, a sharp shoulder, a long neck between
  // two handles, and a stopper sealed with plaster.
  auto add_amphora = [&](float cx, float cz, float r, float height, float turn) {
    struct Girdle {
      float at;
      float radius;
    };
    constexpr std::array<Girdle, 12> k_outline{{{0.00F, 0.36F},
                                                {0.10F, 0.61F},
                                                {0.22F, 0.83F},
                                                {0.35F, 0.97F},
                                                {0.47F, 1.00F},
                                                {0.57F, 0.91F},
                                                {0.64F, 0.66F},
                                                {0.69F, 0.38F},
                                                {0.90F, 0.31F},
                                                {0.92F, 0.43F},
                                                {0.98F, 0.40F},
                                                {1.00F, 0.26F}}};
    float const foot = Props::k_cart_deck;
    for (std::size_t i = 0; i + 1 < k_outline.size(); ++i) {
      append_prop_taper(verts,
                        idx,
                        cx,
                        foot + height * k_outline[i].at,
                        cz,
                        r * k_outline[i].radius,
                        r * k_outline[i + 1].radius,
                        height * (k_outline[i + 1].at - k_outline[i].at),
                        16);
    }
    QVector3D const out(std::cos(turn) * r, 0.0F, std::sin(turn) * r);
    for (float const side : {-1.0F, 1.0F}) {
      auto const on_handle = [&](float reach, float at) {
        return QVector3D(cx, foot + height * at, cz) + out * (side * reach);
      };
      append_prop_beam(
          verts, idx, on_handle(0.30F, 0.86F), on_handle(0.70F, 0.83F), 0.022F, 0.020F);
      append_prop_beam(
          verts, idx, on_handle(0.68F, 0.84F), on_handle(0.66F, 0.61F), 0.020F, 0.022F);
    }
  };

  add_amphora(-0.28F, -0.14F, 0.185F, Props::k_cart_amphora, 0.35F);
  add_amphora(0.22F, 0.06F, 0.170F, 0.56F, 2.20F);

  auto add_sack = [&](float cx, float cy, float cz, float r, float height) {
    constexpr std::array<float, 7> profile{
        0.72F, 0.94F, 1.0F, 0.91F, 0.70F, 0.34F, 0.22F};
    for (std::size_t i = 0; i + 1 < profile.size(); ++i) {
      float const t = static_cast<float>(i) / static_cast<float>(profile.size() - 1);
      append_prop_taper(verts,
                        idx,
                        cx,
                        cy + height * t,
                        cz,
                        r * profile[i],
                        r * profile[i + 1],
                        height / static_cast<float>(profile.size() - 1),
                        16);
    }
    append_prop_beam(verts,
                     idx,
                     {cx - r * 0.34F, cy + height * 1.02F, cz},
                     {cx + r * 0.34F, cy + height * 1.06F, cz},
                     0.030F,
                     0.026F);
  };

  add_sack(-0.24F, Props::k_cart_deck, 0.36F, 0.185F, 0.40F);
  add_sack(0.20F, Props::k_cart_deck, 0.44F, 0.165F, 0.34F);
  add_sack(0.30F, Props::k_cart_deck, -0.36F, 0.150F, 0.30F);

  for (float const side : {-1.0F, 1.0F}) {
    append_prop_beam(verts,
                     idx,
                     {-0.06F + side * 0.052F, 1.030F, -0.42F},
                     {-0.06F + side * 0.130F, 0.900F, -0.42F},
                     0.020F,
                     0.020F);
  }

  for (int hoop = 0; hoop < 2; ++hoop) {
    float const z = -0.09F + 0.53F * static_cast<float>(hoop);
    constexpr int k_arc = 10;
    for (int seg = 0; seg < k_arc; ++seg) {
      float const a0 =
          3.14159265F * static_cast<float>(seg) / static_cast<float>(k_arc);
      float const a1 =
          3.14159265F * static_cast<float>(seg + 1) / static_cast<float>(k_arc);
      append_prop_beam(
          verts,
          idx,
          {-std::cos(a0) * 0.58F, Props::k_cart_hoop_base + std::sin(a0) * 0.38F, z},
          {-std::cos(a1) * 0.58F, Props::k_cart_hoop_base + std::sin(a1) * 0.38F, z},
          0.030F,
          0.032F);
    }
  }

  // Stretch a short tilt over the rear hoops, leaving the forward load visible.
  // Bow the fabric between supports and let the hem droop at each end.
  constexpr int k_panels = 12;
  auto cover_point = [](float angle, float z, float sag) {
    return QVector3D(-std::cos(angle) * 0.612F,
                     Props::k_cart_hoop_base +
                         std::sin(angle) * (Props::k_cart_cover_rise - sag),
                     z);
  };
  constexpr std::array<float, 5> k_cover_z{
      Props::k_cart_cover_front, -0.09F, 0.175F, 0.44F, 0.50F};
  constexpr std::array<float, 5> k_cover_sag{0.014F, 0.0F, 0.035F, 0.0F, 0.016F};
  for (int panel = 0; panel < k_panels; ++panel) {
    float const a = 3.14159265F * panel / k_panels;
    float const b = 3.14159265F * (panel + 1) / k_panels;
    for (std::size_t row = 1; row < k_cover_z.size(); ++row) {
      auto const p0 = cover_point(a, k_cover_z[row - 1], k_cover_sag[row - 1]);
      auto const p1 = cover_point(a, k_cover_z[row], k_cover_sag[row]);
      auto const p2 = cover_point(b, k_cover_z[row], k_cover_sag[row]);
      auto const p3 = cover_point(b, k_cover_z[row - 1], k_cover_sag[row - 1]);
      auto const normal = QVector3D::crossProduct(p1 - p0, p3 - p0).normalized();
      // Half-length normals select the existing canvas material on both sides.
      append_quad(verts, idx, p0, p1, p2, p3, normal * 0.5F);
      QVector3D const lining(0.0F, 0.008F, 0.0F);
      append_quad(verts,
                  idx,
                  p3 - lining,
                  p2 - lining,
                  p1 - lining,
                  p0 - lining,
                  normal * -0.5F);
    }
  }
  return {std::move(verts), std::move(idx)};
}

} // namespace Render::GL::BackendPipelines
