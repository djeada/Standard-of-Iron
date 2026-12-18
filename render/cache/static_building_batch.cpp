#include "render/cache/static_building_batch.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include "render/cache/static_mesh_pack.h"
#include "render/frame/draw_commands.h"
#include "render/frame/material.h"
#include "render/frame/material_classification.h"
#include "render/frame/unseen_submitter.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"

namespace Render::GL {
namespace {

auto draws_with_basic_shader(const Material* material) -> bool {
  return material == nullptr || material->shader == nullptr ||
         material->shader == MaterialRegistry::instance().basic()->shader;
}

auto merges(const RenderArchetypeDraw& draw) -> bool {
  return draw.alpha >= k_opaque_threshold && draw.material_id >= 0 &&
         draws_with_basic_shader(draw.material);
}

auto max_axis_scale(const QMatrix4x4& world) -> float {
  return std::max({world.column(0).toVector3D().length(),
                   world.column(1).toVector3D().length(),
                   world.column(2).toVector3D().length()});
}

auto transform_normal(const QMatrix4x4& model, const QVector3D& normal) -> QVector3D {
  QVector3D const c0 = model.column(0).toVector3D();
  QVector3D const c1 = model.column(1).toVector3D();
  QVector3D const c2 = model.column(2).toVector3D();
  QVector3D const x = QVector3D::crossProduct(c1, c2);
  float const handedness = QVector3D::dotProduct(c0, x) < 0.0F ? -1.0F : 1.0F;
  return (x * normal.x() + QVector3D::crossProduct(c2, c0) * normal.y() +
          QVector3D::crossProduct(c0, c1) * normal.z()) *
         handedness;
}

auto grain_member(const QMatrix4x4& local_model) -> float {
  QVector3D const center = local_model.column(3).toVector3D();
  std::uint32_t hash = 2166136261U;
  for (int axis = 0; axis < 3; ++axis) {
    hash ^= static_cast<std::uint32_t>(std::lround(center[axis] * 1000.0F));
    hash *= 16777619U;
  }
  hash ^= hash >> 15U;
  return static_cast<float>(hash % static_cast<std::uint32_t>(k_grain_member_count));
}

auto dominant_axis(const std::array<float, 3>& v) -> int {
  int axis = 0;
  for (int i = 1; i < 3; ++i) {
    if (std::abs(v[i]) > std::abs(v[axis])) {
      axis = i;
    }
  }
  return axis;
}

auto grain_frame(const Vertex& vertex,
                 UnitSurfaceShape shape,
                 const std::array<float, 3>& scale,
                 float member) -> std::array<float, 2> {
  const auto& p = vertex.position;
  const auto& n = vertex.normal;
  const float turn = std::clamp(vertex.tex_coord[0], 0.0F, 1.0F);
  int grain_axis = 1;
  float across = 0.0F;
  if (shape == UnitSurfaceShape::Pointed) {
    across = n[1] < -0.9F ? k_grain_end_band - std::hypot(p[0], p[2])
                          : k_grain_hewn_band - turn;
  } else if (shape == UnitSurfaceShape::Round) {
    across = std::abs(n[1]) > 0.9F ? k_grain_end_band - std::hypot(p[0], p[2])
                                   : k_grain_round_band - turn;
  } else {
    grain_axis = dominant_axis(scale);
    const int face_axis = dominant_axis(n);
    if (face_axis == grain_axis) {
      across = k_grain_end_band - 0.5F;
    } else {
      const int across_axis = 3 - grain_axis - face_axis;
      across = (p[across_axis] + 1.0F) * scale[across_axis];
    }
  }
  const float half_stride = k_grain_member_stride * 0.5F - 1.0F;
  const float along =
      std::clamp(p[grain_axis] * scale[grain_axis], -half_stride, half_stride);
  return {std::clamp(across, k_grain_hewn_band - 1.0F, half_stride),
          k_grain_frame_offset + member * k_grain_member_stride + along};
}

void append_part(MergedBuildingMesh& merged, const RenderArchetypeDraw& draw) {
  auto const base = static_cast<std::uint32_t>(merged.vertices.size());
  float const slot = draw.palette_slot < k_merged_building_palette_capacity
                         ? static_cast<float>(draw.palette_slot)
                         : -1.0F;
  std::array<float, 4> const material{
      slot,
      static_cast<float>(Render::resolve_material_id(draw.material_id, draw.color)),
      static_cast<float>(Render::resolve_material_id(draw.material_id,
                                                     unseen_surface_color(draw.color))),
      static_cast<float>(draw.material_id)};
  const Mesh* mesh = bake_tessellated_mesh(draw.mesh, draw.local_model);

  bool const wood = draw.timber && draw.material_id % 10 == Render::k_material_wood;
  UnitSurfaceShape const shape = unit_surface_shape(mesh);
  std::array<float, 3> const scale{draw.local_model.column(0).toVector3D().length(),
                                   draw.local_model.column(1).toVector3D().length(),
                                   draw.local_model.column(2).toVector3D().length()};
  float const member = grain_member(draw.local_model);
  for (const Vertex& vertex : mesh->get_vertices()) {
    QVector3D const position = draw.local_model.map(
        QVector3D(vertex.position[0], vertex.position[1], vertex.position[2]));
    QVector3D const normal = transform_normal(
        draw.local_model,
        QVector3D(vertex.normal[0], vertex.normal[1], vertex.normal[2]));
    merged.vertices.push_back(MergedBuildingVertex{
        .position = {position.x(), position.y(), position.z()},
        .normal = {normal.x(), normal.y(), normal.z()},
        .tex_coord =
            wood ? grain_frame(vertex, shape, scale, member) : vertex.tex_coord,
        .color_alpha = {draw.color.x(), draw.color.y(), draw.color.z(), draw.alpha},
        .material = material,
    });
  }
  for (unsigned int const index : mesh->get_indices()) {
    merged.indices.push_back(base + index);
  }
}

} // namespace

auto build_merged_building_mesh(const RenderArchetypeSlice& slice)
    -> MergedBuildingMesh {
  MergedBuildingMesh merged;
  merged.id = next_merged_mesh_id();
  std::vector<const RenderArchetypeDraw*> parts;
  for (const RenderArchetypeDraw& draw : slice.draws) {
    if (draw.mesh == nullptr) {
      continue;
    }
    (merges(draw) ? parts : merged.dynamic_draws).push_back(&draw);
  }
  std::stable_sort(parts.begin(), parts.end(), [](const auto* lhs, const auto* rhs) {
    return std::less<const Texture*>{}(lhs->texture, rhs->texture);
  });
  for (const RenderArchetypeDraw* part : parts) {
    if (merged.ranges.empty() || merged.ranges.back().texture != part->texture) {
      merged.ranges.push_back(MergedBuildingRange{
          .texture = part->texture,
          .first_index = static_cast<std::uint32_t>(merged.indices.size())});
    }
    append_part(merged, *part);
    merged.ranges.back().index_count =
        static_cast<std::uint32_t>(merged.indices.size()) -
        merged.ranges.back().first_index;
  }

  if (merged.vertices.empty()) {
    return merged;
  }
  float const inf = std::numeric_limits<float>::infinity();
  QVector3D lo(inf, inf, inf);
  QVector3D hi(-inf, -inf, -inf);
  for (const MergedBuildingVertex& vertex : merged.vertices) {
    for (int axis = 0; axis < 3; ++axis) {
      lo[axis] = std::min(lo[axis], vertex.position[axis]);
      hi[axis] = std::max(hi[axis], vertex.position[axis]);
    }
  }
  merged.bounds_center = (lo + hi) * 0.5F;
  for (const MergedBuildingVertex& vertex : merged.vertices) {
    merged.bounds_radius = std::max(
        merged.bounds_radius,
        (QVector3D(vertex.position[0], vertex.position[1], vertex.position[2]) -
         merged.bounds_center)
            .length());
  }
  return merged;
}

auto pack_building_instance(const RenderInstance& instance,
                            float coverage) -> BuildingInstanceGpu {
  const float* data = instance.world.constData();
  BuildingInstanceGpu record{
      .model_col0 = {data[0], data[1], data[2], data[12]},
      .model_col1 = {data[4], data[5], data[6], data[13]},
      .model_col2 = {data[8], data[9], data[10], data[14]},
      .state = {static_cast<float>(instance.damage_material_id),
                instance.unseen ? 1.0F : 0.0F,
                coverage,
                instance.tone_seed},
  };
  std::array<float*, k_merged_building_palette_capacity> const entries{
      record.palette0, record.palette1, record.palette2, record.palette3};
  for (std::size_t slot = 0; slot < instance.palette.size() && slot < entries.size();
       ++slot) {
    QVector3D const color = instance.unseen
                                ? unseen_surface_color(instance.palette[slot])
                                : instance.palette[slot];
    entries[slot][0] = color.x();
    entries[slot][1] = color.y();
    entries[slot][2] = color.z();
    entries[slot][3] = static_cast<float>(Render::classify_material_id(color));
  }
  return record;
}

void StaticBuildingBatch::begin_frame() {
  m_placed.clear();
}

auto StaticBuildingBatch::place(const RenderInstance& instance,
                                float coverage) -> bool {
  if (instance.archetype == nullptr || instance.archetype->merged_full == nullptr) {
    return false;
  }
  const bool distant = instance.lod == RenderArchetypeLod::Minimal &&
                       instance.archetype->merged_minimal != nullptr;
  const MergedBuildingMesh& mesh =
      distant ? *instance.archetype->merged_minimal : *instance.archetype->merged_full;
  if (!mesh.indices.empty()) {
    m_placed.push_back(Placed{
        .mesh = &mesh,
        .default_texture = instance.default_texture,
        .record = pack_building_instance(instance, coverage),
        .bounds = {instance.world.map(mesh.bounds_center),
                   mesh.bounds_radius * max_axis_scale(instance.world)},
        .cover =
            distant ? &instance.archetype->minimal_cover : &instance.archetype->cover,
    });
  }
  return true;
}

namespace {

[[nodiscard]] auto world_corners(const BuildingInstanceGpu& record,
                                 const BoundingBox& box) -> BoxCorners {
  BoxCorners corners = box_corners(box);
  for (QVector3D& corner : corners) {
    const auto row = [&](int axis) {
      return (record.model_col0[axis] * corner.x()) +
             (record.model_col1[axis] * corner.y()) +
             (record.model_col2[axis] * corner.z());
    };
    corner = QVector3D(row(0) + record.model_col0[3],
                       row(1) + record.model_col1[3],
                       row(2) + record.model_col2[3]);
  }
  return corners;
}

} // namespace

void StaticBuildingBatch::find_hidden(const OcclusionEye& eye) {
  m_occlusion.begin(eye);
  for (std::size_t i = 0; i < m_placed.size(); ++i) {
    const Placed& placed = m_placed[i];
    // A ghost is seen through and a damaged wall is drawn with holes in it.
    if (placed.cover == nullptr || placed.record.state[2] > 0.0F ||
        placed.record.state[0] != 0.0F) {
      continue;
    }
    for (const RenderArchetypeSolid& solid : placed.cover->solids) {
      m_occlusion.add_solid(world_corners(placed.record, solid.filled),
                            world_corners(placed.record, solid.shell),
                            static_cast<std::uint32_t>(i));
    }
  }
  m_occlusion.seal();
  if (m_occlusion.empty()) {
    return;
  }
  for (std::size_t i = 0; i < m_placed.size(); ++i) {
    Placed& placed = m_placed[i];
    if (placed.cover == nullptr || placed.cover->bounds.is_empty() ||
        placed.record.state[2] > 0.0F) {
      continue;
    }
    const BoxCorners corners = world_corners(placed.record, placed.cover->bounds);
    placed.hidden_by = m_occlusion.hidden_by(corners, static_cast<std::uint32_t>(i));
    if (placed.hidden_by != BuildingOcclusion::k_none) {
      placed.corners = static_cast<std::uint32_t>(m_corners.size());
      m_corners.push_back(corners);
    }
  }
}

void StaticBuildingBatch::finish_frame(const OcclusionEye* eye) {
  m_corners.clear();
  m_occlusion.begin(OcclusionEye{});
  if (eye != nullptr) {
    find_hidden(*eye);
  }
  const auto ghost = [](const Placed& placed) {
    return placed.record.state[2] > 0.0F;
  };
  const auto hidden = [](const Placed& placed) {
    return placed.hidden_by != BuildingOcclusion::k_none;
  };
  std::sort(
      m_placed.begin(), m_placed.end(), [&](const Placed& lhs, const Placed& rhs) {
        if (ghost(lhs) != ghost(rhs)) {
          return ghost(rhs);
        }
        if (lhs.mesh->id != rhs.mesh->id) {
          return lhs.mesh->id < rhs.mesh->id;
        }
        if (lhs.default_texture != rhs.default_texture) {
          return std::less<const Texture*>{}(lhs.default_texture, rhs.default_texture);
        }
        return hidden(rhs) && !hidden(lhs);
      });
  m_instances.clear();
  m_bounds.clear();
  m_draws.clear();
  m_hidden_by.clear();
  m_corners_of.clear();
  m_hidden_count = 0;
  for (const Placed& placed : m_placed) {
    if (m_draws.empty() || m_draws.back().mesh != placed.mesh ||
        m_draws.back().default_texture != placed.default_texture ||
        m_draws.back().ghost != ghost(placed)) {
      m_draws.push_back(
          StaticBatchDraw{.mesh = placed.mesh,
                          .default_texture = placed.default_texture,
                          .first = static_cast<std::uint32_t>(m_instances.size()),
                          .ghost = ghost(placed)});
    }
    ++m_draws.back().count;
    if (hidden(placed)) {
      ++m_hidden_count;
    } else {
      ++m_draws.back().seen;
    }
    m_instances.push_back(placed.record);
    m_bounds.push_back(placed.bounds);
    m_hidden_by.push_back(placed.hidden_by);
    m_corners_of.push_back(placed.corners);
  }
}

auto StaticBuildingBatch::shadow_hidden(std::size_t index,
                                        const QVector3D& to_light,
                                        float blur_reach) const -> bool {
  constexpr float k_lowest_sun = 0.2F;
  if (index >= m_hidden_by.size() || m_hidden_by[index] == BuildingOcclusion::k_none ||
      to_light.y() < k_lowest_sun) {
    return false;
  }
  BoxCorners corners = m_corners[m_corners_of[index]];
  QVector3D middle;
  for (const QVector3D& corner : corners) {
    middle += corner / static_cast<float>(corners.size());
  }
  for (QVector3D& corner : corners) {
    const auto pushed = [&](float value, float from) {
      return value + (value >= from ? blur_reach : -blur_reach);
    };
    corner = QVector3D(pushed(corner.x(), middle.x()),
                       pushed(corner.y(), middle.y()),
                       pushed(corner.z(), middle.z()));
  }
  const auto reach = with_shadow_reach(corners, to_light);
  return m_occlusion.blocker_hides(m_hidden_by[index], reach);
}

} // namespace Render::GL
