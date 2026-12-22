#include <QDebug>
#include <QOpenGLContext>
#include <QString>
#include <qglobal.h>
#include <qopenglcontext.h>
#include <qopenglext.h>
#include <qstringliteral.h>
#include <qvectornd.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <utility>
#include <vector>

#include "render/backend/mesh_buffers.h"
#include "render/backend/static_mesh_upload.h"
#include "render/backend/vegetation_pipeline.h"
#include "render/geom/props/dead_tree_mesh.h"
#include "render/geom/props/iron_ore_mesh.h"
#include "render/geom/props/prop_mesh_builder.h"
#include "render/geom/props/ring_loft_builder.h"
#include "render/geom/props/tree_mesh.h"
#include "render/gl/platform_gl.h"
#include "render/gl/render_constants.h"
#include "render/gl/shader_cache.h"

namespace Render::GL::BackendPipelines {

using namespace Render::GL::VertexAttrib;
using namespace Render::GL::ComponentCount;
using namespace Render::GL::Geometry;

constexpr GLuint k_foliage_position_location = 0;
constexpr GLuint k_foliage_tex_coord_location = 1;
constexpr GLuint k_foliage_normal_location = 2;

constexpr std::array<GLuint, 3> k_foliage_instance_locations{3, 4, 5};

constexpr std::array<GLuint, 3> k_stone_instance_locations{2, 3, 4};

void VegetationPipeline::initialize_stone_pipeline() {
  initializeOpenGLFunctions();
  m_stone_mesh.reset();

  struct StoneVertex {
    QVector3D position;
    QVector3D normal;
  };

  using F = StoneVertex;
  std::vector<F> verts;
  std::vector<uint16_t> idx;

  constexpr int k_n = 12;
  constexpr float k_tau = 6.28318530F;
  constexpr int k_rings = 7;

  constexpr float k_radial_jitter = 0.11F;
  constexpr float k_y_jitter = 0.030F;

  constexpr float k_apex_offset_x = -0.16F;
  constexpr float k_apex_height = 0.70F;
  constexpr float k_apex_offset_z = 0.06F;

  auto jitter = [](int ring, int vertex, int salt) -> float {
    uint32_t hash = static_cast<uint32_t>(ring + 1) * 0x9E3779B9U ^
                    static_cast<uint32_t>(vertex + 1) * 0x85EBCA6BU ^
                    static_cast<uint32_t>(salt + 1) * 0xC2B2AE35U;
    hash ^= hash >> 15;
    hash *= 0x27D4EB2FU;
    hash ^= hash >> 13;
    return static_cast<float>(hash & 0xFFFFU) / 65535.0F;
  };

  struct Ring {
    float y;
    float radius;
    float phase;
    float sx;
    float sz;
    float cx;
    float cz;
  };
  const Ring rings[] = {
      {-0.07F, 0.37F, 0.08F, 1.10F, 1.01F, 0.00F, 0.00F},
      {0.05F, 0.45F, 0.05F, 1.11F, 0.99F, 0.01F, 0.00F},
      {0.17F, 0.48F, 0.03F, 1.13F, 0.98F, 0.00F, 0.01F},
      {0.28F, 0.46F, 0.04F, 1.12F, 0.99F, -0.03F, 0.02F},
      {0.42F, 0.40F, 0.06F, 1.09F, 1.01F, -0.07F, 0.04F},
      {0.52F, 0.34F, 0.06F, 1.11F, 0.94F, -0.10F, 0.05F},
      {0.59F, 0.28F, 0.07F, 1.09F, 0.89F, -0.11F, 0.06F},
  };
  static_assert(std::size(rings) == static_cast<std::size_t>(k_rings));

  QVector3D ring_pts[k_rings][k_n];
  for (int ri = 0; ri < k_rings; ++ri) {
    const Ring& r = rings[ri];
    for (int i = 0; i < k_n; ++i) {
      float const t = static_cast<float>(i) / k_n;
      float const angle_jitter = (jitter(ri, i, 3) - 0.5F) * (k_tau / k_n) * 0.55F;
      float const angle = t * k_tau + r.phase + angle_jitter;

      float const perturb = 1.0F + k_radial_jitter * (jitter(ri, i, 1) - 0.5F) * 2.0F;
      float const rx = r.radius * perturb * r.sx * std::cos(angle);
      float const rz = r.radius * perturb * r.sz * std::sin(angle);

      // The upper ledge dips towards one broken face.
      float const crown_dip = ri >= 4 ? 0.24F * rx : 0.0F;
      float const ry = r.y - crown_dip + k_y_jitter * (jitter(ri, i, 2) - 0.5F) * 2.0F;
      ring_pts[ri][i] = QVector3D(rx + r.cx, ry, rz + r.cz);
    }
  }

  auto emit_tri = [&](const QVector3D& a, const QVector3D& b, const QVector3D& c) {
    QVector3D n = QVector3D::crossProduct(c - a, b - a);
    if (n.lengthSquared() > 1.0e-8F) {
      n.normalize();
    } else {
      n = QVector3D(0.0F, 1.0F, 0.0F);
    }
    auto base = static_cast<uint16_t>(verts.size());
    verts.push_back({a, n});
    verts.push_back({b, n});
    verts.push_back({c, n});
    idx.push_back(base);
    idx.push_back(uint16_t(base + 2));
    idx.push_back(uint16_t(base + 1));
  };

  auto emit_quad = [&](const QVector3D& a,
                       const QVector3D& b,
                       const QVector3D& c,
                       const QVector3D& d) {
    if ((c - a).lengthSquared() <= (d - b).lengthSquared()) {
      emit_tri(a, b, c);
      emit_tri(a, c, d);
    } else {
      emit_tri(a, b, d);
      emit_tri(b, c, d);
    }
  };

  for (int ri = 0; ri < k_rings - 1; ++ri) {
    for (int i = 0; i < k_n; ++i) {
      int const next = (i + 1) % k_n;

      const QVector3D& a = ring_pts[ri][i];
      const QVector3D& b = ring_pts[ri][next];
      const QVector3D& c = ring_pts[ri + 1][next];
      const QVector3D& d = ring_pts[ri + 1][i];
      emit_quad(a, b, c, d);
    }
  }

  QVector3D const apex(k_apex_offset_x, k_apex_height, k_apex_offset_z);
  for (int i = 0; i < k_n; ++i) {
    int const next = (i + 1) % k_n;
    emit_tri(ring_pts[k_rings - 1][i], ring_pts[k_rings - 1][next], apex);
  }

  QVector3D const bot_center(0.0F, -0.09F, 0.0F);
  for (int i = 0; i < k_n; ++i) {
    int const next = (i + 1) % k_n;

    emit_tri(ring_pts[0][next], ring_pts[0][i], bot_center);
  }

  constexpr std::array<VertexAttributeLayout, 2> k_stone_attributes{{
      {k_foliage_position_location, vec3, offsetof(StoneVertex, position)},
      {1, vec3, offsetof(StoneVertex, normal)},
  }};
  upload_static_instanced_mesh(*this,
                               m_stone_mesh,
                               verts.data(),
                               verts.size(),
                               sizeof(StoneVertex),
                               k_stone_attributes,
                               idx.data(),
                               idx.size(),
                               k_stone_instance_locations);
}

void VegetationPipeline::initialize_plant_pipeline() {
  initializeOpenGLFunctions();
  m_plant_mesh.reset();

  struct PlantVertex {
    QVector3D position;
    QVector2D tex_coord;
    QVector3D normal;
  };

  constexpr float k_c60 = 0.2500F;
  constexpr float k_s60 = 0.4330F;
  const PlantVertex plant_vertices[] = {

      {{-0.5F, 0.0F, 0.0F}, {0.0F, 0.0F}, {0.0F, 0.0F, 1.0F}},
      {{0.5F, 0.0F, 0.0F}, {1.0F, 0.0F}, {0.0F, 0.0F, 1.0F}},
      {{0.5F, 1.0F, 0.0F}, {1.0F, 1.0F}, {0.0F, 0.0F, 1.0F}},
      {{-0.5F, 1.0F, 0.0F}, {0.0F, 1.0F}, {0.0F, 0.0F, 1.0F}},
      {{0.5F, 0.0F, 0.0F}, {0.0F, 0.0F}, {0.0F, 0.0F, -1.0F}},
      {{-0.5F, 0.0F, 0.0F}, {1.0F, 0.0F}, {0.0F, 0.0F, -1.0F}},
      {{-0.5F, 1.0F, 0.0F}, {1.0F, 1.0F}, {0.0F, 0.0F, -1.0F}},
      {{0.5F, 1.0F, 0.0F}, {0.0F, 1.0F}, {0.0F, 0.0F, -1.0F}},

      {{-k_c60, 0.0F, -k_s60}, {0.0F, 0.0F}, {-0.8660F, 0.0F, 0.5F}},
      {{k_c60, 0.0F, k_s60}, {1.0F, 0.0F}, {-0.8660F, 0.0F, 0.5F}},
      {{k_c60, 1.0F, k_s60}, {1.0F, 1.0F}, {-0.8660F, 0.0F, 0.5F}},
      {{-k_c60, 1.0F, -k_s60}, {0.0F, 1.0F}, {-0.8660F, 0.0F, 0.5F}},
      {{k_c60, 0.0F, k_s60}, {0.0F, 0.0F}, {0.8660F, 0.0F, -0.5F}},
      {{-k_c60, 0.0F, -k_s60}, {1.0F, 0.0F}, {0.8660F, 0.0F, -0.5F}},
      {{-k_c60, 1.0F, -k_s60}, {1.0F, 1.0F}, {0.8660F, 0.0F, -0.5F}},
      {{k_c60, 1.0F, k_s60}, {0.0F, 1.0F}, {0.8660F, 0.0F, -0.5F}},

      {{k_c60, 0.0F, -k_s60}, {0.0F, 0.0F}, {-0.8660F, 0.0F, -0.5F}},
      {{-k_c60, 0.0F, k_s60}, {1.0F, 0.0F}, {-0.8660F, 0.0F, -0.5F}},
      {{-k_c60, 1.0F, k_s60}, {1.0F, 1.0F}, {-0.8660F, 0.0F, -0.5F}},
      {{k_c60, 1.0F, -k_s60}, {0.0F, 1.0F}, {-0.8660F, 0.0F, -0.5F}},
      {{-k_c60, 0.0F, k_s60}, {0.0F, 0.0F}, {0.8660F, 0.0F, 0.5F}},
      {{k_c60, 0.0F, -k_s60}, {1.0F, 0.0F}, {0.8660F, 0.0F, 0.5F}},
      {{k_c60, 1.0F, -k_s60}, {1.0F, 1.0F}, {0.8660F, 0.0F, 0.5F}},
      {{-k_c60, 1.0F, k_s60}, {0.0F, 1.0F}, {0.8660F, 0.0F, 0.5F}},
  };

  const unsigned short plant_indices[] = {
      0,  1,  2,  0,  2,  3,  4,  5,  6,  4,  6,  7,  8,  9,  10, 8,  10, 11,
      12, 13, 14, 12, 14, 15, 16, 17, 18, 16, 18, 19, 20, 21, 22, 20, 22, 23,
  };

  constexpr std::array<VertexAttributeLayout, 3> k_plant_attributes{{
      {k_foliage_position_location, vec3, offsetof(PlantVertex, position)},
      {k_foliage_tex_coord_location, vec2, offsetof(PlantVertex, tex_coord)},
      {k_foliage_normal_location, vec3, offsetof(PlantVertex, normal)},
  }};
  upload_static_instanced_mesh(*this,
                               m_plant_mesh,
                               static_cast<const void*>(plant_vertices),
                               plant_cross_quad_vertex_count,
                               sizeof(PlantVertex),
                               k_plant_attributes,
                               static_cast<const void*>(plant_indices),
                               plant_cross_quad_index_count,
                               k_foliage_instance_locations);
}

namespace {

void upload_tree_mesh(QOpenGLFunctions_3_3_Core& gl,
                      StaticMeshBuffers& target,
                      const TreeMesh& tree) {
  constexpr std::array<VertexAttributeLayout, 3> k_attributes{{
      {k_foliage_position_location, vec3, offsetof(RingVertex, position)},
      {k_foliage_tex_coord_location, vec3, offsetof(RingVertex, u)},
      {k_foliage_normal_location, vec3, offsetof(RingVertex, normal)},
  }};
  static_assert(offsetof(RingVertex, v) == offsetof(RingVertex, u) + sizeof(float));
  static_assert(offsetof(RingVertex, weight) ==
                offsetof(RingVertex, v) + sizeof(float));
  upload_static_instanced_mesh(gl,
                               target,
                               tree.vertices.data(),
                               tree.vertices.size(),
                               sizeof(RingVertex),
                               k_attributes,
                               tree.indices.data(),
                               tree.indices.size(),
                               k_foliage_instance_locations);
}

} // namespace

void VegetationPipeline::initialize_pine_pipeline() {
  initializeOpenGLFunctions();
  m_pine_mesh.reset();

  upload_tree_mesh(*this, m_pine_mesh, build_pine_tree_mesh());
}

void VegetationPipeline::initialize_olive_pipeline() {
  initializeOpenGLFunctions();
  m_olive_mesh.reset();

  upload_tree_mesh(*this, m_olive_mesh, build_olive_tree_mesh());
}

void VegetationPipeline::initialize_dead_tree_pipeline() {
  initializeOpenGLFunctions();
  m_dead_tree_mesh.reset();

  const auto mesh = build_dead_tree_mesh();

  upload_prop_mesh_impl(mesh.vertices, mesh.indices, m_dead_tree_mesh);
}

void VegetationPipeline::initialize_iron_ore_pipeline() {
  initializeOpenGLFunctions();
  m_iron_ore_mesh.reset();

  PropMeshData mesh = build_iron_ore_mesh();
  upload_prop_mesh_impl(mesh.vertices, mesh.indices, m_iron_ore_mesh);
}

void VegetationPipeline::initialize_cypress_pipeline() {
  initializeOpenGLFunctions();
  m_cypress_mesh.reset();

  upload_tree_mesh(*this, m_cypress_mesh, build_cypress_tree_mesh());
}

void VegetationPipeline::initialize_palm_pipeline() {
  initializeOpenGLFunctions();
  m_palm_mesh.reset();

  upload_tree_mesh(*this, m_palm_mesh, build_palm_tree_mesh());
}

} // namespace Render::GL::BackendPipelines
