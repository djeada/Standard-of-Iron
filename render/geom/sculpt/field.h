#pragma once

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <span>

// The solids a carved figure is made of, written as distances: negative inside
// the stone, positive outside, in model units. Joining two of them with a soft
// edge is what makes an arm grow out of a sleeve instead of stopping at it.
namespace Render::GL::Sculpt {

using Field = std::function<float(const QVector3D&)>;

inline constexpr float k_far = 1.0e6F;

// Qt's own length() goes through hypot, which is several times slower and
// guards against overflow that cannot happen a few units from the origin.
[[nodiscard]] inline auto length_of(const QVector3D& v) noexcept -> float {
  return std::sqrt((v.x() * v.x()) + (v.y() * v.y()) + (v.z() * v.z()));
}

[[nodiscard]] inline auto unit(const QVector3D& v) noexcept -> QVector3D {
  float const length = length_of(v);
  return length > 1.0e-8F ? v / length : QVector3D(0.0F, 1.0F, 0.0F);
}

[[nodiscard]] inline auto mix(float a, float b, float t) noexcept -> float {
  return a + ((b - a) * t);
}

[[nodiscard]] inline auto ramp(float edge0, float edge1, float x) noexcept -> float {
  float const t = std::clamp((x - edge0) / (edge1 - edge0), 0.0F, 1.0F);
  return t * t * (3.0F - (2.0F * t));
}

// Union, difference and intersection whose seams are rounded over `soft`.
[[nodiscard]] inline auto fuse(float a, float b, float soft) noexcept -> float {
  float const h = std::max(soft - std::abs(a - b), 0.0F) / soft;
  return std::min(a, b) - (h * h * h * soft * (1.0F / 6.0F));
}

[[nodiscard]] inline auto overlap(float a, float b, float soft) noexcept -> float {
  return -fuse(-a, -b, soft);
}

[[nodiscard]] inline auto
cut_away(float solid, float tool, float soft) noexcept -> float {
  return -fuse(-solid, tool, soft);
}

[[nodiscard]] inline auto
ball(const QVector3D& p, const QVector3D& centre, float radius) noexcept -> float {
  return length_of(p - centre) - radius;
}

[[nodiscard]] inline auto egg(const QVector3D& p,
                              const QVector3D& centre,
                              const QVector3D& radii) noexcept -> float {
  QVector3D const q = p - centre;
  QVector3D const a(q.x() / radii.x(), q.y() / radii.y(), q.z() / radii.z());
  QVector3D const b(a.x() / radii.x(), a.y() / radii.y(), a.z() / radii.z());
  float const outer = length_of(a);
  float const slope = length_of(b);
  if (slope < 1.0e-6F) {
    return -std::min({radii.x(), radii.y(), radii.z()});
  }
  return outer * (outer - 1.0F) / slope;
}

// How far along a-b the nearest point lies, 0 at a and 1 at b.
[[nodiscard]] inline auto
along(const QVector3D& p, const QVector3D& a, const QVector3D& b) noexcept -> float {
  QVector3D const ab = b - a;
  float const t = QVector3D::dotProduct(p - a, ab) /
                  std::max(QVector3D::dotProduct(ab, ab), 1.0e-9F);
  return std::clamp(t, 0.0F, 1.0F);
}

// A round limb that tapers from one joint to the next.
[[nodiscard]] inline auto limb(const QVector3D& p,
                               const QVector3D& a,
                               const QVector3D& b,
                               float radius_a,
                               float radius_b) noexcept -> float {
  float const t = along(p, a, b);
  return length_of(p - (a + ((b - a) * t))) - mix(radius_a, radius_b, t);
}

[[nodiscard]] inline auto block(const QVector3D& p,
                                const QVector3D& centre,
                                const QVector3D& half,
                                float rounding) noexcept -> float {
  QVector3D const q = p - centre;
  float const x = std::abs(q.x()) - half.x() + rounding;
  float const y = std::abs(q.y()) - half.y() + rounding;
  float const z = std::abs(q.z()) - half.z() + rounding;
  float const outside =
      length_of({std::max(x, 0.0F), std::max(y, 0.0F), std::max(z, 0.0F)});
  return outside + std::min(std::max({x, y, z}), 0.0F) - rounding;
}

// A ring lying in the plane through `centre` whose normal is `axis`.
[[nodiscard]] inline auto ring(const QVector3D& p,
                               const QVector3D& centre,
                               const QVector3D& axis,
                               float radius,
                               float thickness) noexcept -> float {
  QVector3D const q = p - centre;
  float const lift = QVector3D::dotProduct(q, axis);
  float const reach = length_of(q - (axis * lift)) - radius;
  return std::sqrt((reach * reach) + (lift * lift)) - thickness;
}

// A turned and moved set of axes, for shapes easier to describe upright.
struct Pose {
  QVector3D origin;
  QVector3D x{1.0F, 0.0F, 0.0F};
  QVector3D y{0.0F, 1.0F, 0.0F};
  QVector3D z{0.0F, 0.0F, 1.0F};

  [[nodiscard]] auto local(const QVector3D& p) const noexcept -> QVector3D {
    QVector3D const q = p - origin;
    return {QVector3D::dotProduct(q, x),
            QVector3D::dotProduct(q, y),
            QVector3D::dotProduct(q, z)};
  }

