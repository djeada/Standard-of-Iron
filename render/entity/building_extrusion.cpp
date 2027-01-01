#include "render/entity/building_extrusion.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <numeric>
#include <utility>

#include "render/geom/mesh.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {
namespace {

// Edges that meet more gently than this belong to one curve.
constexpr float k_curve_cosine = 0.80F;

auto cross(const QVector2D& a, const QVector2D& b) -> float {
  return (a.x() * b.y()) - (a.y() * b.x());
}

auto signed_area(const BuildingOutline& outline) -> float {
  float twice = 0.0F;
  for (std::size_t i = 0; i < outline.size(); ++i) {
    twice += cross(outline[i], outline[(i + 1) % outline.size()]);
  }
  return twice * 0.5F;
}

// Cuts one ear after the other off a simple polygon that goes round to the left.
auto triangles_of(const BuildingOutline& outline)
    -> std::vector<std::array<std::size_t, 3>> {
  std::vector<std::size_t> left(outline.size());
  std::iota(left.begin(), left.end(), std::size_t{0});
  std::vector<std::array<std::size_t, 3>> triangles;
  const auto corner = [&](std::size_t at) {
    const std::size_t n = left.size();
    return std::array{left[(at + n - 1) % n], left[at], left[(at + 1) % n]};
  };
  const auto turn = [&](const std::array<std::size_t, 3>& t) {
    return cross(outline[t[1]] - outline[t[0]], outline[t[2]] - outline[t[1]]);
  };
  const auto is_ear = [&](const std::array<std::size_t, 3>& t) {
    if (turn(t) <= 0.0F) {
      return false;
    }
    return std::none_of(left.begin(), left.end(), [&](std::size_t other) {
      if (other == t[0] || other == t[1] || other == t[2]) {
        return false;
      }
      const QVector2D& p = outline[other];
      for (std::size_t i = 0; i < 3; ++i) {
        const QVector2D& a = outline[t[i]];
        if (cross(outline[t[(i + 1) % 3]] - a, p - a) < 0.0F) {
          return false;
        }
      }
      return true;
    });
  };
  while (left.size() > 3) {
    std::size_t ear = left.size();
    float best = std::numeric_limits<float>::max();
    for (std::size_t at = 0; at < left.size(); ++at) {
      const auto t = corner(at);
      // The shortest cut first, so that a long wall is not split into slivers.
      const float cut = (outline[t[2]] - outline[t[0]]).lengthSquared();
      if (cut < best && is_ear(t)) {
        best = cut;
        ear = at;
      }
    }
    if (ear == left.size()) {
      // Only points on one straight line are left; the flattest of them says nothing.
      ear = 0;
      for (std::size_t at = 1; at < left.size(); ++at) {
        if (std::abs(turn(corner(at))) < std::abs(turn(corner(ear)))) {
          ear = at;
        }
      }
    } else {
      triangles.push_back(corner(ear));
    }
    left.erase(left.begin() + static_cast<std::ptrdiff_t>(ear));
  }
  triangles.push_back(corner(1));
  return triangles;
}

struct Corner {
  QVector2D in;  // the way out of the edge that ends here
  QVector2D out; // the way out of the edge that begins here
  bool smooth{false};
};

// How far the outline may shrink before one of its edges has gone.
auto room_to_shrink(const BuildingOutline& outline,
                    const std::vector<Corner>& corners) -> float {
  const auto eaten = [&](std::size_t i) {
    const Corner& c = corners[i];
    const float turned = cross(c.in, c.out);
    const float half_angle = 1.0F + QVector2D::dotProduct(c.in, c.out);
    return turned > 0.0F ? turned / std::max(half_angle, 0.05F) : 0.0F;
  };
  float room = std::numeric_limits<float>::max();
  for (std::size_t i = 0; i < outline.size(); ++i) {
    const std::size_t next = (i + 1) % outline.size();
    const float taken = eaten(i) + eaten(next);
    if (taken > 1.0e-4F) {
      room = std::min(room, 0.45F * (outline[next] - outline[i]).length() / taken);
    }
  }
  return room;
}

class Extrusion {
public:
  Extrusion(BuildingOutline outline,
            int axis,
            const QVector3D& half,
            float bevel,
            float mitre)
      : m_outline(std::move(outline))
      , m_axes(extrusion_axes(axis))
      , m_half(half)
      , m_depth(half[m_axes.along])
      , m_mitre(mitre) {
    find_corners();
    bevel = std::min({bevel, room_to_shrink(m_outline, m_corners), m_depth * 0.25F});
    if (bevel < 0.0015F || mitre != 0.0F) {
      bevel = 0.0F;
    }
    add_mantle(m_depth - bevel);
    BuildingOutline face = m_outline;
    if (bevel > 0.0F) {
      for (std::size_t i = 0; i < face.size(); ++i) {
        const Corner& c = m_corners[i];
        const QVector2D both = c.in + c.out;
        face[i] -= both * (2.0F * bevel / std::max(both.lengthSquared(), 0.5F));
      }
      add_worn_edge(face, bevel);
    }
    add_ends(face);
  }

  [[nodiscard]] auto mesh() const -> std::unique_ptr<Mesh> {
    return std::make_unique<Mesh>(m_vertices, m_indices);
  }

private:
  void find_corners() {
    const std::size_t n = m_outline.size();
    m_corners.resize(n);
    const auto way_out = [&](std::size_t from) {
      const QVector2D edge = (m_outline[(from + 1) % n] - m_outline[from]).normalized();
      return QVector2D(edge.y(), -edge.x());
    };
    for (std::size_t i = 0; i < n; ++i) {
      Corner& corner = m_corners[i];
      corner.in = way_out((i + n - 1) % n);
      corner.out = way_out(i);
      corner.smooth = QVector2D::dotProduct(corner.in, corner.out) > k_curve_cosine;
    }
  }

