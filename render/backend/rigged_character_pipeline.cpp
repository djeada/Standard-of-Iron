#include "render/backend/rigged_character_pipeline.h"

#include <QDebug>
#include <QOpenGLContext>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLVersionFunctionsFactory>

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

#include "render/backend/character_wear_binding.h"
#include "render/frame/bone_palette_arena.h"
#include "render/frame/draw_commands.h"
#include "render/geom/rigged_mesh.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/shader_cache.h"
#include "render/gl/texture.h"
#include "render/gl/ubo_bindings.h"

namespace Render::GL::BackendPipelines {

namespace {

auto gl_funcs() -> QOpenGLFunctions_3_3_Core* {
  auto* ctx = QOpenGLContext::currentContext();
  if (ctx == nullptr) {
    return nullptr;
  }
  return QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(ctx);
}

void pack_cmd_palette(const RiggedCreatureCmd& cmd, float* dst) {
  if (!cmd.palette_frames_resident || cmd.bone_palette_next == nullptr ||
      cmd.palette_lerp <= 1.0e-4F) {
    BonePaletteArena::pack_palette_for_gpu(cmd.bone_palette, dst);
    return;
  }

  thread_local std::vector<QMatrix4x4> blended;
  const auto bones =
      std::min<std::size_t>(cmd.bone_count, BonePaletteArena::k_palette_width);
  blended.resize(BonePaletteArena::k_palette_width);
  float const weight = std::clamp(cmd.palette_lerp, 0.0F, 1.0F);
  for (std::size_t b = 0; b < bones; ++b) {
    const float* first = cmd.bone_palette[b].constData();
    const float* second = cmd.bone_palette_next[b].constData();
    float* out = blended[b].data();
    for (std::size_t i = 0; i < BonePaletteArena::k_matrix_floats; ++i) {
      out[i] = first[i] + (second[i] - first[i]) * weight;
    }
  }
  for (std::size_t b = bones; b < BonePaletteArena::k_palette_width; ++b) {
    blended[b] = QMatrix4x4{};
  }
  BonePaletteArena::pack_palette_for_gpu(blended.data(), dst);
}

void copy_palette_to_scratch(const RiggedCreatureCmd& cmd,
                             std::vector<float>& scratch) {
  scratch.resize(BonePaletteArena::k_palette_floats);
  pack_cmd_palette(cmd, scratch.data());
}

void flatten_role_colors(
    const RiggedCreatureCmd& cmd,
    std::array<float, RiggedCreatureCmd::k_max_role_colors * 3>& out_flat) {
  out_flat.fill(0.0F);
  const auto role_colors = cmd.role_colors != nullptr ? cmd.role_colors->view()
                                                      : std::span<const QVector3D>{};
  const auto n = std::min<std::size_t>(cmd.role_color_count, role_colors.size());
  for (std::size_t i = 0; i < n; ++i) {
    out_flat[i * 3 + 0] = role_colors[i].x();
    out_flat[i * 3 + 1] = role_colors[i].y();
    out_flat[i * 3 + 2] = role_colors[i].z();
  }
}

void set_role_palette_uniforms(GL::Shader* shader,
                               GL::Shader::UniformHandle colors_handle,
                               GL::Shader::UniformHandle count_handle,
                               const RiggedCreatureCmd& cmd) {
  if (shader == nullptr) {
    return;
  }
  if (count_handle != GL::Shader::InvalidUniform) {
    shader->set_uniform(count_handle, static_cast<int>(cmd.role_color_count));
  }
  if (colors_handle == GL::Shader::InvalidUniform) {
    return;
  }

  std::array<float, RiggedCreatureCmd::k_max_role_colors * 3> flat{};
  flatten_role_colors(cmd, flat);
  shader->set_uniform_vec3_array(
      colors_handle,
      flat.data(),
      static_cast<int>(RiggedCreatureCmd::k_max_role_colors));
}

} // namespace

auto RiggedCharacterPipeline::initialize() -> bool {
  if (m_shader_cache == nullptr) {
    qWarning() << "RiggedCharacterPipeline::initialize: null ShaderCache";
    return false;
  }

  m_shader = m_shader_cache->get(QStringLiteral("character_skinned"));
  if (m_shader == nullptr) {
    qWarning() << "RiggedCharacterPipeline: Failed to load character_skinned shader";
    return false;
  }

  m_variant_shaders[0] = m_shader;
  std::size_t slot = 1U;
  for (const auto& [suffix, variant] : ShaderCache::k_character_variants) {
    (void)variant;

    GL::Shader* specialised = m_shader_cache->get(QStringLiteral("character_skinned_") +
                                                  QString::fromLatin1(suffix));
    m_variant_shaders[slot] = (specialised != nullptr) ? specialised : m_shader;
    ++slot;
  }

  cache_uniforms();

  for (GL::Shader* shader : m_variant_shaders) {
    if (shader != nullptr) {
      shader->bind_uniform_block("BonePalette", k_bone_palette_binding_point);
    }
  }

  return is_initialized();
}

// The OpenGL 3.3 floor has no SSBOs. Keep the existing indexed mesh VAO
// and stream instance constants through a single RGBA32F texture buffer.
// A batch starts with the shared fragment shader's 32-color palettes.
void RiggedCharacterPipeline::initialize_buffered_instances() {
  auto* gl = gl_funcs();
  if (gl == nullptr || m_shader_cache == nullptr) {
    return;
  }
  GLint limit = 0;
  gl->glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &limit);
  if (limit < 65536) {
    return;
  }
  auto* shader = m_shader_cache->load(
      QStringLiteral("character_skinned_buffered"),
      QStringLiteral(":/assets/shaders/character_skinned_buffered.vert"),
      QStringLiteral(":/assets/shaders/character_skinned_gpu_instanced.frag"));
  if (shader == nullptr) {
    return;
  }
  m_instance_texture = TextureHandle::create();
  m_instance_buffer = BufferHandle::create();
  if (!m_instance_texture || !m_instance_buffer) {
    return;
  }
  m_capacity_texels =
      std::min<std::size_t>(static_cast<std::size_t>(limit), 256U * 1024U);
  const auto bytes = m_capacity_texels * sizeof(m_instance_texels.front());
  gl->glBindBuffer(GL_TEXTURE_BUFFER, m_instance_buffer.id());
  gl->glBufferData(
      GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>(bytes), nullptr, GL_STREAM_DRAW);
  note_buffer_storage(bytes, false);
  gl->glBindBuffer(GL_TEXTURE_BUFFER, 0);
  gl->glActiveTexture(GL_TEXTURE0);
  gl->glBindTexture(GL_TEXTURE_BUFFER, m_instance_texture.id());
  gl->glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, m_instance_buffer.id());
  gl->glBindTexture(GL_TEXTURE_BUFFER, 0);
  if (gl->glGetError() != GL_NO_ERROR) {
    qWarning()
        << "RiggedCharacterPipeline: unavailable texture buffer, using single draws";
    return;
  }
  m_buffered_shader = shader;
}

