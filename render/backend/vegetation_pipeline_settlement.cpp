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
#include <utility>
#include <vector>

#include "render/backend/mesh_buffers.h"
#include "render/backend/static_mesh_upload.h"
#include "render/backend/vegetation_pipeline.h"
#include "render/geom/props/abandoned_home_parts.h"
#include "render/geom/props/cursed_gold_vein_mesh.h"
#include "render/geom/props/graveyard_mesh.h"
#include "render/geom/props/magic_shrine_parts.h"
#include "render/geom/props/prop_mesh_builder.h"
#include "render/geom/props/prop_parts.h"
#include "render/geom/props/settlement_mesh.h"
#include "render/geom/props/tent_mesh.h"
#include "render/geom/props/weapon_rack_mesh.h"
#include "render/gl/platform_gl.h"
#include "render/gl/render_constants.h"
#include "render/gl/shader_cache.h"

namespace Render::GL::BackendPipelines {

using namespace Render::GL::VertexAttrib;
using namespace Render::GL::ComponentCount;
using namespace Render::GL::Geometry;

void VegetationPipeline::initialize_fire_camp_pipeline() {
  initializeOpenGLFunctions();
  m_firecamp_mesh.reset();

  struct FireCampVertex {
    QVector3D position;
    QVector2D tex_coord;
    QVector3D normal{};
  };

  constexpr float k_flame_part = 0.0F;
  constexpr float k_hearth_part = 3.0F;
  constexpr float k_smoke_part = 4.0F;
  constexpr float k_stone_part = 5.0F;
  constexpr int k_hearth_segments = 18;
  constexpr int k_stones = 9;
  constexpr int k_stone_sides = 6;

  std::vector<FireCampVertex> vertices;
  vertices.reserve(8 + 1 + k_hearth_segments + k_stones * k_stone_sides * 9);
  std::vector<unsigned short> indices;
  indices.reserve(12 + k_hearth_segments * 3 + k_stones * k_stone_sides * 9);

  auto append_card = [&](float part) {
    auto const base = static_cast<unsigned short>(vertices.size());
    vertices.push_back({QVector3D(-1.0F, 0.0F, part), QVector2D(0.0F, 0.0F)});
    vertices.push_back({QVector3D(1.0F, 0.0F, part), QVector2D(1.0F, 0.0F)});
    vertices.push_back({QVector3D(1.0F, 1.0F, part), QVector2D(1.0F, 1.0F)});
    vertices.push_back({QVector3D(-1.0F, 1.0F, part), QVector2D(0.0F, 1.0F)});
    for (int const corner : {0, 1, 2, 0, 2, 3}) {
      indices.push_back(static_cast<unsigned short>(base + corner));
    }
  };

  auto const hearth_centre = static_cast<unsigned short>(vertices.size());
  vertices.push_back({QVector3D(0.0F, 0.0F, k_hearth_part), QVector2D(0.0F, 0.0F)});
  for (int segment = 0; segment < k_hearth_segments; ++segment) {
    float const angle = MathConstants::k_two_pi * static_cast<float>(segment) /
                        static_cast<float>(k_hearth_segments);
    vertices.push_back({QVector3D(0.0F, 0.0F, k_hearth_part),
                        QVector2D(std::cos(angle), std::sin(angle))});
    indices.push_back(hearth_centre);
    indices.push_back(static_cast<unsigned short>(hearth_centre + 1 + segment));
    indices.push_back(static_cast<unsigned short>(hearth_centre + 1 +
                                                  ((segment + 1) % k_hearth_segments)));
  }
  // Local XZ is stored in the same coordinates as the ash disc. A buried
  // rim and an offset shoulder give each fieldstone a flat, chipped crown.
  for (int stone = 0; stone < k_stones; ++stone) {
    float const bearing = MathConstants::k_two_pi * stone / k_stones;
    QVector3D const radial(std::cos(bearing), 0.0F, std::sin(bearing));
    QVector3D const tangent(-radial.z(), 0.0F, radial.x());
    auto const centre = radial * (0.77F + 0.025F * std::sin(stone * 2.4F));
    float const height = 0.12F + 0.032F * std::cos(stone * 3.1F);
    auto const crown = centre + radial * 0.035F + QVector3D(0.0F, height * 1.2F, 0.0F);
    auto rim = [&](int side, bool upper) {
      float const a = MathConstants::k_two_pi * side / k_stone_sides + 0.17F * stone;
      auto const offset =
          tangent * (0.25F * std::cos(a)) + radial * (0.16F * std::sin(a));
      return centre + offset * (upper ? 0.73F : 1.0F) +
             QVector3D(0.0F, upper ? height : -0.038F, 0.0F);
    };
    auto face = [&](const QVector3D& a, const QVector3D& b, const QVector3D& c) {
      auto const normal = QVector3D::crossProduct(b - a, c - a).normalized();
      for (auto const& point : {a, b, c}) {
        indices.push_back(static_cast<unsigned short>(vertices.size()));
        vertices.push_back(
            {{0.0F, point.y(), k_stone_part}, {point.x(), point.z()}, normal});
      }
    };
    for (int side = 0; side < k_stone_sides; ++side) {
      auto const a = rim(side, false);
      auto const b = rim(side + 1, false);
      auto const c = rim(side + 1, true);
      auto const d = rim(side, true);
      face(a, b, c);
      face(a, c, d);
      face(d, c, crown);
    }
  }
  append_card(k_smoke_part);
  append_card(k_flame_part);

  constexpr std::array<VertexAttributeLayout, 3> k_firecamp_attributes{{
      {0, vec3, offsetof(FireCampVertex, position)},
      {1, vec2, offsetof(FireCampVertex, tex_coord)},
      {2, vec3, offsetof(FireCampVertex, normal)},
  }};
  constexpr std::array<GLuint, 3> k_firecamp_instance_locations{3, 4, 5};
  upload_static_instanced_mesh(*this,
                               m_firecamp_mesh,
                               vertices.data(),
                               vertices.size(),
                               sizeof(FireCampVertex),
                               k_firecamp_attributes,
                               indices.data(),
                               indices.size(),
                               k_firecamp_instance_locations);
}

void VegetationPipeline::initialize_tent_pipeline() {
  initializeOpenGLFunctions();
  m_tent_mesh.reset();

  PropMeshData mesh = build_tent_mesh();
  upload_prop_mesh_impl(mesh.vertices, mesh.indices, m_tent_mesh);
}

void VegetationPipeline::initialize_supply_cart_pipeline() {
  initializeOpenGLFunctions();
  m_supply_cart_mesh.reset();
  auto const mesh = build_supply_cart_mesh();
  upload_prop_mesh_impl(mesh.vertices, mesh.indices, m_supply_cart_mesh);
}

void VegetationPipeline::initialize_weapon_rack_pipeline() {
  initializeOpenGLFunctions();
  m_weapon_rack_mesh.reset();

  WeaponRackMeshData const mesh = build_weapon_rack_mesh();
  upload_prop_mesh_with_surface_impl(
      mesh.vertices, mesh.surface, mesh.indices, m_weapon_rack_mesh);
}

void VegetationPipeline::initialize_ruins_pipeline() {
  initializeOpenGLFunctions();
  m_ruins_mesh.reset();
  auto const mesh = build_ruins_mesh();
  upload_prop_mesh_impl(mesh.vertices, mesh.indices, m_ruins_mesh);
}

void VegetationPipeline::initialize_abandoned_home_pipeline() {
  initializeOpenGLFunctions();
  m_abandoned_home_mesh.reset();

  std::vector<std::pair<QVector3D, QVector3D>> verts;
  std::vector<uint16_t> idx;

  using namespace Render::GL::BackendPipelines::AbandonedHomeParts;

  append_parts(verts, idx, std::span{k_abandoned_home_boxes});
  auto const timber_start = verts.size();
  append_parts(verts, idx, std::span{k_abandoned_home_oriented_boxes});
  // As with tent materials, normal length tags the surface before normalization.
  for (auto i = timber_start; i < verts.size(); ++i) {
    verts[i].second *= 0.5F;
  }

  upload_prop_mesh_impl(verts, idx, m_abandoned_home_mesh);
}

void VegetationPipeline::initialize_graveyard_pipelines() {
  initializeOpenGLFunctions();
  m_graves_mesh.reset();
  m_mausoleum_mesh.reset();

  GraveyardMeshData const graves = build_graves_mesh();
  upload_prop_mesh_impl(graves.vertices, graves.indices, m_graves_mesh);
  GraveyardMeshData const mausoleum = build_mausoleum_mesh();
  upload_prop_mesh_impl(mausoleum.vertices, mausoleum.indices, m_mausoleum_mesh);
}

void VegetationPipeline::initialize_statue_pipeline() {
  initializeOpenGLFunctions();
  m_statue_mesh.reset();
  auto const mesh = build_statue_mesh();
  upload_prop_mesh_impl(mesh.vertices, mesh.indices, m_statue_mesh);
}

void VegetationPipeline::initialize_magic_shrine_pipeline() {
  initializeOpenGLFunctions();
  m_magic_shrine_mesh.reset();

  std::vector<std::pair<QVector3D, QVector3D>> verts;
  std::vector<uint16_t> idx;

  using namespace Render::GL::BackendPipelines::MagicShrineParts;

  append_parts(verts, idx, std::span{k_magic_shrine_boxes});
  append_parts(verts, idx, std::span{k_magic_shrine_tapers});
  append_parts(verts, idx, std::span{k_magic_shrine_limbs});
  append_parts(verts, idx, std::span{k_magic_shrine_beams});

  upload_prop_mesh_impl(verts, idx, m_magic_shrine_mesh);
}

void VegetationPipeline::initialize_cursed_gold_vein_pipeline() {
  initializeOpenGLFunctions();
  m_cursed_gold_vein_mesh.reset();

  PropMeshData mesh = build_cursed_gold_vein_mesh();
  upload_prop_mesh_impl(mesh.vertices, mesh.indices, m_cursed_gold_vein_mesh);
}

} // namespace Render::GL::BackendPipelines
