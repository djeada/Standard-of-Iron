#include "render/backend/creature_pipeline.h"

#include <cstdint>
#include <optional>
#include <vector>

#include "render/backend/character_wear_binding.h"
#include "render/backend/state_scopes.h"
#include "render/frame/draw_commands.h"
#include "render/frame/draw_queue.h"
#include "render/geom/rigged_mesh.h"
#include "render/gl/draw_tally.h"
#include "render/gl/gl_resource_tracking.h"
#include "render/gl/instance_buffer_table.h"
#include "render/gl/rigged_mesh_gpu.h"
#include "render/gl/rigged_mesh_gpu_table.h"
#include "render/gl/shader_cache.h"

namespace Render::GL::BackendPipelines {

namespace {

constexpr int k_creatures_unit = 0;
constexpr int k_poses_unit = 1;
constexpr int k_baked_poses_unit = 2;
constexpr int k_last_poses_unit = 3;
constexpr int k_colors_unit = 4;

} // namespace

// One creature of a single, empty triangle.
struct CreaturePipeline::Sample {
  explicit Sample(std::size_t texels_per_page)
      : mesh(std::vector<RiggedVertex>(3U), {0U, 1U, 2U}) {
    RiggedCreatureCmd creature;
    creature.mesh = &mesh;
    creature.bone_palette = &pose;
    creature.bone_count = 1U;
    DrawQueue queue;
    queue.submit(creature);
    queue.sort_for_batching();
    frame.gather(queue, {}, {}, texels_per_page);
    (void)frame.add_shadow_cascade({.far_distance = 1.0F});
  }

  RiggedMesh mesh;
  QMatrix4x4 pose;
  CreatureFrame frame;
};

CreaturePipeline::CreaturePipeline(ShaderCache* shaders,
                                   RiggedMeshGpuTable& meshes,
                                   InstanceBufferTable& blocks,
                                   FrameStream& stream)
    : m_shaders(shaders)
    , m_meshes(meshes)
    , m_blocks(blocks)
    , m_stream(stream) {
}

CreaturePipeline::~CreaturePipeline() {
  shutdown();
}

auto CreaturePipeline::initialize() -> bool {
  if (m_shaders == nullptr) {
    return false;
  }
  m_color.shader = m_shaders->load(QStringLiteral("creature"),
                                   QStringLiteral(":/assets/shaders/creature.vert"),
                                   QStringLiteral(":/assets/shaders/creature.frag"));
  m_shadow.shader =
      m_shaders->load(QStringLiteral("creature_shadow"),
                      QStringLiteral(":/assets/shaders/creature_shadow.vert"),
                      QStringLiteral(":/assets/shaders/directional_shadow_depth.frag"));
  if (!is_initialized()) {
    return false;
  }
  cache_uniforms();
  return true;
}

void CreaturePipeline::shutdown() {
  m_frame = {};
  m_colors = {};
  m_sent_sample = {};
  m_sample.reset();
  m_bound_page = 0;
  m_color = {};
  m_shadow = {};
}

auto CreaturePipeline::is_initialized() const -> bool {
  return m_color.shader != nullptr && m_shadow.shader != nullptr;
}

void CreaturePipeline::cache_uniforms() {
  const auto find_shared = [](Program& program, const char* view_proj) {
    program.view_proj = program.shader->uniform_handle(view_proj);
    program.creatures = program.shader->uniform_handle("u_creatures");
    program.poses = program.shader->uniform_handle("u_poses");
    program.last_poses = program.shader->uniform_handle("u_last_poses");
    program.baked_poses = program.shader->uniform_handle("u_baked_poses");
    program.last_bone = program.shader->uniform_handle("u_last_bone");
  };
  find_shared(m_color, "u_view_proj");
  find_shared(m_shadow, "u_light_vp");
  m_color_texels = m_color.shader->uniform_handle("u_colors");
  m_camera_position = m_color.shader->uniform_handle("u_camera_position");
  m_wear_sampler = m_color.shader->optional_uniform_handle("u_wear_volume");
  m_has_wear = m_color.shader->optional_uniform_handle("u_has_wear_volume");
  m_one_bone = m_shadow.shader->uniform_handle("u_one_bone");
}

void CreaturePipeline::send(Sent& sent, const CreatureFrame& frame) {
  sent.list = m_stream.write(frame.list().data(), frame.list().size_bytes());
  sent.pages.clear();
  for (std::size_t i = 0; i < frame.page_count(); ++i) {
    const auto texels = frame.page(i);
    sent.pages.push_back(m_stream.write_texels(texels.data(), texels.size_bytes()));
  }
}

// For as many as there will ever be, so that the game never asks for memory in a
// battle.
void CreaturePipeline::make_room_for(const KeptColors& colors) {
  const std::size_t bytes = colors.most_texels() * sizeof(PoseTexel);
  m_colors.buffer = BufferHandle::create();
  m_colors.texels = TextureHandle::create();
  glBindBuffer(GL_TEXTURE_BUFFER, m_colors.buffer.id());
  glBufferData(
      GL_TEXTURE_BUFFER, static_cast<GLsizeiptr>(bytes), nullptr, GL_DYNAMIC_DRAW);
  note_buffer_storage(bytes, false);
  glBindTexture(GL_TEXTURE_BUFFER, m_colors.texels.id());
  glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA16, m_colors.buffer.id());
  glBindTexture(GL_TEXTURE_BUFFER, 0);
}

