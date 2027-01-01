#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "render/backend/creature_frame.h"
#include "render/backend/pipeline_interface.h"
#include "render/gl/frame_stream.h"
#include "render/gl/gl_handle.h"
#include "render/gl/shader.h"

namespace Render::GL {
class InstanceBufferTable;
class RiggedMeshGpuTable;
class ShaderCache;
} // namespace Render::GL

namespace Render::GL::BackendPipelines {

// Draws every person and animal, on every computer in the same way: it needs nothing
// beyond OpenGL 3.3, so what is tested on one system is what runs on the others.
class CreaturePipeline final : public IPipeline {
public:
  CreaturePipeline(ShaderCache* shaders,
                   RiggedMeshGpuTable& meshes,
                   InstanceBufferTable& blocks,
                   FrameStream& stream);
  ~CreaturePipeline() override;

  CreaturePipeline(const CreaturePipeline&) = delete;
  auto operator=(const CreaturePipeline&) -> CreaturePipeline& = delete;

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override;

  void set_wear_volume(BorrowedGlName texture) { m_wear_volume = texture; }

  // How much of a frame a shader can see at once on this computer.
  [[nodiscard]] auto texels_per_page() const noexcept -> std::size_t {
    return m_stream.max_texel_bytes() / sizeof(CreatureTexel);
  }

  // Whether the page that was sent for the last frame can still be read in this one.
  [[nodiscard]] auto keeps_last_page() const noexcept -> bool {
    return m_frame.pages.size() == 1U && m_stream.frame() == m_sent_in + 1U;
  }

  // Sends the creatures of a frame. Call it once, before the first draw of the frame.
  void upload(const CreatureFrame& frame);

  // Both return the number of draw calls.
  auto draw(const CreatureFrame& frame,
            const QMatrix4x4& view_proj,
            const QVector3D& camera_position) -> std::size_t;
  // With one_bone every vertex follows a single bone, which nobody can tell from the
  // full pose in a distant shadow.
  auto draw_shadows(const CreatureFrame& frame,
                    std::size_t cascade,
                    const QMatrix4x4& light_view_proj,
                    bool one_bone) -> std::size_t;

  // Draws a creature of its own, without touching what upload() sent.
  void draw_sample(const QMatrix4x4& view_proj, const QVector3D& camera_position);
  void draw_shadow_sample(const QMatrix4x4& light_view_proj);

  [[nodiscard]] auto shader() const noexcept -> Shader* { return m_color.shader; }

private:
  // Where the creatures of a frame lie, and the poses that some of them have kept from
  // the frame before.
  struct Sent {
    std::vector<FrameStream::Texels> pages;
    FrameStream::Place list;
    BorrowedGlName last_poses{0};
  };
  struct Colors {
    BufferHandle buffer;
    TextureHandle texels;
    // How many of this round are there already.
    std::size_t sent{0};
    std::uint32_t round{0};
  };
  struct Sample;

  struct Program {
    Shader* shader{nullptr};
    Shader::UniformHandle view_proj{Shader::InvalidUniform};
    Shader::UniformHandle creatures{Shader::InvalidUniform};
    Shader::UniformHandle poses{Shader::InvalidUniform};
    Shader::UniformHandle last_poses{Shader::InvalidUniform};
    Shader::UniformHandle baked_poses{Shader::InvalidUniform};
    Shader::UniformHandle last_bone{Shader::InvalidUniform};
  };

  void send(Sent& sent, const CreatureFrame& frame);
  void make_room_for(const KeptColors& colors);
  void send(const KeptColors& colors);
  auto sample() -> const CreatureFrame&;
  void begin(const Program& program, const Sent& sent, const QMatrix4x4& view_proj);
  // False when the batch cannot be drawn.
  auto bind_batch(const Program& program,
                  const Sent& sent,
                  const CreatureBatch& batch) -> bool;
  // Of the mesh that bind_batch() bound last.
  void draw_triangles(std::size_t first, std::size_t count, std::size_t instances);
  auto draw_from(const Sent& sent,
                 const CreatureFrame& frame,
                 const QMatrix4x4& view_proj,
                 const QVector3D& camera_position) -> std::size_t;
  auto draw_shadows_from(const Sent& sent,
                         const CreatureFrame& frame,
                         std::size_t cascade,
                         const QMatrix4x4& light_view_proj,
                         bool one_bone) -> std::size_t;

  ShaderCache* m_shaders;
  RiggedMeshGpuTable& m_meshes;
  InstanceBufferTable& m_blocks;
  FrameStream& m_stream;

  Program m_color;
  Shader::UniformHandle m_color_texels{Shader::InvalidUniform};
  Shader::UniformHandle m_camera_position{Shader::InvalidUniform};
  Shader::UniformHandle m_wear_sampler{Shader::InvalidUniform};
  Shader::UniformHandle m_has_wear{Shader::InvalidUniform};
  Program m_shadow;
  Shader::UniformHandle m_one_bone{Shader::InvalidUniform};

  BorrowedGlName m_wear_volume{0};
  Sent m_frame;
  std::uint64_t m_sent_in{0};
  Colors m_colors;
  std::unique_ptr<Sample> m_sample;
  Sent m_sent_sample;
  // The page whose textures are bound. None right after begin().
  BorrowedGlName m_bound_page{0};
  GLenum m_index_type{GL_UNSIGNED_INT};
};

} // namespace Render::GL::BackendPipelines
