#include "render/geom/sculpt/masonry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace Render::GL::Sculpt {

namespace {

constexpr float k_flutes = 14.0F;

auto fluted(float across, float bearing, float radius) -> float {
  return across - radius + (radius * 0.085F * pleat((bearing * k_flutes) + 3.1416F));
}

} // namespace

auto column(const QVector3D& p, const Column& column) -> float {
  float const r = column.radius;
  Pose const stand = along_axis(column.foot, column.lean, {1.0F, 0.0F, 0.0F});
  QVector3D const q = stand.local(p);
  float const across = std::sqrt((q.x() * q.x()) + (q.z() * q.z()));
  float const bearing = std::atan2(q.z(), q.x());
  float const y = q.y();

  // The shaft swells a little and tapers to its neck.
  float const t = std::clamp(y / 1.45F, 0.0F, 1.0F);
  float const width = r * (1.0F + (0.05F * std::sin(t * 3.1F)) - (0.17F * t));
  float solid = fluted(across, bearing, width);
  float const top = column.broken ? column.height + (0.55F * q.x()) - (0.35F * q.z()) +
                                        (0.030F * rubble(p * 1.3F))
                                  : column.height - (r * 0.62F);
  solid = overlap(solid, y - top, column.broken ? 0.008F : 0.004F);

  // Square plinth and two rolls at the foot.
  float base =
      block(q, {0.0F, r * 0.16F, 0.0F}, {r * 1.34F, r * 0.17F, r * 1.34F}, 0.006F);
  auto const roll = [&](float at, float radius, float thick) {
    float const out = across - radius;
    float const lift = y - at;
    return std::sqrt((out * out) + (lift * lift)) - thick;
  };
  base = std::min(base, roll(r * 0.52F, r * 1.04F, r * 0.20F));
  base = std::min(base, roll(r * 0.86F, r * 0.95F, r * 0.13F));
  base = std::min(
      base, std::max(across - (r * 1.03F), std::abs(y - (r * 0.5F)) - (r * 0.42F)));
  solid = std::min(solid, base);

  if (column.capital && !column.broken) {
    // A cushion under a square slab.
    float const under = column.height - (r * 0.72F);
    float cushion = std::max(
        across - mix(width * 0.98F,
                     r * 1.36F,
                     std::sqrt(std::clamp((y - under) / (r * 0.42F), 0.0F, 1.0F))),
        std::abs(y - under - (r * 0.18F)) - (r * 0.24F));
    float const slab = block(q,
                             {0.0F, column.height - (r * 0.17F), 0.0F},
                             {r * 1.42F, r * 0.17F, r * 1.42F},
                             0.006F);
    cushion = std::min(cushion, roll(under - (r * 0.10F), width * 0.97F, r * 0.08F));
    solid = std::min({solid, cushion, slab});
  }
  return solid;
}

auto fallen_drum(const QVector3D& p,
                 const QVector3D& a,
                 const QVector3D& b,
                 float radius) -> float {
  Pose const lying = along_axis(a, b - a, {0.0F, 1.0F, 0.0F});
  QVector3D const q = lying.local(p);
  float const across = std::sqrt((q.x() * q.x()) + (q.z() * q.z()));
  float const shaft = fluted(across, std::atan2(q.z(), q.x()), radius);
  float const ends = std::max(-q.y() - (0.018F * rubble(p * 1.4F)),
                              q.y() - length_of(b - a) + (0.030F * rubble(p * 1.2F)));
  return overlap(shaft, ends, 0.010F);
}

namespace {

// A number between 0 and 1 that belongs to one tile.
auto lot(int column, int row) -> float {
  float const x = std::sin((static_cast<float>(column) * 12.9898F) +
                           (static_cast<float>(row) * 78.233F) + 1.7F) *
                  43758.547F;
  return x - std::floor(x);
}

struct HalfPipe {
  QVector3D a;
  QVector3D b;
  QVector3D up;
  float radius_a;
  float radius_b;
  // How open the two ends are to the sky: a tile starts under its neighbour.
  float shade_a;
  float shade_b;
  bool closed;
};

void append_half_pipe(Mesh& mesh, const HalfPipe& pipe, Material material) {
  constexpr int k_facets = 4;
  QVector3D const way = unit(pipe.b - pipe.a);
  QVector3D const side = QVector3D::crossProduct(way, pipe.up);
  auto const first = static_cast<int>(mesh.vertices.size());
  auto const triangle = [&mesh](int a, int b, int c) {
    for (int const corner : {a, b, c}) {
      mesh.indices.push_back(static_cast<std::uint16_t>(corner));
    }
  };
  for (int i = 0; i <= k_facets; ++i) {
    float const turn =
        3.1415927F * static_cast<float>(i) / static_cast<float>(k_facets);
    QVector3D const out = (side * std::cos(turn)) + (pipe.up * std::sin(turn));
    float const crown = 0.62F + (0.38F * std::sin(turn));
    mesh.vertices.emplace_back(pipe.a + (out * pipe.radius_a),
                               tagged_normal(out, material, pipe.shade_a * crown));
    mesh.vertices.emplace_back(pipe.b + (out * pipe.radius_b),
                               tagged_normal(out, material, pipe.shade_b * crown));
  }
  for (int i = 0; i < k_facets; ++i) {
    int const at = first + (2 * i);
    triangle(at, at + 1, at + 2);
    triangle(at + 2, at + 1, at + 3);
  }
  if (!pipe.closed) {
    return;
  }
  auto const lid = static_cast<int>(mesh.vertices.size());
  for (int i = 0; i <= k_facets; ++i) {
    mesh.vertices.emplace_back(
        mesh.vertices[static_cast<std::size_t>(first + (2 * i) + 1)].first,
        tagged_normal(way, material, 0.42F));
  }
  for (int i = 1; i < k_facets; ++i) {
    triangle(lid, lid + i + 1, lid + i);
  }
}

} // namespace

