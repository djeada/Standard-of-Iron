#pragma once

#include <QVector3D>

#include <cmath>
#include <memory>
#include <vector>

#include "render/entity/building_archetype_desc.h"
#include "render/geom/shared_geometry_cache.h"

namespace Render::GL {

// A rosette of folded leaves. A triangular section gives the two faces of
// the fold different light, with a closed underside for silhouettes.
inline auto garden_herbs() -> Mesh* {
  static auto* mesh = SharedGeometryCache::instance().get_or_build(
      geometry_key("home/herbs"), [] {
        std::vector<Vertex> vertices;
        std::vector<unsigned> indices;
        auto const face = [&](QVector3D a, QVector3D b, QVector3D c) {
          auto const n = QVector3D::crossProduct(c - a, b - a).normalized();
          for (auto v : {a, b, c}) {
            indices.push_back(static_cast<unsigned>(vertices.size()));
            vertices.push_back({{v.x(), v.y(), v.z()},
                                {n.x(), n.y(), n.z()},
                                {v.x(), v.y() + .5F}});
          }
        };
        const QVector3D up(0, 1, 0);
        const QVector3D root(0, -.5F, 0);
        for (int i = 0; i < 10; ++i) {
          float const angle = 2.4F * i;
          QVector3D const out(std::cos(angle), 0, std::sin(angle));
          QVector3D const side = QVector3D::crossProduct(up, out);
          float const extent = 1.F - .095F * i;
          float const rise = .37F + .07F * i;
          auto const tip = root + out * extent + up * rise;
          auto const mid = root + out * (.41F * extent) + up * (.68F * rise);
          auto const ridge = mid - out * .115F + up * .032F;
          auto const left = mid - side * .235F;
          auto const right = mid + side * .235F;
          for (bool lower : {false, true}) {
            auto const point = lower ? root : tip;
            auto const a = lower ? right : left;
            auto const b = lower ? left : right;
            face(point, a, ridge);
            face(point, ridge, b);
            face(point, b, a);
          }
        }
        return std::make_unique<Mesh>(vertices, indices);
      });
  return mesh;
}

} // namespace Render::GL