  [[nodiscard]] auto normal_at(std::size_t corner, bool leaving) const -> QVector2D {
    const Corner& c = m_corners[corner];
    if (c.smooth) {
      return (c.in + c.out).normalized();
    }
    return leaving ? c.out : c.in;
  }

  auto vertex(const QVector2D& at,
              float along,
              const QVector2D& normal,
              float normal_along) -> unsigned int {
    QVector3D point;
    QVector3D way;
    point[m_axes.across] = at.x();
    point[m_axes.up] = at.y();
    const float cut =
        m_mitre == 0.0F ? 0.0F : m_half[m_axes.across] - (m_mitre * at.x());
    point[m_axes.along] = along - std::copysign(cut, along);
    way[m_axes.across] = normal.x();
    way[m_axes.up] = normal.y();
    way[m_axes.along] = normal_along;
    // Stretched to its size, a normal comes out divided by that size.
    way = (way * m_half).normalized();
    point = point / m_half;
    m_vertices.push_back({{point.x(), point.y(), point.z()},
                          {way.x(), way.y(), way.z()},
                          {(point.x() + 1.0F) * 0.5F, (point.z() + 1.0F) * 0.5F}});
    return static_cast<unsigned int>(m_vertices.size() - 1U);
  }

  void triangle(unsigned int a, unsigned int b, unsigned int c) {
    // Judged at its true size: squeezed into the unit box, a facet that leans may seem
    // to look the other way.
    const auto at = [&](unsigned int i) {
      const auto& p = m_vertices[i].position;
      return QVector3D(p[0], p[1], p[2]) * m_half;
    };
    const auto& n = m_vertices[a].normal;
    const QVector3D out = QVector3D(n[0], n[1], n[2]) / m_half;
    const QVector3D facing = QVector3D::crossProduct(at(b) - at(a), at(c) - at(a));
    if (QVector3D::dotProduct(facing, out) < 0.0F) {
      std::swap(b, c);
    }
    m_indices.insert(m_indices.end(), {a, b, c});
  }

  void add_mantle(float reach) {
    const std::size_t n = m_outline.size();
    for (std::size_t i = 0; i < n; ++i) {
      const std::size_t next = (i + 1) % n;
      const QVector2D from = normal_at(i, true);
      const QVector2D to = normal_at(next, false);
      const unsigned int a = vertex(m_outline[i], -reach, from, 0.0F);
      const unsigned int b = vertex(m_outline[next], -reach, to, 0.0F);
      const unsigned int c = vertex(m_outline[next], reach, to, 0.0F);
      const unsigned int d = vertex(m_outline[i], reach, from, 0.0F);
      triangle(a, b, c);
      triangle(a, c, d);
    }
  }

  void add_worn_edge(const BuildingOutline& face, float bevel) {
    const std::size_t n = m_outline.size();
    for (const float end : {-1.0F, 1.0F}) {
      for (std::size_t i = 0; i < n; ++i) {
        const std::size_t next = (i + 1) % n;
        const QVector2D from = normal_at(i, true);
        const QVector2D to = normal_at(next, false);
        const float edge = end * (m_depth - bevel);
        const unsigned int a = vertex(m_outline[i], edge, from, end);
        const unsigned int b = vertex(m_outline[next], edge, to, end);
        const unsigned int c = vertex(face[next], end * m_depth, to, end);
        const unsigned int d = vertex(face[i], end * m_depth, from, end);
        triangle(a, b, c);
        triangle(a, c, d);
      }
    }
  }

  void add_ends(const BuildingOutline& face) {
    const auto triangles = triangles_of(face);
    for (const float end : {-1.0F, 1.0F}) {
      const auto base = static_cast<unsigned int>(m_vertices.size());
      for (const QVector2D& point : face) {
        vertex(point, end * m_depth, {}, end);
      }
      for (const auto& t : triangles) {
        triangle(base + static_cast<unsigned int>(t[0]),
                 base + static_cast<unsigned int>(t[1]),
                 base + static_cast<unsigned int>(t[2]));
      }
    }
  }

  BuildingOutline m_outline;
  ExtrusionAxes m_axes;
  QVector3D m_half;
  float m_depth;
  float m_mitre;
  std::vector<Corner> m_corners;
  std::vector<Vertex> m_vertices;
  std::vector<unsigned int> m_indices;
};

} // namespace

auto building_extrusion_mesh(const BuildingOutline& outline,
                             int axis,
                             const QVector3D& half,
                             float bevel,
                             float mitre) -> Mesh* {
  std::uint64_t variant = 1469598103934665603ULL;
  const auto mix = [&variant](float value) {
    // The builder uses the original coordinates. Rounding just the key
    // made the first outline requested decide the shape of nearby profiles.
    variant ^= std::bit_cast<std::uint32_t>(value);
    variant *= 1099511628211ULL;
  };
  mix(static_cast<float>(axis));
  mix(bevel);
  mix(mitre);
  for (int i = 0; i < 3; ++i) {
    mix(half[i]);
  }
  for (const QVector2D& point : outline) {
    mix(point.x());
    mix(point.y());
  }
  return SharedGeometryCache::instance().get_or_build(
      geometry_key("building/extrusion", variant), [&] {
        const ExtrusionAxes axes = extrusion_axes(axis);
        BuildingOutline finished = outline;
        for (QVector2D& point : finished) {
          point *= QVector2D(half[axes.across], half[axes.up]);
        }
        if (signed_area(finished) < 0.0F) {
          std::reverse(finished.begin(), finished.end());
        }
        return Extrusion(std::move(finished), axis, half, bevel, mitre).mesh();
      });
}

} // namespace Render::GL