  [[nodiscard]] auto world(const QVector3D& p) const noexcept -> QVector3D {
    return origin + (x * p.x()) + (y * p.y()) + (z * p.z());
  }
};

// Looks along `forward` with `up` as near to upright as that allows.
[[nodiscard]] inline auto facing(const QVector3D& origin,
                                 const QVector3D& forward,
                                 const QVector3D& up) noexcept -> Pose {
  Pose pose;
  pose.origin = origin;
  pose.x = unit(forward);
  pose.z = unit(QVector3D::crossProduct(pose.x, up));
  pose.y = QVector3D::crossProduct(pose.z, pose.x);
  return pose;
}

// The same the other way round: y runs exactly along `up`, and `forward` gives.
[[nodiscard]] inline auto along_axis(const QVector3D& origin,
                                     const QVector3D& up,
                                     const QVector3D& forward) noexcept -> Pose {
  Pose pose;
  pose.origin = origin;
  pose.y = unit(up);
  pose.z = unit(QVector3D::crossProduct(forward, pose.y));
  pose.x = QVector3D::crossProduct(pose.y, pose.z);
  return pose;
}

template <std::size_t N>
using Path = std::array<QVector3D, N>;

// Points along the curve that leaves `a` towards `bend` and arrives at `b`.
template <std::size_t N>
[[nodiscard]] auto
bend(const QVector3D& a, const QVector3D& bend, const QVector3D& b) -> Path<N> {
  Path<N> path;
  for (std::size_t i = 0; i < N; ++i) {
    float const t = static_cast<float>(i) / static_cast<float>(N - 1);
    path[i] = (a * ((1.0F - t) * (1.0F - t))) + (bend * (2.0F * t * (1.0F - t))) +
              (b * (t * t));
  }
  return path;
}

// A roll of cloth or a tail that follows a path.
[[nodiscard]] inline auto cord(const QVector3D& p,
                               std::span<const QVector3D> path,
                               float radius_a,
                               float radius_b) noexcept -> float {
  float nearest = k_far;
  auto const pieces = static_cast<float>(path.size() - 1);
  for (std::size_t i = 0; i + 1 < path.size(); ++i) {
    auto const step = static_cast<float>(i);
    nearest = std::min(nearest,
                       limb(p,
                            path[i],
                            path[i + 1],
                            mix(radius_a, radius_b, step / pieces),
                            mix(radius_a, radius_b, (step + 1.0F) / pieces)));
  }
  return nearest;
}

// One level of a garment or a body: an ellipse at a height.
struct Girth {
  float y{0.0F};
  float half_x{0.0F};
  float half_z{0.0F};
  float centre_x{0.0F};
  float centre_z{0.0F};
};

struct GirthAt {
  float half_x;
  float half_z;
  float centre_x;
  float centre_z;
};

[[nodiscard]] inline auto girth_at(std::span<const Girth> levels,
                                   float y) noexcept -> GirthAt {
  std::size_t above = 1;
  while (above + 1 < levels.size() && levels[above].y < y) {
    ++above;
  }
  Girth const& a = levels[above - 1];
  Girth const& b = levels[above];
  float const t = ramp(a.y, b.y, y);
  return {mix(a.half_x, b.half_x, t),
          mix(a.half_z, b.half_z, t),
          mix(a.centre_x, b.centre_x, t),
          mix(a.centre_z, b.centre_z, t)};
}

// Where a point sits round a draped column: the bearing (0 ahead, positive to
// the figure's right), and the distance to the smooth cloth before any fold.
struct Drape {
  float bearing;
  float distance;
};

[[nodiscard]] inline auto drape(const QVector3D& p,
                                std::span<const Girth> levels) noexcept -> Drape {
  GirthAt const g = girth_at(levels, p.y());
  float const x = p.x() - g.centre_x;
  float const z = p.z() - g.centre_z;
  float const u = x / g.half_x;
  float const v = z / g.half_z;
  float const outer = std::sqrt((u * u) + (v * v));
  float const slope =
      std::sqrt(((u / g.half_x) * (u / g.half_x)) + ((v / g.half_z) * (v / g.half_z)));
  float const side =
      slope > 1.0e-6F ? outer * (outer - 1.0F) / slope : -std::min(g.half_x, g.half_z);
  float const cap = std::max(levels.front().y - p.y(), p.y() - levels.back().y);
  return {std::atan2(v, u), std::max(side, cap)};
}

// The cross-section of hanging cloth: wide rounded ridges between narrow
// grooves, 0 at the bottom of a groove and 1 along a ridge.
[[nodiscard]] inline auto pleat(float phase) noexcept -> float {
  float const wave = std::abs(std::sin(phase * 0.5F));
  return wave * 1.22F / (wave + 0.22F);
}

// Broken stone: a lumpy value between -1 and 1 to add to a clean cut.
[[nodiscard]] inline auto rubble(const QVector3D& p) noexcept -> float {
  float const broad = std::sin((p.x() * 24.0F) + (p.y() * 13.0F) + 0.4F) +
                      std::sin((p.y() * 27.0F) - (p.z() * 16.0F) + 1.9F) +
                      std::sin((p.z() * 23.0F) + (p.x() * 14.0F) + 3.1F);
  float const fine = std::sin((p.x() * 57.0F) - (p.z() * 31.0F) + 0.9F) +
                     std::sin((p.y() * 61.0F) + (p.x() * 26.0F) + 2.6F) +
                     std::sin((p.z() * 53.0F) + (p.y() * 37.0F) + 4.4F);
  return (broad * 0.23F) + (fine * 0.10F);
}

} // namespace Render::GL::Sculpt
