#include "sculpt.h"

#include <array>
#include <cmath>
#include <numbers>

namespace Render::GL::IronDragon {
namespace {
constexpr float k_pi = std::numbers::pi_v<float>;
}

auto Sculpt::vertex(V p, V n) -> unsigned {
  auto const i = static_cast<unsigned>(m_vertices.size());
  m_vertices.push_back({{p.x(), p.y(), p.z()}, {n.x(), n.y(), n.z()}, {}});
  return i;
}

void Sculpt::triangle(V a, V b, V c) {
  V const normal = V::crossProduct(b - a, c - a).normalized();
  m_indices.insert(m_indices.end(),
                   {vertex(a, normal), vertex(b, normal), vertex(c, normal)});
}

void Sculpt::sheet(V a, V b, V c) {
  triangle(a, b, c);
  triangle(a, c, b);
}

void Sculpt::join(unsigned start, int sides) {
  auto const n = static_cast<unsigned>(sides);
  for (unsigned i = 0; i < n; ++i) {
    unsigned const a = start + i;
    unsigned const b = start + (i + 1) % n;
    m_indices.insert(m_indices.end(), {a, b, b + n, a, b + n, a + n});
  }
}

void Sculpt::bead(V centre, V radii, int sides, int rings) {
  unsigned const bottom = vertex(centre - V{0, radii.y(), 0}, {0, -1, 0});
  unsigned const top = vertex(centre + V{0, radii.y(), 0}, {0, 1, 0});
  auto const n = static_cast<unsigned>(sides);
  for (int j = 1; j < rings; ++j) {
    auto const first = static_cast<unsigned>(m_vertices.size());
    float const phi = k_pi * (float(j) / rings - .5F);
    for (unsigned i = 0; i < n; ++i) {
      float const a = 2.F * k_pi * i / n;
      float const x = std::cos(phi) * std::cos(a);
      float const y = std::sin(phi);
      float const z = -std::cos(phi) * std::sin(a);
      vertex(centre + V{x * radii.x(), y * radii.y(), z * radii.z()},
             V{x / radii.x(), y / radii.y(), z / radii.z()}.normalized());
      unsigned const next = first + (i + 1) % n;
      if (j == 1) {
        m_indices.insert(m_indices.end(), {bottom, next, first + i});
      }
      if (j == rings - 1) {
        m_indices.insert(m_indices.end(), {top, first + i, next});
      }
    }
    if (j > 1) {
      join(first - n, sides);
    }
  }
}

void Sculpt::taper(V a, V b, float root, float tip, int sides) {
  curve(a, (a + b) * .5F, b, root, tip, 1, sides);
}

void Sculpt::curve(V a, V control, V b, float root, float tip, int steps, int sides) {
  // Transport the first radial axis along the curve to keep a horn from
  // twisting from one section to the next as its tangent goes vertical.
  auto const n = static_cast<unsigned>(sides);
  V axis{1, 0, 0};
  for (int j = 0; j <= steps; ++j) {
    float const t = float(j) / steps;
    V const left = a + (control - a) * t;
    V const right = control + (b - control) * t;
    V const centre = left + (right - left) * t;
    V const tangent = (right - left).normalized();
    if (std::abs(V::dotProduct(axis, tangent)) > .97F) {
      axis = std::abs(tangent.y()) < .9F ? V{0, 1, 0} : V{0, 0, 1};
    }
    V const up = V::crossProduct(tangent, axis).normalized();
    axis = V::crossProduct(up, tangent);
    float const radius = root + (tip - root) * t;
    float const slope = (root - tip) / (2.F * (right - left).length());
    auto const first = static_cast<unsigned>(m_vertices.size());
    for (unsigned i = 0; i < n; ++i) {
      float const angle = 2.F * k_pi * i / n;
      V const normal = axis * std::cos(angle) + up * std::sin(angle);
      vertex(centre + normal * radius, (normal + tangent * slope).normalized());
    }
    if (j > 0) {
      join(first - n, sides);
    }
    if (j == 0 || j == steps) {
      for (unsigned i = 1; i + 1 < n; ++i) {
        unsigned const x = first + i;
        m_indices.insert(m_indices.end(),
                         {first, j == 0 ? x + 1 : x, j == 0 ? x : x + 1});
      }
    }
  }
}

void Sculpt::loft(std::initializer_list<Section> sections) {
  constexpr std::array<float, 8> x{1, .77F, 0, -.77F, -1, -.72F, 0, .72F};
  constexpr std::array<float, 8> y{0, .70F, 1, .70F, 0, -.85F, -1, -.85F};
  auto point = [&](Section r, unsigned i) {
    return V{x[i] * r.width, r.y + y[i] * r.height, r.z};
  };
  auto const first = *sections.begin();
  auto const last = *(sections.end() - 1);
  for (unsigned i = 0; i < x.size(); ++i) {
    auto const j = (i + 1) % x.size();
    triangle({0, first.y, first.z}, point(first, j), point(first, i));
    triangle({0, last.y, last.z}, point(last, i), point(last, j));
    auto prev = first;
    for (auto r = sections.begin() + 1; r != sections.end(); ++r) {
      triangle(point(prev, i), point(prev, j), point(*r, j));
      triangle(point(prev, i), point(*r, j), point(*r, i));
      prev = *r;
    }
  }
}

void Sculpt::attach(Joint& joint, V colour, int material) const {
  if (!m_indices.empty()) {
    joint.push_back({std::make_unique<Mesh>(m_vertices, m_indices), colour, material});
  }
}
} // namespace Render::GL::IronDragon
