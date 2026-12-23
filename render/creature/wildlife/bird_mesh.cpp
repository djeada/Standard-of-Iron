#include "render/creature/wildlife/bird_mesh.h"

#include <QVector3D>

#include <array>
#include <cmath>
#include <memory>
#include <numbers>
#include <span>
#include <vector>

#include "render/geom/mesh.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::Wildlife {

namespace {

using Render::GL::Mesh;
using Render::GL::Vertex;

// Skins equal-sized rings, laid tail to head or root to tip, into one closed solid with
// smooth normals. Rings run anticlockwise seen from the last ring.
auto loft(std::span<const QVector3D> points,
          std::size_t ring) -> std::unique_ptr<Mesh> {
  std::vector<unsigned int> indices;
  auto const triangle = [&](std::size_t a, std::size_t b, std::size_t c) {
    for (std::size_t const index : {a, b, c}) {
      indices.push_back(static_cast<unsigned int>(index));
    }
  };

  std::size_t const last = points.size() - ring;
  for (std::size_t base = 0; base < last; base += ring) {
    for (std::size_t i = 0; i < ring; ++i) {
      std::size_t const next = (i + 1U) % ring;
      triangle(base + i, base + next, base + ring + next);
      triangle(base + i, base + ring + next, base + ring + i);
    }
  }
  for (std::size_t i = 1; i + 1U < ring; ++i) {
    triangle(0U, i + 1U, i);
    triangle(last, last + i, last + i + 1U);
  }

  std::vector<QVector3D> normals(points.size());
  for (std::size_t i = 0; i < indices.size(); i += 3U) {
    QVector3D const face =
        QVector3D::crossProduct(points[indices[i + 1U]] - points[indices[i]],
                                points[indices[i + 2U]] - points[indices[i]]);
    for (std::size_t corner = 0; corner < 3U; ++corner) {
      normals[indices[i + corner]] += face;
    }
  }

  std::vector<Vertex> vertices;
  vertices.reserve(points.size());
  for (std::size_t i = 0; i < points.size(); ++i) {
    QVector3D const n = normals[i].normalized();
    vertices.push_back({{points[i].x(), points[i].y(), points[i].z()},
                        {n.x(), n.y(), n.z()},
                        {0.5F, 0.5F}});
  }
  return std::make_unique<Mesh>(vertices, indices);
}

struct BodyRing {
  float z;
  float y;
  float half_width;
  float half_height;
};

// Fanned tail, rump, breast, neck, head and beak.
constexpr std::array k_body{
    BodyRing{-0.138F, 0.002F, 0.030F, 0.0008F},
    BodyRing{-0.128F, 0.002F, 0.036F, 0.0016F},
    BodyRing{-0.078F, 0.003F, 0.013F, 0.0050F},
    BodyRing{-0.056F, 0.003F, 0.014F, 0.0140F},
    BodyRing{-0.020F, 0.000F, 0.024F, 0.0250F},
    BodyRing{0.020F, -0.001F, 0.027F, 0.0285F},
    BodyRing{0.048F, 0.006F, 0.018F, 0.0195F},
    BodyRing{0.062F, 0.012F, 0.0165F, 0.0175F},
    BodyRing{0.077F, 0.013F, 0.0150F, 0.0150F},
    BodyRing{0.087F, 0.010F, 0.0060F, 0.0062F},
    BodyRing{0.110F, 0.005F, 0.0010F, 0.0012F},
};

struct WingRib {
  float x;
  float leading;
  float trailing;
  float thickness;
};

constexpr std::array k_forearm{
    WingRib{0.000F, 0.026F, -0.036F, 0.0050F},
    WingRib{0.040F, 0.036F, -0.036F, 0.0042F},
    WingRib{k_bird_forearm_span, 0.042F, -0.032F, 0.0034F},
};

// The long feathers: swept back, and stepped along the trailing edge.
constexpr std::array k_hand{
    WingRib{0.000F, 0.042F, -0.032F, 0.0034F},
    WingRib{0.030F, 0.034F, -0.040F, 0.0026F},
    WingRib{0.038F, 0.030F, -0.031F, 0.0024F},
    WingRib{0.062F, 0.014F, -0.046F, 0.0018F},
    WingRib{0.070F, 0.008F, -0.036F, 0.0016F},
    WingRib{0.098F, -0.022F, -0.052F, 0.0008F},
};

auto grow_body() -> std::unique_ptr<Mesh> {
  constexpr std::size_t k_sides = 10U;
  std::vector<QVector3D> points;
  for (const BodyRing& ring : k_body) {
    for (std::size_t i = 0; i < k_sides; ++i) {
      float const angle = 2.0F * std::numbers::pi_v<float> * static_cast<float>(i) /
                          static_cast<float>(k_sides);
      points.emplace_back(std::cos(angle) * ring.half_width,
                          ring.y + (std::sin(angle) * ring.half_height),
                          ring.z);
    }
  }
  return loft(points, k_sides);
}

auto grow_wing(std::span<const WingRib> ribs) -> std::unique_ptr<Mesh> {
  std::vector<QVector3D> points;
  for (const WingRib& rib : ribs) {
    float const spar = rib.leading + ((rib.trailing - rib.leading) * 0.35F);
    points.emplace_back(rib.x, 0.0F, rib.leading);
    points.emplace_back(rib.x, -rib.thickness, spar);
    points.emplace_back(rib.x, 0.0F, rib.trailing);
    points.emplace_back(rib.x, rib.thickness, spar);
  }
  return loft(points, 4U);
}

} // namespace

auto bird_body_mesh() -> Mesh* {
  return Render::GL::SharedGeometryCache::instance().get_or_build(
      Render::GL::geometry_key("wildlife/bird_body"), &grow_body);
}

auto bird_forearm_mesh() -> Mesh* {
  return Render::GL::SharedGeometryCache::instance().get_or_build(
      Render::GL::geometry_key("wildlife/bird_forearm"),
      [] { return grow_wing(k_forearm); });
}

auto bird_hand_mesh() -> Mesh* {
  return Render::GL::SharedGeometryCache::instance().get_or_build(
      Render::GL::geometry_key("wildlife/bird_hand"), [] { return grow_wing(k_hand); });
}

} // namespace Render::Wildlife
