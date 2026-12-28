#pragma once

#include <QVector3D>

#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <vector>

#include "render/geom/mesh.h"

namespace Render::GL {

// In fractions of the finished height and radius. Follow the surface from
// foot to lip, then back down the inside of the mouth if it is open.
struct ProfileRing {
  float height;
  float radius;
};

template <std::size_t N>
auto turned_profile(const std::array<ProfileRing, N>& rings,
                    unsigned sides = 12,
                    bool cap_ends = true,
                    float v_offset = 0.0F) -> std::unique_ptr<Mesh> {
  static_assert(N >= 2);
  // Profiles carrying a material frame need both U=0 and U=1 at the seam.
  // Otherwise the last face interpolates backwards through the entire turn.
  unsigned const stride = sides + (v_offset != 0.0F ? 1U : 0U);
  std::vector<Vertex> vertices;
  std::vector<unsigned> indices;
  vertices.reserve(N * stride + 2 * sides + 2);
  indices.reserve(N * sides * 6);
  for (unsigned j = 0; j < N; ++j) {
    auto const [y, radius] = rings[j];
    auto const prev = rings[j == 0 ? 0 : j - 1];
    auto const next = rings[j + 1 == N ? j : j + 1];
    for (unsigned i = 0; i < stride; ++i) {
      float const u = static_cast<float>(i) / static_cast<float>(sides);
      float const a = i == sides ? 0.0F : 2.0F * std::numbers::pi_v<float> * u;
      float const c = std::cos(a);
      float const s = std::sin(a);
      float const dy = next.height - prev.height;
      auto const n = QVector3D(c * dy, prev.radius - next.radius, s * dy).normalized();
      vertices.push_back({{c * radius, y - 0.5F, s * radius},
                          {n.x(), n.y(), n.z()},
                          {u, y + v_offset}});
      if (j == 0 || i == sides) {
        continue;
      }
      // cylinder_between reverses the winding of the source mesh.
      unsigned const lo = (j - 1) * stride;
      unsigned const p = lo + i;
      unsigned const q = lo + (i + 1) % stride;
      indices.insert(indices.end(), {p, q, p + stride, p + stride, q, q + stride});
    }
  }

  if (!cap_ends) {
    return std::make_unique<Mesh>(vertices, indices);
  }

  // Split the normals at the flat sole and the recessed floor.
  for (bool top : {false, true}) {
    unsigned const first = top ? (N - 1) * stride : 0U;
    auto const centre = static_cast<unsigned>(vertices.size());
    auto const y = vertices[first].position[1];
    const std::array<float, 3> n{0, top ? 1.0F : -1.0F, 0};
    vertices.push_back({{0, y, 0}, n, {0.5F, y + 0.5F + v_offset}});
    for (unsigned i = 0; i < sides; ++i) {
      auto edge = vertices[first + i];
      edge.normal = n;
      vertices.push_back(edge);
      unsigned const p = centre + 1 + i;
      unsigned const q = centre + 1 + (i + 1) % sides;
      indices.insert(indices.end(), {centre, top ? p : q, top ? q : p});
    }
  }
  return std::make_unique<Mesh>(vertices, indices);
}

} // namespace Render::GL