auto RiggedCharacterPipeline::draw_buffered_instances(
    std::span<const RiggedCreatureCmd* const> commands,
    const QMatrix4x4& view_proj,
    const QVector3D& camera_position) -> std::size_t {
  if (m_buffered_shader == nullptr || commands.empty() || commands.front() == nullptr ||
      m_meshes == nullptr) {
    return 0U;
  }
  auto* gl = gl_funcs();
  auto const* mesh = commands.front()->mesh;
  const std::size_t bones = commands.front()->bone_count;
  if (gl == nullptr || mesh == nullptr || bones == 0U ||
      bones > RiggedCreatureCmd::k_max_owned_bones) {
    return 0U;
  }
  // Validate the entire run before drawing the first slice. A failed
  // fallback must never submit part of an army twice.
  for (const auto* cmd : commands) {
    if (cmd == nullptr || cmd->mesh != mesh || cmd->bone_count != bones ||
        cmd->bone_palette == nullptr || cmd->texture != nullptr) {
      return 0U;
    }
  }
  if (!m_meshes->ensure(*mesh)) {
    return 0U;
  }
  constexpr auto k_roles = RiggedCreatureCmd::k_max_role_colors;
  static_assert(k_roles == 32U);
  constexpr std::size_t k_header_texels = 8U;
  const auto stride = k_header_texels + 3U * bones;
  const auto per_slice = m_capacity_texels / (k_roles + stride);

  auto& shader = *m_buffered_shader;
  shader.use();
  m_last_bound_shader = &shader;
  shader.set_uniform("u_view_proj", view_proj);
  shader.set_uniform("u_camera_position", camera_position);
  shader.set_uniform("u_bone_count", static_cast<int>(bones));
  shader.set_uniform("u_role_color_tbo", 0);
  bind_character_wear_volume(shader,
                             shader.optional_uniform_handle("u_wear_volume"),
                             shader.optional_uniform_handle("u_has_wear_volume"),
                             m_wear_volume);
  gl->glActiveTexture(GL_TEXTURE0);
  gl->glBindTexture(GL_TEXTURE_BUFFER, m_instance_texture.id());
  gl->glBindBuffer(GL_TEXTURE_BUFFER, m_instance_buffer.id());
  std::size_t draws = 0;
  while (!commands.empty()) {
    const auto count = std::min(per_slice, commands.size());
    const auto header = count * k_roles;
    const auto texels = header + count * stride;
    m_instance_texels.resize(texels);
    for (std::size_t i = 0; i < count; ++i) {
      const auto& cmd = *commands[i];
      const auto colors = cmd.role_colors != nullptr ? cmd.role_colors->view()
                                                     : std::span<const QVector3D>{};
      const auto roles =
          std::min<std::size_t>({colors.size(), cmd.role_color_count, k_roles});
      for (std::size_t r = 0; r < roles; ++r) {
        const auto& c = colors[r];
        m_instance_texels[i * k_roles + r] = {c.x(), c.y(), c.z(), 1.0F};
      }
      auto* dst = m_instance_texels.data() + header + i * stride;
      std::memcpy(dst, cmd.world.constData(), 16U * sizeof(float));
      dst[4] = {cmd.color.x(), cmd.color.y(), cmd.color.z(), cmd.alpha};
      dst[5] = {cmd.variation_scale.x(),
                cmd.variation_scale.y(),
                cmd.variation_scale.z(),
                static_cast<float>(cmd.material_id)};
      dst[6] = {cmd.wear_params.x(),
                cmd.wear_params.y(),
                cmd.wear_params.z(),
                cmd.wear_params.w()};
      dst[7] = {static_cast<float>(roles),
                0.0F,
                cmd.character_motion.packed(),
                cmd.eyelid_closure};
      const bool interpolate = cmd.palette_frames_resident &&
                               cmd.bone_palette_next != nullptr &&
                               cmd.palette_lerp > 1.0e-4F;
      const float t = std::clamp(cmd.palette_lerp, 0.0F, 1.0F);
      // Bone palettes are affine. Pack three rows and reconstruct the
      // constant last row in the vertex shader.
      for (std::size_t b = 0; b < bones; ++b) {
        const auto* a = cmd.bone_palette[b].constData();
        const auto* next = interpolate ? cmd.bone_palette_next[b].constData() : nullptr;
        for (std::size_t row = 0; row < 3; ++row) {
          auto& out = dst[k_header_texels + b * 3U + row];
          for (std::size_t column = 0; column < 4; ++column) {
            const auto idx = column * 4U + row;
            out[column] = next != nullptr ? a[idx] + (next[idx] - a[idx]) * t : a[idx];
          }
        }
      }
    }
    const auto texel_bytes = sizeof(m_instance_texels.front());
    if (m_cursor_texels + texels > m_capacity_texels) {
      const auto bytes = m_capacity_texels * texel_bytes;
      gl->glBufferData(
          GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>(bytes), nullptr, GL_STREAM_DRAW);
      note_buffer_storage(bytes, false);
      m_cursor_texels = 0U;
    }
    gl->glBufferSubData(GL_TEXTURE_BUFFER,
                        static_cast<GLintptr>(m_cursor_texels * texel_bytes),
                        static_cast<GLsizeiptr>(texels * texel_bytes),
                        m_instance_texels.data());
    note_buffer_transfer(texels * texel_bytes);
    shader.set_uniform("u_role_color_base", static_cast<int>(m_cursor_texels));
    shader.set_uniform("u_instance_base", static_cast<int>(m_cursor_texels + header));
    m_meshes->draw(*mesh, count);
    ++draws;
    commands = commands.subspan(count);
    m_cursor_texels += texels;
  }
  gl->glBindBuffer(GL_TEXTURE_BUFFER, 0);
  gl->glBindTexture(GL_TEXTURE_BUFFER, 0);
  return draws;
}

