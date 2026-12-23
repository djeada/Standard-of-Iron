#include "render/backend/combat_dust_pipeline.h"

#include <QDebug>
#include <QMatrix4x4>
#include <QOpenGLContext>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "render/backend/gl_error_check.h"
#include "render/backend/spark_orientation.h"
#include "render/backend/static_mesh_upload.h"
#include "render/frame/graphics_settings.h"
#include "render/gl/draw_tally.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/render_constants.h"
#include "render/gl/shader_cache.h"

namespace Render::GL::BackendPipelines {

using namespace Render::GL::VertexAttrib;
using namespace Render::GL::ComponentCount;

namespace {

constexpr float k_min_dust_intensity = 0.01F;

struct EffectRenderState {
  GLboolean cull_enabled{GL_FALSE};
  GLboolean depth_test_enabled{GL_FALSE};
  GLboolean blend_enabled{GL_FALSE};
  GLboolean depth_mask_enabled{GL_TRUE};
  GLint blend_src_rgb{GL_ONE};
  GLint blend_dst_rgb{GL_ZERO};
  GLint blend_equation_rgb{GL_FUNC_ADD};
};

auto capture_effect_render_state() -> EffectRenderState {
  EffectRenderState state;
  state.cull_enabled = glIsEnabled(GL_CULL_FACE);
  state.depth_test_enabled = glIsEnabled(GL_DEPTH_TEST);
  state.blend_enabled = glIsEnabled(GL_BLEND);
  glGetBooleanv(GL_DEPTH_WRITEMASK, &state.depth_mask_enabled);
  glGetIntegerv(GL_BLEND_SRC_RGB, &state.blend_src_rgb);
  glGetIntegerv(GL_BLEND_DST_RGB, &state.blend_dst_rgb);
  glGetIntegerv(GL_BLEND_EQUATION_RGB, &state.blend_equation_rgb);
  return state;
}

void apply_alpha_blend_effect_state() {
  glDisable(GL_CULL_FACE);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void apply_additive_effect_state() {
  glDisable(GL_CULL_FACE);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

void restore_effect_render_state(const EffectRenderState& state) {
  glDepthMask(state.depth_mask_enabled);
  glBlendFunc(static_cast<GLenum>(state.blend_src_rgb),
              static_cast<GLenum>(state.blend_dst_rgb));
  Platform::set_blend_equation(static_cast<GLenum>(state.blend_equation_rgb));
  if (state.blend_enabled != 0U) {
    glEnable(GL_BLEND);
  } else {
    glDisable(GL_BLEND);
  }
  if (state.depth_test_enabled != 0U) {
    glEnable(GL_DEPTH_TEST);
  } else {
    glDisable(GL_DEPTH_TEST);
  }
  if (state.cull_enabled != 0U) {
    glEnable(GL_CULL_FACE);
  } else {
    glDisable(GL_CULL_FACE);
  }
}

} // namespace

auto CombatDustPipeline::initialize() -> bool {
  if (m_shader_cache == nullptr) {
    qWarning() << "CombatDustPipeline::initialize: null ShaderCache";
    return false;
  }

  initializeOpenGLFunctions();
  clear_gl_errors();

  m_dust_shader = m_shader_cache->get("combat_dust");
  if (m_dust_shader == nullptr) {
    m_dust_shader =
        m_shader_cache->load("combat_dust",
                             QStringLiteral(":/assets/shaders/combat_dust.vert"),
                             QStringLiteral(":/assets/shaders/combat_dust.frag"));
  }
  if (m_dust_shader == nullptr) {
    qWarning() << "CombatDustPipeline: Failed to get combat_dust shader";
    return false;
  }

  m_blood_shader = m_shader_cache->get("blood_pool");
  if (m_blood_shader == nullptr) {
    m_blood_shader =
        m_shader_cache->load("blood_pool",
                             QStringLiteral(":/assets/shaders/blood_pool.vert"),
                             QStringLiteral(":/assets/shaders/blood_pool.frag"));
    if (m_blood_shader == nullptr) {
      qWarning() << "CombatDustPipeline: Blood pools disabled; failed to load "
                    "blood_pool shader";
    }
  }

  cache_uniforms();

  if (!create_dust_geometry(m_dust_mesh, 12, 24) ||
      !create_dust_geometry(m_coarse_dust_mesh, 4, 8)) {
    qWarning() << "CombatDustPipeline: Failed to create dust geometry";
    return false;
  }

  if (!create_hearth_smoke_geometry()) {
    qWarning() << "CombatDustPipeline: Failed to create hearth smoke geometry";
    return false;
  }

  if (!create_fireball_geometry()) {
    qWarning() << "CombatDustPipeline: Failed to create fireball geometry";
    return false;
  }

  if (!create_metal_spark_geometry()) {
    qWarning() << "CombatDustPipeline: Failed to create metal spark geometry";
    return false;
  }

  if (!create_weapon_arc_geometry()) {
    qWarning() << "CombatDustPipeline: Failed to create weapon arc geometry";
    return false;
  }

  if (!create_lightning_geometry()) {
    qWarning() << "CombatDustPipeline: Failed to create lightning geometry";
    return false;
  }

  for (auto* mesh : {&m_dust_mesh,
                     &m_coarse_dust_mesh,
                     &m_hearth_smoke_mesh,
                     &m_fireball_mesh,
                     &m_metal_spark_mesh,
                     &m_weapon_arc_mesh,
                     &m_lightning_mesh}) {
    if (!bind_instances(*mesh, false)) {
      return false;
    }
  }

  if (m_blood_shader != nullptr &&
      (!create_blood_geometry() || !bind_instances(m_blood_mesh, true))) {
    qWarning() << "CombatDustPipeline: Blood pools disabled; failed to create "
                  "blood geometry";
    m_blood_mesh.reset();
    m_blood_shader = nullptr;
  }

  return is_initialized();
}

void CombatDustPipeline::shutdown() {
  release_geometry();
  m_blood_shader = nullptr;
  m_dust_shader = nullptr;
}

void CombatDustPipeline::release_geometry() {
  for (StaticMeshBuffers* mesh : {&m_dust_mesh,
                                  &m_coarse_dust_mesh,
                                  &m_hearth_smoke_mesh,
                                  &m_fireball_mesh,
                                  &m_metal_spark_mesh,
                                  &m_weapon_arc_mesh,
                                  &m_lightning_mesh,
                                  &m_blood_mesh}) {
    mesh->reset();
  }
}

void CombatDustPipeline::cache_uniforms() {
  m_uniforms = {};

  if (m_dust_shader != nullptr) {
    m_uniforms.effect_type = m_dust_shader->uniform_handle("u_effect_type");
    m_uniforms.camera_pos = m_dust_shader->uniform_handle("u_camera_pos");
  }
}

auto CombatDustPipeline::is_initialized() const -> bool {
  return m_dust_shader != nullptr && m_dust_mesh.vao.valid() &&
         m_hearth_smoke_mesh.vao.valid() && m_hearth_smoke_mesh.index_count > 0 &&
         m_dust_mesh.index_count > 0 && m_fireball_mesh.vao.valid() &&
         m_fireball_mesh.index_count > 0 && m_metal_spark_mesh.vao.valid() &&
         m_metal_spark_mesh.index_count > 0 && m_weapon_arc_mesh.vao.valid() &&
         m_weapon_arc_mesh.index_count > 0 && m_lightning_mesh.vao.valid() &&
         m_lightning_mesh.index_count > 0;
}

struct DustVertex {
  float position[3];
  float normal[3];
  float tex_coord[2];
};

namespace {

auto upload_dust_mesh(QOpenGLFunctions_3_3_Core& gl,
                      StaticMeshBuffers& mesh,
                      const char* label,
                      const std::vector<DustVertex>& vertices,
                      const std::vector<unsigned int>& indices) -> bool {
  return upload_static_effect_mesh(gl,
                                   mesh,
                                   label,
                                   vertices.data(),
                                   vertices.size(),
                                   sizeof(DustVertex),
                                   k_position_normal_texcoord_layout,
                                   indices);
}

} // namespace

auto CombatDustPipeline::create_dust_geometry(StaticMeshBuffers& mesh,
                                              int height_levels,
                                              int angle_segments) -> bool {
  initializeOpenGLFunctions();
  mesh.reset();
  clear_gl_errors();

  std::vector<DustVertex> vertices;
  std::vector<unsigned int> indices;

  constexpr float pi = std::numbers::pi_v<float>;

  constexpr float max_height = 1.0F;

  vertices.reserve(static_cast<size_t>((height_levels + 1) * (angle_segments + 1)));

  for (int h = 0; h <= height_levels; ++h) {
    float const height_t = static_cast<float>(h) / static_cast<float>(height_levels);
    float const y = height_t * max_height;

    float const radius_at_height = 1.0F - height_t * 0.3F;

    for (int a = 0; a <= angle_segments; ++a) {
      float const angle_t = static_cast<float>(a) / static_cast<float>(angle_segments);
      float const theta = angle_t * pi * 2.0F;
      float const x = radius_at_height * std::cos(theta);
      float const z = radius_at_height * std::sin(theta);

      DustVertex v{};
      v.position[0] = x;
      v.position[1] = y;
      v.position[2] = z;

      v.normal[0] = std::cos(theta);
      v.normal[1] = 0.3F;
      v.normal[2] = std::sin(theta);

      v.tex_coord[0] = angle_t;
      v.tex_coord[1] = height_t;
      vertices.push_back(v);
    }
  }

  indices.reserve(static_cast<size_t>(height_levels * angle_segments * 6));
  for (int h = 0; h < height_levels; ++h) {
    for (int a = 0; a < angle_segments; ++a) {
      auto const curr = static_cast<unsigned int>(h * (angle_segments + 1) + a);
      unsigned int const next = curr + static_cast<unsigned int>(angle_segments + 1);

      indices.push_back(curr);
      indices.push_back(next);
      indices.push_back(curr + 1);

      indices.push_back(curr + 1);
      indices.push_back(next);
      indices.push_back(next + 1);
    }
  }

  return upload_dust_mesh(*this, mesh, "dust", vertices, indices);
}

auto CombatDustPipeline::create_hearth_smoke_geometry() -> bool {
  initializeOpenGLFunctions();
  m_hearth_smoke_mesh.reset();
  clear_gl_errors();

  constexpr int wisp_count = 20;
  std::vector<DustVertex> vertices;
  std::vector<unsigned int> indices;
  vertices.reserve(wisp_count * 4);
  indices.reserve(wisp_count * 6);
  for (int wisp = 0; wisp < wisp_count; ++wisp) {
    const auto first = static_cast<unsigned int>(vertices.size());
    for (int corner = 0; corner < 4; ++corner) {
      const float u = static_cast<float>(corner % 2);
      const float v = static_cast<float>(corner / 2);
      DustVertex vertex{};
      vertex.position[0] = u * 2.0F - 1.0F;
      vertex.position[1] = v * 2.0F - 1.0F;
      vertex.normal[0] = static_cast<float>(wisp) / wisp_count;
      vertex.normal[2] = 1.0F;
      vertex.tex_coord[0] = u;
      vertex.tex_coord[1] = v;
      vertices.push_back(vertex);
    }
    indices.insert(indices.end(),
                   {first, first + 1U, first + 2U, first + 2U, first + 1U, first + 3U});
  }
  return upload_dust_mesh(
      *this, m_hearth_smoke_mesh, "hearth smoke", vertices, indices);
}

auto CombatDustPipeline::create_fireball_geometry() -> bool {
  initializeOpenGLFunctions();
  m_fireball_mesh.reset();
  clear_gl_errors();

  std::vector<DustVertex> vertices;
  std::vector<unsigned int> indices;

  constexpr int latitude_segments = 12;
  constexpr int longitude_segments = 24;
  constexpr float pi = std::numbers::pi_v<float>;

  vertices.reserve(
      static_cast<size_t>((latitude_segments + 1) * (longitude_segments + 1)));
  indices.reserve(static_cast<size_t>(latitude_segments * longitude_segments * 6));

  for (int lat = 0; lat <= latitude_segments; ++lat) {
    float const v = static_cast<float>(lat) / static_cast<float>(latitude_segments);
    float const theta = v * pi;
    float const sin_theta = std::sin(theta);
    float const cos_theta = std::cos(theta);

    for (int lon = 0; lon <= longitude_segments; ++lon) {
      float const u = static_cast<float>(lon) / static_cast<float>(longitude_segments);
      float const phi = u * pi * 2.0F;
      float const sin_phi = std::sin(phi);
      float const cos_phi = std::cos(phi);

      DustVertex vertex{};
      vertex.position[0] = sin_theta * cos_phi;
      vertex.position[1] = cos_theta;
      vertex.position[2] = sin_theta * sin_phi;
      vertex.normal[0] = vertex.position[0];
      vertex.normal[1] = vertex.position[1];
      vertex.normal[2] = vertex.position[2];
      vertex.tex_coord[0] = u;
      vertex.tex_coord[1] = v;
      vertices.push_back(vertex);
    }
  }

  int const row = longitude_segments + 1;
  for (int lat = 0; lat < latitude_segments; ++lat) {
    for (int lon = 0; lon < longitude_segments; ++lon) {
      auto const a = static_cast<unsigned int>(lat * row + lon);
      unsigned int const b = a + 1U;
      unsigned int const c = a + static_cast<unsigned int>(row) + 1U;
      unsigned int const d = a + static_cast<unsigned int>(row);
      indices.push_back(a);
      indices.push_back(b);
      indices.push_back(c);
      indices.push_back(c);
      indices.push_back(d);
      indices.push_back(a);
    }
  }

  return upload_dust_mesh(*this, m_fireball_mesh, "fireball", vertices, indices);
}

auto CombatDustPipeline::create_metal_spark_geometry() -> bool {
  initializeOpenGLFunctions();
  m_metal_spark_mesh.reset();
  clear_gl_errors();

  std::vector<DustVertex> vertices;
  std::vector<unsigned int> indices;

  constexpr int ray_count = 10;
  constexpr float pi = std::numbers::pi_v<float>;
  vertices.reserve(static_cast<std::size_t>(ray_count * 4));
  indices.reserve(static_cast<std::size_t>(ray_count * 6));

  for (int ray = 0; ray < ray_count; ++ray) {
    float const seed =
        std::fmod(std::sin(static_cast<float>(ray + 1) * 78.233F) * 43758.5453F, 1.0F);
    float const unit_seed = seed < 0.0F ? seed + 1.0F : seed;
    float const angle =
        (static_cast<float>(ray) + unit_seed * 0.42F) * (2.0F * pi / ray_count);
    float const elevation = -0.44F + unit_seed * 1.48F;
    QVector3D direction(std::cos(angle) * std::cos(elevation),
                        std::sin(elevation),
                        std::sin(angle) * std::cos(elevation));
    direction.normalize();

    QVector3D side = QVector3D::crossProduct(direction, QVector3D(0.0F, 1.0F, 0.0F));
    if (side.lengthSquared() < 1.0e-5F) {
      side = QVector3D(1.0F, 0.0F, 0.0F);
    } else {
      side.normalize();
    }

    float const base_distance = 0.05F + unit_seed * 0.05F;
    float const tip_distance = 0.58F + unit_seed * 0.36F;
    float const base_width = 0.030F + unit_seed * 0.012F;
    float const tip_width = base_width * 0.28F;
    QVector3D const base = direction * base_distance;
    QVector3D const tip = direction * tip_distance;

    auto append_vertex =
        [&vertices, &direction](const QVector3D& position, float along, float across) {
          DustVertex vertex{};
          vertex.position[0] = position.x();
          vertex.position[1] = position.y();
          vertex.position[2] = position.z();
          vertex.normal[0] = direction.x();
          vertex.normal[1] = direction.y();
          vertex.normal[2] = direction.z();
          vertex.tex_coord[0] = along;
          vertex.tex_coord[1] = across;
          vertices.push_back(vertex);
        };

    unsigned int const first = static_cast<unsigned int>(vertices.size());
    append_vertex(base - side * base_width, 0.0F, 0.0F);
    append_vertex(base + side * base_width, 0.0F, 1.0F);
    append_vertex(tip - side * tip_width, 1.0F, 0.0F);
    append_vertex(tip + side * tip_width, 1.0F, 1.0F);
    indices.insert(indices.end(),
                   {first, first + 1U, first + 2U, first + 2U, first + 1U, first + 3U});
  }

  return upload_dust_mesh(*this, m_metal_spark_mesh, "metal spark", vertices, indices);
}

auto CombatDustPipeline::create_weapon_arc_geometry() -> bool {
  initializeOpenGLFunctions();
  m_weapon_arc_mesh.reset();
  clear_gl_errors();

  std::vector<DustVertex> vertices;
  std::vector<unsigned int> indices;

  constexpr int segment_count = 96;
  constexpr int band_count = 6;
  constexpr float pi = std::numbers::pi_v<float>;
  constexpr float inner_radius = 0.50F;
  vertices.reserve(static_cast<std::size_t>((segment_count + 1) * (band_count + 1)));
  indices.reserve(static_cast<std::size_t>(segment_count * band_count * 6));

  for (int segment = 0; segment <= segment_count; ++segment) {
    float const along = static_cast<float>(segment) / static_cast<float>(segment_count);
    float const angle = (along - 0.5F) * 2.0F * pi;
    float const sin_a = std::sin(angle);
    float const cos_a = std::cos(angle);
    for (int band = 0; band <= band_count; ++band) {
      float const across = static_cast<float>(band) / static_cast<float>(band_count);
      float const ring = inner_radius + (1.0F - inner_radius) * across;
      DustVertex vertex{};
      vertex.position[0] = sin_a * ring;
      vertex.position[1] = 0.0F;
      vertex.position[2] = cos_a * ring;
      vertex.normal[0] = 0.0F;
      vertex.normal[1] = 1.0F;
      vertex.normal[2] = 0.0F;
      vertex.tex_coord[0] = along;
      vertex.tex_coord[1] = across;
      vertices.push_back(vertex);
    }
  }

  auto const stride = static_cast<unsigned int>(band_count + 1);
  for (int segment = 0; segment < segment_count; ++segment) {
    for (int band = 0; band < band_count; ++band) {
      unsigned int const a =
          static_cast<unsigned int>(segment) * stride + static_cast<unsigned int>(band);
      unsigned int const b = a + stride;
      indices.insert(indices.end(), {a, b, a + 1U, a + 1U, b, b + 1U});
    }
  }

  return upload_dust_mesh(*this, m_weapon_arc_mesh, "weapon arc", vertices, indices);
}

// One ribbon for the trunk and one for each fork. The shader bends them, so a
// vertex only says which ribbon it is on, how far along, and on which edge.
auto CombatDustPipeline::create_lightning_geometry() -> bool {
  initializeOpenGLFunctions();
  m_lightning_mesh.reset();
  clear_gl_errors();

  constexpr int trunk_steps = 56;
  constexpr int fork_steps = 14;
  constexpr int fork_count = 6;

  std::vector<DustVertex> vertices;
  std::vector<unsigned int> indices;
  for (int ribbon = 0; ribbon <= fork_count; ++ribbon) {
    int const steps = ribbon == 0 ? trunk_steps : fork_steps;
    for (int step = 0; step <= steps; ++step) {
      float const along = static_cast<float>(step) / static_cast<float>(steps);
      auto const first = static_cast<unsigned int>(vertices.size());
      for (int edge = 0; edge < 2; ++edge) {
        DustVertex vertex{};
        vertex.position[0] = static_cast<float>(ribbon);
        vertex.position[1] = along;
        vertex.position[2] = static_cast<float>((edge * 2) - 1);
        vertex.normal[1] = 1.0F;
        vertex.tex_coord[0] = static_cast<float>(edge);
        vertex.tex_coord[1] = along;
        vertices.push_back(vertex);
      }
      if (step < steps) {
        indices.insert(
            indices.end(),
            {first, first + 1U, first + 2U, first + 2U, first + 1U, first + 3U});
      }
    }
  }
  return upload_dust_mesh(*this, m_lightning_mesh, "lightning", vertices, indices);
}

auto CombatDustPipeline::create_blood_geometry() -> bool {
  initializeOpenGLFunctions();
  m_blood_mesh.reset();
  clear_gl_errors();

  std::vector<DustVertex> vertices;
  std::vector<unsigned int> indices;

  constexpr int segments = 16;
  constexpr float pi = std::numbers::pi_v<float>;

  vertices.reserve(static_cast<size_t>(segments + 1));
  indices.reserve(static_cast<size_t>(segments * 3));

  DustVertex center{};
  center.position[0] = 0.0F;
  center.position[1] = 0.0F;
  center.position[2] = 0.0F;
  center.normal[0] = 0.0F;
  center.normal[1] = 1.0F;
  center.normal[2] = 0.0F;
  center.tex_coord[0] = 0.5F;
  center.tex_coord[1] = 0.5F;
  vertices.push_back(center);

  for (int i = 0; i < segments; ++i) {
    float const angle =
        static_cast<float>(i) / static_cast<float>(segments) * pi * 2.0F;
    float const x = std::cos(angle);
    float const z = std::sin(angle);

    DustVertex vertex{};
    vertex.position[0] = x;
    vertex.position[1] = 0.0F;
    vertex.position[2] = z;
    vertex.normal[0] = 0.0F;
    vertex.normal[1] = 1.0F;
    vertex.normal[2] = 0.0F;
    vertex.tex_coord[0] = 0.5F + 0.5F * x;
    vertex.tex_coord[1] = 0.5F + 0.5F * z;
    vertices.push_back(vertex);
  }

  for (int i = 1; i <= segments; ++i) {
    auto const next = static_cast<unsigned int>((i % segments) + 1);
    indices.push_back(0);
    indices.push_back(static_cast<unsigned int>(i));
    indices.push_back(next);
  }

  return upload_dust_mesh(*this, m_blood_mesh, "blood", vertices, indices);
}

auto CombatDustPipeline::bind_instances(StaticMeshBuffers& mesh, bool blood) -> bool {
  mesh.instance_buffer = BufferHandle::create();
  if (!mesh.instance_buffer) {
    return false;
  }
  glBindVertexArray(mesh.vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, mesh.instance_buffer.id());
  const GLsizei stride = blood ? sizeof(BloodInstance) : sizeof(DustInstance);
  const auto bind = [&](GLuint slot, GLint size, std::size_t offset) {
    glEnableVertexAttribArray(slot);
    glVertexAttribPointer(
        slot, size, GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(offset));
    glVertexAttribDivisor(slot, 1U);
  };
  static_assert(offsetof(BloodInstance, mvp) == offsetof(DustInstance, mvp));
  for (GLuint i = 0U; i < 4U; ++i) {
    bind(3U + i, 4, offsetof(DustInstance, mvp) + 4U * i * sizeof(float));
  }
  if (blood) {
    bind(7U, 4, offsetof(BloodInstance, shape));
    bind(8U, 1, offsetof(BloodInstance, seed));
  } else {
    for (GLuint i = 0U; i < 4U; ++i) {
      bind(7U + i, 4, offsetof(DustInstance, model) + 4U * i * sizeof(float));
    }
    bind(11U, 4, offsetof(DustInstance, center_radius));
    bind(12U, 4, offsetof(DustInstance, color_time));
    bind(13U, 2, offsetof(DustInstance, intensity_span));
  }
  glBindVertexArray(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  return check_gl_error("CombatDustPipeline", "effect instance attributes");
}

void CombatDustPipeline::draw_instances(const StaticMeshBuffers& mesh,
                                        const void* instances,
                                        std::size_t count,
                                        std::size_t stride) {
  glBindVertexArray(mesh.vao.id());
  glBindBuffer(GL_ARRAY_BUFFER, mesh.instance_buffer.id());
  const auto bytes = count * stride;
  glBufferData(
      GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(bytes), instances, GL_STREAM_DRAW);
  note_buffer_storage(bytes, true);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  tally_draw(static_cast<std::size_t>(mesh.index_count), count);
  glDrawElementsInstanced(GL_TRIANGLES,
                          mesh.index_count,
                          GL_UNSIGNED_INT,
                          nullptr,
                          static_cast<GLsizei>(count));
  glBindVertexArray(0);
}

namespace {

auto billboard_effect_type(EffectBatchCmd::Kind kind) -> EffectType {
  switch (kind) {
  case EffectBatchCmd::Kind::BuildingFlame:
    return EffectType::Flame;
  case EffectBatchCmd::Kind::BurningFlame:
    return EffectType::BurningFlame;
  case EffectBatchCmd::Kind::Fireball:
    return EffectType::Fireball;
  case EffectBatchCmd::Kind::StoneImpact:
    return EffectType::StoneImpact;
  case EffectBatchCmd::Kind::MetalSpark:
    return EffectType::MetalSpark;
  case EffectBatchCmd::Kind::WeaponArc:
    return EffectType::WeaponArc;
  case EffectBatchCmd::Kind::HearthSmoke:
    return EffectType::HearthSmoke;
  case EffectBatchCmd::Kind::Lightning:
    return EffectType::Lightning;
  default:
    return EffectType::Dust;
  }
}

} // namespace

auto CombatDustPipeline::effect_mesh(EffectType type) -> StaticMeshBuffers& {
  switch (type) {
  case EffectType::Fireball:
    return m_fireball_mesh;
  case EffectType::MetalSpark:
    return m_metal_spark_mesh;
  case EffectType::WeaponArc:
    return m_weapon_arc_mesh;
  case EffectType::Lightning:
    return m_lightning_mesh;
  case EffectType::HearthSmoke:
  case EffectType::Flame:
    return m_hearth_smoke_mesh;
  default:
    return GraphicsSettings::instance().profile().quality == GraphicsQuality::Low
               ? m_coarse_dust_mesh
               : m_dust_mesh;
  }
}

void CombatDustPipeline::draw_dust_effects(const PreparedBatch& prepared,
                                           PipelineDrawContext& context) {
  if (!is_initialized() || prepared.count == 0) {
    return;
  }
  // DrawQueue splits at each change of effect kind. Preserve the order of
  // translucent particles within the run, including overlapping impacts.
  auto const& queue = context.queue;
  const auto type = billboard_effect_type(
      std::get<EffectBatchCmdIndex>(queue.get_sorted(prepared.start)).kind);
  m_dust_instances.clear();
  m_dust_instances.reserve(prepared.count);
  for (std::size_t idx = prepared.start; idx < prepared.end(); ++idx) {
    auto const& cmd = std::get<EffectBatchCmdIndex>(queue.get_sorted(idx));
    if (cmd.intensity < k_min_dust_intensity) {
      continue;
    }
    QMatrix4x4 model;
    if (type == EffectType::MetalSpark) {
      model = spark_model_matrix(cmd.position, cmd.radius, cmd.direction);
    } else if (type == EffectType::WeaponArc) {
      model =
          weapon_arc_model_matrix(cmd.position, cmd.radius, cmd.direction, cmd.tilt);
    } else if (type == EffectType::Lightning) {
      model = lightning_model_matrix(cmd.position, cmd.direction);
    } else {
      model.translate(cmd.position);
      model.scale(cmd.radius);
    }
    const QMatrix4x4 mvp = context.frame.view_proj * model;
    auto& instance = m_dust_instances.emplace_back();
    std::copy_n(mvp.constData(), instance.mvp.size(), instance.mvp.begin());
    std::copy_n(model.constData(), instance.model.size(), instance.model.begin());
    instance.center_radius = {
        cmd.position.x(), cmd.position.y(), cmd.position.z(), cmd.radius};
    instance.color_time = {cmd.color.x(), cmd.color.y(), cmd.color.z(), cmd.time};
    instance.intensity_span = {cmd.intensity, cmd.span};
  }
  if (m_dust_instances.empty()) {
    return;
  }
  const auto state = capture_effect_render_state();
  m_dust_shader->use();
  if (type == EffectType::Fireball || type == EffectType::MetalSpark ||
      type == EffectType::WeaponArc || type == EffectType::Lightning) {
    apply_additive_effect_state();
  } else {
    apply_alpha_blend_effect_state();
  }
  m_dust_shader->set_uniform(m_uniforms.effect_type, static_cast<int>(type));
  m_dust_shader->set_uniform(m_uniforms.camera_pos, m_view_position);
  draw_instances(effect_mesh(type),
                 m_dust_instances.data(),
                 m_dust_instances.size(),
                 sizeof(DustInstance));
  restore_effect_render_state(state);
  context.state.bound_shader = nullptr;
}

void CombatDustPipeline::draw_blood_pools(const PreparedBatch& prepared,
                                          PipelineDrawContext& context) {
  if (!is_initialized() || m_blood_shader == nullptr || !m_blood_mesh.drawable()) {
    return;
  }
  // Draw the sorted run in order, preserving blending. Previously each mark
  // changed six uniforms and issued its own indexed draw, even in a batch.
  m_blood_instances.clear();
  m_blood_instances.reserve(prepared.count);
  for (std::size_t idx = prepared.start; idx < prepared.end(); ++idx) {
    const auto& blood = std::get<EffectBatchCmdIndex>(context.queue.get_sorted(idx));
    if (blood.alpha_scale <= 0.0F || blood.radius <= 0.0F) {
      continue;
    }
    QMatrix4x4 model;
    model.translate(blood.position);
    model.scale(blood.radius, 1.0F, blood.radius);
    const auto mvp = context.frame.view_proj * model;
    auto& instance = m_blood_instances.emplace_back();
    std::copy_n(mvp.constData(), instance.mvp.size(), instance.mvp.begin());
    instance.shape = {
        blood.radius, blood.alpha_scale, blood.rotation, blood.aspect_ratio};
    instance.seed = blood.seed;
  }
  if (m_blood_instances.empty()) {
    return;
  }

  GLboolean const cull_enabled = glIsEnabled(GL_CULL_FACE);
  GLboolean const depth_test_enabled = glIsEnabled(GL_DEPTH_TEST);
  GLboolean const blend_enabled = glIsEnabled(GL_BLEND);
  GLboolean const polygon_offset_enabled = glIsEnabled(GL_POLYGON_OFFSET_FILL);
  GLboolean depth_mask_enabled = GL_TRUE;
  glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_mask_enabled);

  GLfloat polygon_offset_factor = 0.0F;
  GLfloat polygon_offset_units = 0.0F;
  glGetFloatv(GL_POLYGON_OFFSET_FACTOR, &polygon_offset_factor);
  glGetFloatv(GL_POLYGON_OFFSET_UNITS, &polygon_offset_units);

  glDisable(GL_CULL_FACE);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(-1.0F, -1.0F);

  m_blood_shader->use();
  draw_instances(m_blood_mesh,
                 m_blood_instances.data(),
                 m_blood_instances.size(),
                 sizeof(BloodInstance));
  context.state.bound_shader = nullptr;

  glPolygonOffset(polygon_offset_factor, polygon_offset_units);
  if (polygon_offset_enabled == 0U) {
    glDisable(GL_POLYGON_OFFSET_FILL);
  }
  glDepthMask(depth_mask_enabled);
  if (blend_enabled == 0U) {
    glDisable(GL_BLEND);
  }
  if (depth_test_enabled != 0U) {
    glEnable(GL_DEPTH_TEST);
  } else {
    glDisable(GL_DEPTH_TEST);
  }
  if (cull_enabled != 0U) {
    glEnable(GL_CULL_FACE);
  }
}

} // namespace Render::GL::BackendPipelines