// Goes on where the last one stopped. There is seldom anything to do.
void CreaturePipeline::send(const KeptColors& colors) {
  const auto texels = colors.texels();
  if (m_colors.round != colors.round()) {
    m_colors.round = colors.round();
    m_colors.sent = 0;
  }
  if (texels.size() == m_colors.sent) {
    return;
  }
  if (m_colors.buffer) {
    glBindBuffer(GL_TEXTURE_BUFFER, m_colors.buffer.id());
  } else {
    make_room_for(colors);
  }
  const auto added = texels.subspan(m_colors.sent);
  glBufferSubData(GL_TEXTURE_BUFFER,
                  static_cast<GLintptr>(m_colors.sent * sizeof(PoseTexel)),
                  static_cast<GLsizeiptr>(added.size_bytes()),
                  added.data());
  glBindBuffer(GL_TEXTURE_BUFFER, 0);
  note_buffer_transfer(added.size_bytes());
  m_colors.sent = texels.size();
}

void CreaturePipeline::upload(const CreatureFrame& frame) {
  m_frame.last_poses = m_frame.pages.empty() ? 0U : m_frame.pages.front().shares;
  send(m_frame, frame);
  m_sent_in = m_stream.frame();
  send(frame.colors());
}

auto CreaturePipeline::sample() -> const CreatureFrame& {
  if (m_sample == nullptr) {
    m_sample = std::make_unique<Sample>(texels_per_page());
  }
  send(m_sent_sample, m_sample->frame);
  return m_sample->frame;
}

void CreaturePipeline::begin(const Program& program,
                             const Sent& sent,
                             const QMatrix4x4& view_proj) {
  m_bound_page = 0;
  glActiveTexture(GL_TEXTURE0 + k_last_poses_unit);
  glBindTexture(GL_TEXTURE_BUFFER, sent.last_poses);
  program.shader->use();
  program.shader->set_uniform(program.view_proj, view_proj);
  program.shader->set_uniform(program.creatures, k_creatures_unit);
  program.shader->set_uniform(program.poses, k_poses_unit);
  program.shader->set_uniform(program.last_poses, k_last_poses_unit);
  program.shader->set_uniform(program.baked_poses, k_baked_poses_unit);
}

auto CreaturePipeline::bind_batch(const Program& program,
                                  const Sent& sent,
                                  const CreatureBatch& batch) -> bool {
  if (batch.baked_poses != nullptr) {
    // First, because poses that are not on the graphics card yet are bound to send
    // them.
    glActiveTexture(GL_TEXTURE0 + k_baked_poses_unit);
    const BorrowedGlName poses = m_blocks.resolve_poses(*batch.baked_poses);
    if (poses == 0U) {
      return false;
    }
    glBindTexture(GL_TEXTURE_2D, poses);
  }
  const FrameStream::Texels page = sent.pages[batch.page];
  if (!page || !sent.list) {
    return false;
  }
  if (m_bound_page != page.floats) {
    m_bound_page = page.floats;
    glActiveTexture(GL_TEXTURE0 + k_creatures_unit);
    glBindTexture(GL_TEXTURE_BUFFER, page.floats);
    glActiveTexture(GL_TEXTURE0 + k_poses_unit);
    glBindTexture(GL_TEXTURE_BUFFER, page.shares);
  }
  const std::optional<GLenum> index_type = m_meshes.bind(*batch.mesh);
  if (!index_type) {
    return false;
  }
  m_index_type = *index_type;
  glBindBuffer(GL_ARRAY_BUFFER, sent.list.buffer);
  glVertexAttribIPointer(RiggedMeshGpu::k_creature_attribute,
                         1,
                         GL_UNSIGNED_INT,
                         sizeof(std::uint32_t),
                         reinterpret_cast<const void*>(
                             sent.list.offset + batch.first * sizeof(std::uint32_t)));
  program.shader->set_uniform(program.last_bone,
                              static_cast<int>(batch.bone_count) - 1);
  return true;
}

