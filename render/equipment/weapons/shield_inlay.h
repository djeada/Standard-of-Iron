#pragma once

#include <QVector2D>
#include <QVector3D>

#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "render/geom/mesh.h"

namespace Render::GL {

// Lay a ribbon of paint or metal against the shield's own curved surface.
// The projector returns a point on the front, in the shield's local space.
class ShieldInlay {
public:
  using Edge = std::array<QVector2D, 2>;
  using Project = std::function<QVector3D(float, float)>;

  explicit ShieldInlay(Project project)
      : m_project(std::move(project)) {}

  template <typename CrossSection>
  void strip(int segments, CrossSection section) {
    auto const first = static_cast<unsigned int>(m_vertices.size());
    for (int i = 0; i <= segments; ++i) {
      auto const edge = section(static_cast<float>(i) / static_cast<float>(segments));
      vertex(edge[0]);
      vertex(edge[1]);
      if (i > 0) {
        auto const next = first + 2U * static_cast<unsigned int>(i);
        face(next - 2, next - 1, next);
        face(next, next - 1, next + 1);
      }
    }
  }

  [[nodiscard]] auto mesh() const -> std::unique_ptr<Mesh> {
    return std::make_unique<Mesh>(m_vertices, m_indices);
  }

private:
  void vertex(QVector2D p) {
    float const x = p.x();
    float const y = p.y();
    auto const v = m_project(x, y);
    constexpr float step = 0.001F;
    auto const n = QVector3D::crossProduct(
                       (m_project(x + step, y) - m_project(x - step, y)) / step,
                       (m_project(x, y + step) - m_project(x, y - step)) / step)
                       .normalized();
    m_vertices.push_back({{v.x(), v.y(), v.z()}, {n.x(), n.y(), n.z()}, {x, y}});
  }

  void face(unsigned int a, unsigned int b, unsigned int c) {
    auto const& p = m_vertices[a].position;
    auto const& q = m_vertices[b].position;
    auto const& r = m_vertices[c].position;
    float const area = (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0]);
    if (std::abs(area) < 1.e-9F) {
      return;
    }
    if (area < 0.0F) {
      std::swap(b, c);
    }
    m_indices.insert(m_indices.end(), {a, b, c});
  }

  Project m_project;
  std::vector<Vertex> m_vertices;
  std::vector<unsigned int> m_indices;
};

} // namespace Render::GL