auto RiggedCharacterPipeline::variant_for_material(int material_id) -> std::size_t {
  switch (material_id) {
  case 6:
    return 2U;
  case 7:
    return 3U;
  case 8:
    return 4U;
  default:
    return 1U;
  }
}

void RiggedCharacterPipeline::shutdown() {
  m_shader = nullptr;
  m_uniforms = Uniforms{};
  m_variant_shaders = {};
  m_variant_uniforms = {};
  m_last_bound_shader = nullptr;

  m_buffered_shader = nullptr;
  m_instance_texture.reset();
  m_instance_buffer.reset();
  m_cursor_texels = m_capacity_texels = 0;
  m_palette_ubo.reset();
  m_palette_ubo_capacity_bytes = 0;
}

void RiggedCharacterPipeline::cache_uniforms() {
  auto cache_for = [](GL::Shader* shader) {
    Uniforms uniforms{};
    if (shader == nullptr) {
      return uniforms;
    }
    uniforms.view_proj = shader->uniform_handle("u_view_proj");
    uniforms.model = shader->uniform_handle("u_model");
    uniforms.variation_scale = shader->optional_uniform_handle("u_variation_scale");
    uniforms.color = shader->uniform_handle("u_color");
    uniforms.wear_params = shader->optional_uniform_handle("u_wear_params");
    uniforms.character_motion = shader->optional_uniform_handle("u_character_motion");
    uniforms.eyelid_closure = shader->optional_uniform_handle("u_eyelid_closure");
    uniforms.alpha = shader->uniform_handle("u_alpha");
    uniforms.use_texture = shader->optional_uniform_handle("u_use_texture");
    uniforms.texture = shader->optional_uniform_handle("u_texture");
    uniforms.material_id = shader->optional_uniform_handle("u_material_id");
    uniforms.role_colors = shader->optional_uniform_handle("u_role_colors[0]");
    uniforms.role_color_count = shader->optional_uniform_handle("u_role_color_count");
    uniforms.light_dir = shader->optional_uniform_handle("u_light_dir");
    uniforms.ambient_strength = shader->optional_uniform_handle("u_ambient_strength");
    uniforms.camera_position = shader->uniform_handle("u_camera_position");
    uniforms.wear_volume = shader->optional_uniform_handle("u_wear_volume");
    uniforms.has_wear_volume = shader->optional_uniform_handle("u_has_wear_volume");
    return uniforms;
  };

  for (std::size_t i = 0; i < k_variant_count; ++i) {
    m_variant_uniforms[i] = cache_for(m_variant_shaders[i]);
  }
  m_uniforms = m_variant_uniforms[0];
}

