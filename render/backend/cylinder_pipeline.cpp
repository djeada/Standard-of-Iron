#include "render/backend/cylinder_pipeline.h"

#include <QOpenGLContext>
#include <qopenglcontext.h>
#include <qopenglext.h>
#include <qstringliteral.h>

#include <array>
#include <cstddef>
#include <memory>
#include <span>

#include "render/backend/pipeline_draw_context.h"
#include "render/backend/static_mesh_upload.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"
#include "render/gl/platform_gl.h"
#include "render/gl/render_constants.h"
#include "render/gl/shader_cache.h"
#include "render/gl/vertex_attrib_layout.h"

namespace Render::GL::BackendPipelines {

using namespace Render::GL::VertexAttrib;
using namespace Render::GL::ComponentCount;
using namespace Render::GL::Geometry;

CylinderPipeline::CylinderPipeline(ShaderCache* shader_cache)
    : m_shader_cache(shader_cache) {
}

CylinderPipeline::~CylinderPipeline() {
  shutdown();
}

auto CylinderPipeline::initialize() -> bool {
  initializeOpenGLFunctions();

  if (m_shader_cache == nullptr) {
    return false;
  }

  m_cylinder_shader = m_shader_cache->get(QStringLiteral("cylinder_instanced"));
  m_fog_shader = m_shader_cache->get(QStringLiteral("fog_instanced"));

  if ((m_cylinder_shader == nullptr) || (m_fog_shader == nullptr)) {
    return false;
  }

  initialize_cylinder_pipeline();
  initialize_fog_pipeline();
  cache_uniforms();

  m_initialized = true;
  return true;
}

void CylinderPipeline::shutdown() {
  shutdown_cylinder_pipeline();
  shutdown_fog_pipeline();
  m_initialized = false;
}

void CylinderPipeline::cache_uniforms() {
  if (m_cylinder_shader != nullptr) {
    m_cylinder_uniforms.view_proj =
        m_cylinder_shader->optional_uniform_handle("u_view_proj");
  }

  if (m_fog_shader != nullptr) {
    m_fog_uniforms.view_proj = m_fog_shader->optional_uniform_handle("u_view_proj");
    m_fog_uniforms.time = m_fog_shader->optional_uniform_handle("u_time");
    m_fog_uniforms.mask_tex = m_fog_shader->optional_uniform_handle("u_fog_mask_tex");
    m_fog_uniforms.mask_size = m_fog_shader->optional_uniform_handle("u_fog_mask_size");
    m_fog_uniforms.mask_tile_size =
        m_fog_shader->optional_uniform_handle("u_fog_mask_tile_size");
    m_fog_uniforms.has_mask = m_fog_shader->optional_uniform_handle("u_has_fog_mask");
  }
}

void CylinderPipeline::initialize_cylinder_pipeline() {
  shutdown_cylinder_pipeline();
  constexpr std::array<GLuint, 5> k_instance_locations{VertexAttrib::instance_position,
                                                       VertexAttrib::instance_scale,
                                                       VertexAttrib::instance_color,
                                                       VertexAttrib::instance_alpha,
                                                       VertexAttrib::instance_tint};
  upload_mesh(*this, m_cylinder_mesh, *get_unit_cylinder(), k_instance_locations);
}

void CylinderPipeline::shutdown_cylinder_pipeline() {
  m_cylinder_mesh.reset();
  m_cylinder_scratch.clear();
}

void CylinderPipeline::draw_cylinders(PipelineDrawContext& context) {
  if (!m_cylinder_mesh.drawable()) {
    return;
  }
  const DetailLevels& levels = m_cylinder_mesh.levels;
  const auto level_of = [&](const CylinderInstanceGpu& cylinder) {
    return levels.within(context.frame.detail.allowed_error(
        0.5F * (cylinder.start + cylinder.end),
        cylinder.radius + (0.5F * (cylinder.end - cylinder.start).length()),
        cylinder.radius));
  };
  const auto sorted = m_cylinder_levels.sort(
      std::span<const CylinderInstanceGpu>(m_cylinder_scratch), level_of);
  const auto place = context.stream.write(sorted.data(), sorted.size_bytes());
  if (!place) {
    return;
  }
  glBindVertexArray(m_cylinder_mesh.vao.id());
  m_cylinder_levels.each([&](std::size_t level, std::size_t first, std::size_t count) {
    point_instance_attribs(
        place.after(first * sizeof(CylinderInstanceGpu)),
        sizeof(CylinderInstanceGpu),
        {{VertexAttrib::instance_position, 3, offsetof(CylinderInstanceGpu, start)},
         {VertexAttrib::instance_scale, 3, offsetof(CylinderInstanceGpu, end)},
         {VertexAttrib::instance_color, 1, offsetof(CylinderInstanceGpu, radius)},
         {VertexAttrib::instance_alpha, 1, offsetof(CylinderInstanceGpu, alpha)},
         {VertexAttrib::instance_tint, 3, offsetof(CylinderInstanceGpu, color)}});
    draw_static_mesh(*this, m_cylinder_mesh, levels[level], count);
  });
  glBindVertexArray(0);
}

void CylinderPipeline::initialize_fog_pipeline() {
  shutdown_fog_pipeline();
  // A tile of fog lies flat, so its four corners say all there is to say about it.
  const std::unique_ptr<Mesh> tile = create_plane_mesh(1.0F, 1.0F);
  constexpr std::array<GLuint, 4> k_instance_locations{VertexAttrib::instance_position,
                                                       VertexAttrib::instance_scale,
                                                       VertexAttrib::instance_color,
                                                       VertexAttrib::instance_alpha};
  upload_mesh(*this, m_fog_mesh, *tile, k_instance_locations);
}

void CylinderPipeline::shutdown_fog_pipeline() {
  m_fog_mesh.reset();
  m_fog_scratch.clear();
}

void CylinderPipeline::draw_fog(FrameStream::Place instances, std::size_t count) {
  if (!m_fog_mesh.drawable() || !instances || count == 0) {
    return;
  }

  glBindVertexArray(m_fog_mesh.vao.id());
  point_instance_attribs(
      instances,
      sizeof(FogInstanceGpu),
      {{VertexAttrib::instance_position, 3, offsetof(FogInstanceGpu, center)},
       {VertexAttrib::instance_scale, 1, offsetof(FogInstanceGpu, size)},
       {VertexAttrib::instance_color, 3, offsetof(FogInstanceGpu, color)},
       {VertexAttrib::instance_alpha, 1, offsetof(FogInstanceGpu, alpha)}});
  draw_static_mesh(*this, m_fog_mesh, m_fog_mesh.levels[0], count);
  glBindVertexArray(0);
}

} // namespace Render::GL::BackendPipelines