void CreaturePipeline::draw_triangles(std::size_t first,
                                      std::size_t count,
                                      std::size_t instances) {
  glDrawElementsInstanced(
      GL_TRIANGLES,
      static_cast<GLsizei>(count),
      m_index_type,
      reinterpret_cast<const void*>(first * bytes_per_index(m_index_type)),
      static_cast<GLsizei>(instances));
  tally_draw(count, instances);
}

auto CreaturePipeline::draw_from(const Sent& sent,
                                 const CreatureFrame& frame,
                                 const QMatrix4x4& view_proj,
                                 const QVector3D& camera_position) -> std::size_t {
  if (frame.batches().empty() || !is_initialized()) {
    return 0U;
  }
  begin(m_color, sent, view_proj);
  glActiveTexture(GL_TEXTURE0 + k_colors_unit);
  glBindTexture(GL_TEXTURE_BUFFER, m_colors.texels.id());
  m_color.shader->set_uniform(m_color_texels, k_colors_unit);
  m_color.shader->set_uniform(m_camera_position, camera_position);
  bind_character_wear_volume(
      *m_color.shader, m_wear_sampler, m_has_wear, m_wear_volume);

  std::size_t draws = 0;
  const CullFaceScope cull(false);
  for (const CreatureBatch& batch : frame.batches()) {
    if (!bind_batch(m_color, sent, batch)) {
      continue;
    }
    // The back of a closed surface is always covered by its front. Not drawing it
    // saves half the pixels.
    const DetailLevel& level = batch.level;
    if (level.closed_count != 0U) {
      render_state().enable(GL_CULL_FACE);
      draw_triangles(level.first_index, level.closed_count, batch.count);
      ++draws;
    }
    if (level.closed_count != level.index_count) {
      render_state().disable(GL_CULL_FACE);
      draw_triangles(level.first_index + level.closed_count,
                     level.index_count - level.closed_count,
                     batch.count);
      ++draws;
    }
  }
  glBindVertexArray(0);
  glActiveTexture(GL_TEXTURE0);
  return draws;
}

auto CreaturePipeline::draw_shadows_from(const Sent& sent,
                                         const CreatureFrame& frame,
                                         std::size_t cascade,
                                         const QMatrix4x4& light_view_proj,
                                         bool one_bone) -> std::size_t {
  const auto casters = frame.casters(cascade);
  if (casters.empty() || !is_initialized()) {
    return 0U;
  }
  begin(m_shadow, sent, light_view_proj);
  m_shadow.shader->set_uniform(m_one_bone, one_bone ? 1 : 0);

  std::size_t draws = 0;
  for (const CreatureBatch& batch : casters) {
    if (bind_batch(m_shadow, sent, batch)) {
      draw_triangles(batch.level.first_index, batch.level.index_count, batch.count);
      ++draws;
    }
  }
  glBindVertexArray(0);
  glActiveTexture(GL_TEXTURE0);
  return draws;
}

auto CreaturePipeline::draw(const CreatureFrame& frame,
                            const QMatrix4x4& view_proj,
                            const QVector3D& camera_position) -> std::size_t {
  return draw_from(m_frame, frame, view_proj, camera_position);
}

auto CreaturePipeline::draw_shadows(const CreatureFrame& frame,
                                    std::size_t cascade,
                                    const QMatrix4x4& light_view_proj,
                                    bool one_bone) -> std::size_t {
  return draw_shadows_from(m_frame, frame, cascade, light_view_proj, one_bone);
}

void CreaturePipeline::draw_sample(const QMatrix4x4& view_proj,
                                   const QVector3D& camera_position) {
  const CreatureFrame& own = sample();
  (void)draw_from(m_sent_sample, own, view_proj, camera_position);
}

void CreaturePipeline::draw_shadow_sample(const QMatrix4x4& light_view_proj) {
  const CreatureFrame& own = sample();
  (void)draw_shadows_from(m_sent_sample, own, 0U, light_view_proj, false);
}

} // namespace Render::GL::BackendPipelines