auto RiggedCharacterPipeline::is_initialized() const -> bool {
  return m_shader != nullptr && m_uniforms.view_proj != GL::Shader::InvalidUniform &&
         m_uniforms.model != GL::Shader::InvalidUniform;
}

auto RiggedCharacterPipeline::draw(const RiggedCreatureCmd& cmd,
                                   const QMatrix4x4& view_proj,
                                   const QVector3D& camera_position) -> bool {
  if (!is_initialized() || cmd.mesh == nullptr) {
    return false;
  }

  const std::size_t variant = variant_for_material(static_cast<int>(cmd.material_id));
  GL::Shader* shader =
      (m_variant_shaders[variant] != nullptr) ? m_variant_shaders[variant] : m_shader;
  const Uniforms& uniforms = (m_variant_shaders[variant] != nullptr)
                                 ? m_variant_uniforms[variant]
                                 : m_uniforms;

  shader->use();
  m_last_bound_shader = shader;
  shader->set_uniform(uniforms.view_proj, view_proj);
  shader->set_uniform(uniforms.model, cmd.world);
  shader->set_uniform(uniforms.light_dir, m_frame_environment->light_direction());
  shader->set_uniform(uniforms.ambient_strength,
                      m_frame_environment->ambient_strength());
  shader->set_uniform(uniforms.camera_position, camera_position);
  if (uniforms.variation_scale != GL::Shader::InvalidUniform) {
    shader->set_uniform(uniforms.variation_scale, cmd.variation_scale);
  }
  shader->set_uniform(uniforms.color, cmd.color);
  if (uniforms.character_motion != GL::Shader::InvalidUniform) {
    shader->set_uniform(uniforms.character_motion, cmd.character_motion.packed());
  }
  if (uniforms.eyelid_closure != GL::Shader::InvalidUniform) {
    shader->set_uniform(uniforms.eyelid_closure, cmd.eyelid_closure);
  }
  if (uniforms.wear_params != GL::Shader::InvalidUniform) {
    shader->set_uniform(uniforms.wear_params, cmd.wear_params);
  }
  shader->set_uniform(uniforms.alpha, cmd.alpha);
  if (uniforms.material_id != GL::Shader::InvalidUniform) {
    shader->set_uniform(uniforms.material_id, static_cast<int>(cmd.material_id));
  }
  bind_character_wear_volume(
      *shader, uniforms.wear_volume, uniforms.has_wear_volume, m_wear_volume);
  set_role_palette_uniforms(
      shader, uniforms.role_colors, uniforms.role_color_count, cmd);

  const bool has_texture =
      (cmd.texture != nullptr) && uniforms.texture != GL::Shader::InvalidUniform;
  if (uniforms.use_texture != GL::Shader::InvalidUniform) {
    shader->set_uniform(uniforms.use_texture, has_texture);
  }
  if (has_texture) {
    cmd.texture->bind(0);
    shader->set_uniform(uniforms.texture, 0);
  }

  auto* fn = gl_funcs();
  if (fn != nullptr) {

    Buffer* const baked_palette = (m_blocks != nullptr && cmd.bone_palette == nullptr)
                                      ? m_blocks->resolve(cmd.palette_block)
                                      : nullptr;
    if (baked_palette != nullptr) {
      fn->glBindBufferRange(GL_UNIFORM_BUFFER,
                            k_bone_palette_binding_point,
                            baked_palette->id(),
                            static_cast<GLintptr>(cmd.palette_offset),
                            static_cast<GLsizeiptr>(BonePaletteArena::k_palette_bytes));
    } else {
      if (!m_palette_ubo) {
        m_palette_ubo = BufferHandle::create();
      }
      if (m_palette_ubo.valid()) {
        if (m_palette_slot_stride_bytes == 0) {
          GLint alignment = 256;
          fn->glGetIntegerv(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, &alignment);
          const auto step = static_cast<std::size_t>(std::max(alignment, 1));
          m_palette_slot_stride_bytes =
              ((BonePaletteArena::k_palette_bytes + step - 1U) / step) * step;
        }

        const std::size_t ring_bytes =
            m_palette_slot_stride_bytes * k_palette_ring_slots;
        if (ring_bytes > m_palette_ubo_capacity_bytes) {
          fn->glBindBuffer(GL_UNIFORM_BUFFER, m_palette_ubo.id());
          fn->glBufferData(GL_UNIFORM_BUFFER,
                           static_cast<GLsizeiptr>(ring_bytes),
                           nullptr,
                           GL_STREAM_DRAW);
          note_buffer_storage(static_cast<std::size_t>(ring_bytes), false);
          m_palette_ubo_capacity_bytes = ring_bytes;
          m_palette_ring_cursor = 0;
        }

        fn->glBindBuffer(GL_UNIFORM_BUFFER, m_palette_ubo.id());
        if (m_palette_ring_cursor >= k_palette_ring_slots) {

          fn->glBufferData(GL_UNIFORM_BUFFER,
                           static_cast<GLsizeiptr>(m_palette_ubo_capacity_bytes),
                           nullptr,
                           GL_STREAM_DRAW);
          note_buffer_storage(static_cast<std::size_t>(m_palette_ubo_capacity_bytes),
                              false);
          m_palette_ring_cursor = 0;
          ++m_palette_ring_orphans;
        }

        const auto offset =
            static_cast<GLintptr>(m_palette_ring_cursor * m_palette_slot_stride_bytes);
        copy_palette_to_scratch(cmd, m_palette_scratch);
        fn->glBufferSubData(GL_UNIFORM_BUFFER,
                            offset,
                            static_cast<GLsizeiptr>(BonePaletteArena::k_palette_bytes),
                            m_palette_scratch.data());
        note_buffer_transfer(
            static_cast<std::size_t>(BonePaletteArena::k_palette_bytes));
        fn->glBindBufferRange(
            GL_UNIFORM_BUFFER,
            k_bone_palette_binding_point,
            m_palette_ubo.id(),
            offset,
            static_cast<GLsizeiptr>(BonePaletteArena::k_palette_bytes));
        ++m_palette_ring_cursor;
      }
    }
  }

  if (m_meshes != nullptr) {
    m_meshes->draw(*cmd.mesh);
  }
  return true;
}

} // namespace Render::GL::BackendPipelines
