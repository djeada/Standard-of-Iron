#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cstddef>

#include "render/geom/detail_view.h"
#include "render/geom/mesh.h"

namespace Render::GL {

// The version to draw a mesh in that stands at `at`, with its axes made as long as `x`,
// `y` and `z`.
[[nodiscard]] inline auto detail_level_of(const Mesh& mesh,
                                          const DetailView& detail,
                                          const QVector3D& x,
                                          const QVector3D& y,
                                          const QVector3D& z,
                                          const QVector3D& at) -> std::size_t {
  if (mesh.levels().count() < 2U) {
    return 0U;
  }
  const float around = std::max(x.length(), z.length());
  const float overall = std::max(around, y.length());
  return mesh.levels().within(
      detail.allowed_error(at,
                           mesh.bounds_radius() * overall,
                           mesh.coarser().about_axis ? around : overall));
}

[[nodiscard]] inline auto detail_level_of(const Mesh& mesh,
                                          const DetailView& detail,
                                          const QMatrix4x4& model) -> std::size_t {
  return detail_level_of(mesh,
                         detail,
                         model.column(0).toVector3D(),
                         model.column(1).toVector3D(),
                         model.column(2).toVector3D(),
                         model.column(3).toVector3D());
}

} // namespace Render::GL