void append_tiles(Mesh& mesh, const TiledSlope& slope) {
  QVector3D up = unit(QVector3D::crossProduct(slope.down, slope.across));
  up *= up.y() < 0.0F ? -1.0F : 1.0F;
  auto const laid = [&slope](int column, int row) {
    return column >= 0 && column < slope.columns && row >= 0 && row < slope.rows &&
           (!slope.laid || slope.laid(column, row));
  };
  float const thick = 0.12F * slope.width;
  auto const spot = [&](float column, float row, float lift) {
    return slope.origin + (slope.across * (column * slope.width)) +
           (slope.down * (row * slope.course)) + (up * lift);
  };
  auto const quad = [&](const std::array<QVector3D, 4>& corner,
                        const QVector3D& normal,
                        const std::array<float, 4>& shade) {
    auto const base = static_cast<int>(mesh.vertices.size());
    for (std::size_t i = 0; i < 4; ++i) {
      mesh.vertices.emplace_back(corner[i],
                                 tagged_normal(normal, slope.material, shade[i]));
    }
    bool const flip =
        QVector3D::dotProduct(
            QVector3D::crossProduct(corner[1] - corner[0], corner[2] - corner[0]),
            normal) < 0.0F;
    std::array<int, 6> const front{0, 1, 2, 0, 2, 3};
    std::array<int, 6> const back{0, 2, 1, 0, 3, 2};
    for (int const i : flip ? back : front) {
      mesh.indices.push_back(static_cast<std::uint16_t>(base + i));
    }
  };
  for (int row = 0; row < slope.rows; ++row) {
    for (int column = 0; column < slope.columns; ++column) {
      if (!laid(column, row)) {
        continue;
      }
      auto const c = static_cast<float>(column);
      auto const r = static_cast<float>(row);
      float const luck = lot(column, row);
      float const tone = 0.80F + (0.20F * luck);
      float const slip = 0.10F * (lot(row, column) - 0.5F);
      bool const last = !laid(column, row + 1);
      float const low = r + 1.07F + (last ? 0.5F * slip : 0.0F);
      std::array<QVector3D, 4> const top{spot(c, r, 0.0F),
                                         spot(c + 1.0F, r, 0.0F),
                                         spot(c + 1.0F, low, thick),
                                         spot(c, low, thick)};
      quad(top, up, {0.30F * tone, 0.30F * tone, 0.66F * tone, 0.66F * tone});
      std::array<QVector3D, 4> under = top;
      for (QVector3D& corner : under) {
        corner -= up * (thick * 1.1F);
      }
      quad({under[3], under[2], under[1], under[0]}, -up, {0.25F, 0.25F, 0.12F, 0.12F});
      quad({top[3], top[2], under[2], under[3]},
           slope.down,
           {0.60F, 0.60F, 0.35F, 0.35F});
      if (!laid(column + 1, row)) {
        quad({top[1], top[2], under[2], under[1]},
             slope.across,
             {0.5F, 0.7F, 0.5F, 0.3F});
      }
      if (!laid(column - 1, row)) {
        quad({top[0], top[3], under[3], under[0]},
             -slope.across,
             {0.5F, 0.7F, 0.5F, 0.3F});
      }
      auto const cover = [&](float at, float shade) {
        append_half_pipe(
            mesh,
            {.a = spot(at, r - 0.03F, 0.0F),
             .b = spot(at + (0.10F * slip), low + (0.3F * slip), thick * 1.5F),
             .up = up,
             .radius_a = 0.255F * slope.width,
             .radius_b = 0.315F * slope.width,
             .shade_a = 0.55F * shade,
             .shade_b = shade,
             .closed = last},
            slope.material);
      };
      cover(c, 0.84F + (0.16F * lot(column + 7, row)));
      if (!laid(column + 1, row)) {
        cover(c + 1.0F, 0.84F + (0.16F * lot(column + 19, row)));
      }
    }
  }
}

void append_ridge_tiles(Mesh& mesh,
                        const QVector3D& a,
                        const QVector3D& b,
                        float radius,
                        int pieces,
                        Material material) {
  QVector3D const step = (b - a) / static_cast<float>(pieces);
  for (int piece = 0; piece < pieces; ++piece) {
    float const lift = 0.004F * lot(piece, 3);
    QVector3D const from = a + (step * static_cast<float>(piece));
    append_half_pipe(
        mesh,
        {.a = from - (step * 0.04F),
         .b = from + (step * 1.06F) + QVector3D(0.0F, 0.12F * radius + lift, 0.0F),
         .up = {0.0F, 1.0F, 0.0F},
         .radius_a = radius * 0.90F,
         .radius_b = radius * 1.06F,
         .shade_a = 0.62F,
         .shade_b = 0.86F + (0.14F * lot(piece, 11)),
         .closed = true},
        material);
  }
}

} // namespace Render::GL::Sculpt
