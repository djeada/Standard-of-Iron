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
#include <span>
#include <utility>
#include <vector>

#include "render/backend/static_mesh_upload.h"
#include "render/backend/vegetation_pipeline.h"
#include "render/geom/props/cursed_gold_vein_mesh.h"
#include "render/geom/props/magic_shrine_parts.h"
#include "render/geom/props/prop_mesh_builder.h"
#include "render/geom/props/prop_parts.h"
#include "render/geom/props/sculpted_props.h"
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
  std::vector<std::uint32_t> indices;
  indices.reserve(12 + k_hearth_segments * 3 + k_stones * k_stone_sides * 9);

  auto append_card = [&](float part) {
    auto const base = static_cast<std::uint32_t>(vertices.size());
    vertices.push_back({QVector3D(-1.0F, 0.0F, part), QVector2D(0.0F, 0.0F)});
    vertices.push_back({QVector3D(1.0F, 0.0F, part), QVector2D(1.0F, 0.0F)});
    vertices.push_back({QVector3D(1.0F, 1.0F, part), QVector2D(1.0F, 1.0F)});
    vertices.push_back({QVector3D(-1.0F, 1.0F, part), QVector2D(0.0F, 1.0F)});
    for (int const corner : {0, 1, 2, 0, 2, 3}) {
      indices.push_back(static_cast<std::uint32_t>(base + corner));
    }
  };

  auto const hearth_centre = static_cast<std::uint32_t>(vertices.size());
  vertices.push_back({QVector3D(0.0F, 0.0F, k_hearth_part), QVector2D(0.0F, 0.0F)});
  for (int segment = 0; segment < k_hearth_segments; ++segment) {
    float const angle = MathConstants::k_two_pi * static_cast<float>(segment) /
                        static_cast<float>(k_hearth_segments);
    vertices.push_back({QVector3D(0.0F, 0.0F, k_hearth_part),
                        QVector2D(std::cos(angle), std::sin(angle))});
    indices.push_back(hearth_centre);
    indices.push_back(static_cast<std::uint32_t>(hearth_centre + 1 + segment));
    indices.push_back(static_cast<std::uint32_t>(hearth_centre + 1 +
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
        indices.push_back(static_cast<std::uint32_t>(vertices.size()));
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
  // Flames and smoke only take shape in the shader, so there is nothing to leave out.
  upload_static_mesh(*this,
                     add_model(Species::FireCamp),
                     corner_rows(std::span<const FireCampVertex>(vertices),
                                 k_firecamp_attributes,
                                 k_firecamp_instance_locations),
                     indices,
                     DetailLevels(static_cast<std::uint32_t>(indices.size())));
}

void VegetationPipeline::initialize_tent_pipeline() {
  initializeOpenGLFunctions();
  PropMeshData mesh = build_tent_mesh();
  upload_prop(Species::Tent, mesh.vertices, mesh.indices);
}

void VegetationPipeline::initialize_supply_cart_pipeline() {
  initializeOpenGLFunctions();
  auto const mesh = build_supply_cart_mesh();
  upload_prop(Species::SupplyCart, mesh.vertices, mesh.indices);
}

void VegetationPipeline::initialize_weapon_rack_pipeline() {
  initializeOpenGLFunctions();
  struct Corner {
    QVector3D position;
    QVector3D normal;
    QVector4D surface;
  };
  WeaponRackMeshData const mesh = build_weapon_rack_mesh();
  std::vector<Corner> corners;
  corners.reserve(mesh.vertices.size());
  for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
    corners.push_back({mesh.vertices[i].first,
                       mesh.vertices[i].second,
                       i < mesh.surface.size() ? mesh.surface[i] : QVector4D()});
  }
  constexpr std::array<VertexAttributeLayout, 3> k_attributes{{
      {position, vec3, offsetof(Corner, position)},
      {normal, vec3, offsetof(Corner, normal)},
      {4, vec4, offsetof(Corner, surface)},
  }};
  constexpr std::array<GLuint, 2> k_instance_locations{tex_coord, instance_position};
  upload_static_model(
      *this,
      add_model(Species::WeaponRack),
      corner_rows(std::span<const Corner>(corners), k_attributes, k_instance_locations),
      {mesh.indices.begin(), mesh.indices.end()},
      {.words = sizeof(Corner) / sizeof(std::uint32_t)});
}

void VegetationPipeline::initialize_ruins_pipeline() {
  initializeOpenGLFunctions();
  upload_sculpted_prop(Species::Ruins, SculptedProp::RuinedTemple);
}

void VegetationPipeline::initialize_abandoned_home_pipeline() {
  initializeOpenGLFunctions();
  upload_sculpted_prop(Species::AbandonedHome, SculptedProp::AbandonedHome);
}

void VegetationPipeline::initialize_graveyard_pipelines() {
  initializeOpenGLFunctions();
  upload_sculpted_prop(Species::Graves, SculptedProp::Graves);
  upload_sculpted_prop(Species::Mausoleum, SculptedProp::Mausoleum);
}

void VegetationPipeline::initialize_statue_pipeline() {
  initializeOpenGLFunctions();
  for (SculptedProp const statue : k_statues) {
    upload_sculpted_prop(Species::Statue, statue);
  }
}

void VegetationPipeline::initialize_magic_shrine_pipeline() {
  initializeOpenGLFunctions();
  std::vector<std::pair<QVector3D, QVector3D>> verts;
  std::vector<uint16_t> idx;

  using namespace Render::GL::BackendPipelines::MagicShrineParts;

  append_parts(verts, idx, std::span{k_magic_shrine_boxes});
  append_parts(verts, idx, std::span{k_magic_shrine_tapers});
  append_parts(verts, idx, std::span{k_magic_shrine_limbs});
  append_parts(verts, idx, std::span{k_magic_shrine_beams});

  upload_prop(Species::MagicShrine, verts, idx);
}

void VegetationPipeline::initialize_cursed_gold_vein_pipeline() {
  initializeOpenGLFunctions();
  PropMeshData mesh = build_cursed_gold_vein_mesh();
  upload_prop(Species::CursedGoldVein, mesh.vertices, mesh.indices);
}

} // namespace Render::GL::BackendPipelines
