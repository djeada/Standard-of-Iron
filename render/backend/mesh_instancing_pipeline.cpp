#include "render/backend/mesh_instancing_pipeline.h"

#include <QDebug>
#include <QOpenGLContext>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <numeric>
#include <span>
#include <utility>

#include "render/backend/building_upload.h"
#include "render/backend/state_scopes.h"
#include "render/backend/static_mesh_upload.h"
#include "render/cache/static_building_batch.h"
#include "render/cache/static_mesh_pack.h"
#include "render/geom/mesh.h"
#include "render/geom/mesh_detail.h"
#include "render/gl/mesh_gpu_table.h"
#include "render/gl/render_state.h"

namespace Render::GL::BackendPipelines {

namespace {
constexpr std::size_t k_initial_capacity = 512;

constexpr GLuint k_first_instance_loc = 3;
constexpr GLuint k_instance_vec4_count =
    sizeof(PrimitiveInstanceGpu) / (4U * sizeof(float));
constexpr GLuint k_building_instance_vec4_count =
    sizeof(BuildingInstanceGpu) / (4U * sizeof(float));
constexpr GLuint k_shadow_instance_vec4_count =
    sizeof(BuildingShadowInstance) / (4U * sizeof(float));
constexpr GLuint k_merged_part_color_loc =
    k_first_instance_loc + k_building_instance_vec4_count;
constexpr GLuint k_merged_part_material_loc = k_merged_part_color_loc + 1U;
} // namespace

MeshInstancingPipeline::MeshInstancingPipeline(FrameStream& stream)
    : m_stream(stream) {
  m_instances.reserve(k_initial_capacity);
}

MeshInstancingPipeline::~MeshInstancingPipeline() {
  shutdown();
}

auto MeshInstancingPipeline::initialize() -> bool {
  if (m_initialized) {
    return true;
  }

  if (QOpenGLContext::currentContext() == nullptr) {
    qWarning() << "MeshInstancingPipeline::initialize called without GL "
                  "context";
    return false;
  }

  initializeOpenGLFunctions();

  m_initialized = true;
  return true;
}

void MeshInstancingPipeline::shutdown() {
  if (!m_initialized) {
    return;
  }

  m_merged.clear();
  m_instances.clear();
  m_current_mesh = nullptr;
  m_initialized = false;
}

void MeshInstancingPipeline::cache_uniforms() {
}

auto MeshInstancingPipeline::is_initialized() const -> bool {
  return m_initialized;
}

void MeshInstancingPipeline::begin_frame() {
  m_instances.clear();
  m_current_mesh = nullptr;
}

void MeshInstancingPipeline::accumulate(const QMatrix4x4& model,
                                        const QVector3D& color,
                                        float alpha) {
  PrimitiveInstanceGpu& instance = m_instances.emplace_back();
  instance.set_transform(model);
  instance.set_color(color, alpha);
}

void MeshInstancingPipeline::begin_batch(Mesh* mesh) {
  m_current_mesh = mesh;
}

void MeshInstancingPipeline::flush(MeshGpuTable& meshes,
                                   const DetailView& detail,
                                   bool keep_order) {
  if (m_instances.empty()) {
    return;
  }
  if (m_current_mesh == nullptr || !m_initialized) {
    qWarning() << "MeshInstancingPipeline::flush called with invalid state:" << "mesh="
               << m_current_mesh << "initialized=" << m_initialized
               << "instances=" << m_instances.size();
  } else {
    draw(meshes, *m_current_mesh, m_instances, detail, keep_order);
  }
  m_instances.clear();
}

void MeshInstancingPipeline::draw(MeshGpuTable& meshes,
                                  const Mesh& mesh,
                                  std::span<const PrimitiveInstanceGpu> instances,
                                  const DetailView& detail,
                                  bool keep_order) {
  const auto level_of = [&](const PrimitiveInstanceGpu& instance) {
    return detail_level_of(
        mesh,
        detail,
        instance.model_col0.toVector3D(),
        instance.model_col1.toVector3D(),
        instance.model_col2.toVector3D(),
        {instance.model_col0.w(), instance.model_col1.w(), instance.model_col2.w()});
  };
  const auto sorted = m_levels.sort(instances, level_of, keep_order);
  const auto place = m_stream.write(sorted.data(), sorted.size_bytes());
  if (!place || !bind_mesh(meshes, mesh)) {
    return;
  }
  m_levels.each([&](std::size_t level, std::size_t first, std::size_t count) {
    point_instance_attributes(place.after(first * sizeof(PrimitiveInstanceGpu)),
                              k_instance_vec4_count);
    meshes.draw_bound(mesh, count, level);
  });
  meshes.unbind();
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}

auto MeshInstancingPipeline::merged(const MergedBuildingMesh& mesh) -> MergedBuffers* {
  if (auto it = m_merged.find(mesh.id); it != m_merged.end()) {
    return &it->second;
  }
  std::shared_ptr<const MergedBuildingMesh> unpacked;
  if (mesh.vertices.empty()) {
    unpacked = StaticMeshLibrary::instance().load(mesh.name);
    if (unpacked == nullptr) {
      return nullptr;
    }
  }
  const MergedBuildingMesh& whole = unpacked != nullptr ? *unpacked : mesh;
  if (whole.vertices.empty() || whole.indices.empty()) {
    return nullptr;
  }
  constexpr std::array<VertexAttributeLayout, 5> k_attributes{{
      {0, 3, offsetof(MergedBuildingVertex, position)},
      {1, 4, offsetof(MergedBuildingVertex, normal), GL_INT_2_10_10_10_REV, true},
      {2, 2, offsetof(MergedBuildingVertex, tex_coord)},
      {k_merged_part_color_loc,
       4,
       offsetof(MergedBuildingVertex, color),
       GL_UNSIGNED_INT_2_10_10_10_REV,
       true},
      {k_merged_part_material_loc,
       4,
       offsetof(MergedBuildingVertex, material),
       GL_BYTE},
  }};
  std::array<GLuint, k_building_instance_vec4_count> instance_locations{};
  std::iota(instance_locations.begin(), instance_locations.end(), k_first_instance_loc);
  MergedBuffers staged;
  upload_static_mesh(
      *this,
      staged.geometry,
      corner_rows(std::span(whole.vertices), k_attributes, instance_locations),
      whole.indices,
      whole.levels);
  // Only publish complete entries. A failed load or upload can be retried
  // by the next prewarm or draw.
  if (!staged.geometry.drawable()) {
    return nullptr;
  }
  return &m_merged.emplace(mesh.id, std::move(staged)).first->second;
}

auto MeshInstancingPipeline::draw_merged(const MergedBuildingMesh& mesh,
                                         FrameStream::Place instances,
                                         std::size_t instance_count,
                                         const DetailLevel& level,
                                         BuildingPass pass) -> bool {
  if (!m_initialized || !instances || instance_count == 0 || level.index_count == 0U) {
    return false;
  }
  auto* entry = merged(mesh);
  if (entry == nullptr) {
    return false;
  }
  const auto& buffers = entry->geometry;
  glBindVertexArray(buffers.vao.id());
  // Enabled arrays are VAO state. A shadow draw has no palette or state rows.
  if (entry->layout != pass) {
    for (GLuint slot = k_shadow_instance_vec4_count;
         slot < k_building_instance_vec4_count;
         ++slot) {
      if (pass == BuildingPass::Shadow) {
        glDisableVertexAttribArray(k_first_instance_loc + slot);
      } else {
        glEnableVertexAttribArray(k_first_instance_loc + slot);
      }
    }
    entry->layout = pass;
  }
  point_instance_attributes(instances,
                            pass == BuildingPass::Shadow
                                ? k_shadow_instance_vec4_count
                                : k_building_instance_vec4_count);
  const std::uint32_t open_count = level.index_count - level.closed_count;
  if (open_count > 0U && render_state().is_enabled(GL_CULL_FACE)) {
    draw_static_mesh(
        *this,
        buffers,
        {.first_index = level.first_index, .index_count = level.closed_count},
        instance_count);
    CullFaceScope const both_sides(false);
    draw_static_mesh(*this,
                     buffers,
                     {.first_index = level.first_index + level.closed_count,
                      .index_count = open_count},
                     instance_count);
  } else {
    draw_static_mesh(*this, buffers, level, instance_count);
  }
  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  return true;
}

auto MeshInstancingPipeline::bind_mesh(MeshGpuTable& meshes, const Mesh& mesh) -> bool {
  if (!meshes.bind(mesh)) {
    return false;
  }
  if (meshes.claim_instance_layout(mesh)) {
    for (GLuint slot = 0; slot < k_instance_vec4_count; ++slot) {
      glEnableVertexAttribArray(k_first_instance_loc + slot);
      glVertexAttribDivisor(k_first_instance_loc + slot, 1);
    }
  }
  return true;
}

void MeshInstancingPipeline::point_instance_attributes(FrameStream::Place instances,
                                                       unsigned int vec4_count) {
  constexpr std::size_t k_vec4_bytes = 4U * sizeof(float);
  glBindBuffer(GL_ARRAY_BUFFER, instances.buffer);
  for (GLuint slot = 0; slot < vec4_count; ++slot) {
    glVertexAttribPointer(
        k_first_instance_loc + slot,
        4,
        GL_FLOAT,
        GL_FALSE,
        static_cast<GLsizei>(vec4_count * k_vec4_bytes),
        reinterpret_cast<const void*>(instances.offset + slot * k_vec4_bytes));
  }
}

} // namespace Render::GL::BackendPipelines
