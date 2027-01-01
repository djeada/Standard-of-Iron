#pragma once

#include <QMatrix4x4>
#include <QVector2D>
#include <QVector3D>

#include <array>
#include <cstddef>
#include <vector>

#include "render/backend/pipeline_interface.h"
#include "render/frame/mist_volume.h"
#include "render/gl/gl_handle.h"
#include "render/gl/render_state.h"
#include "render/gl/shader.h"
#include "render/gl/shader_cache.h"

namespace Render::GL::BackendPipelines {

class PostProcessPipeline final : public IPipeline {
public:
  explicit PostProcessPipeline(GL::ShaderCache* shader_cache);
  ~PostProcessPipeline() override;

  auto initialize() -> bool override;
  void shutdown() override;
  void cache_uniforms() override;
  [[nodiscard]] auto is_initialized() const -> bool override { return m_initialized; }

  [[nodiscard]] auto begin_scene(int width, int height) -> bool;
  // Only where nothing nearer has been drawn yet.
  void draw_sky();
  void set_depth_range(float near_plane, float far_plane) noexcept;
  void set_portrait_lens(float focus, float aperture) noexcept {
    m_portrait_lens = QVector2D(focus, aperture);
  }
  void set_atmosphere(const QMatrix4x4& view_projection,
                      const QMatrix4x4& inverse_view_projection,
                      const QVector3D& camera_position,
                      float fog_start,
                      float fog_end,
                      float time) noexcept;
  // Every pixel looks at all of them, so they should be only those in view.
  void set_mist(std::vector<Render::MistVolume> volumes);
  void set_sun_screen(const QVector2D& sun_screen, float sun_visibility) noexcept;
  void set_ground_fog(const Render::GroundFogSettings& fog) noexcept {
    m_ground_fog = fog;
  }
  void resolve_scene();

  struct PassSelection {
    bool bloom = true;
    bool godrays = true;
    bool ambient_occlusion = true;
    bool fxaa = true;
  };
  void set_passes(const PassSelection& passes) noexcept { m_passes = passes; }
  [[nodiscard]] auto passes() const noexcept -> const PassSelection& {
    return m_passes;
  }

  [[nodiscard]] auto is_capturing() const noexcept -> bool { return m_capturing; }
  // How far away everything is that has been drawn into the scene so far.
  [[nodiscard]] auto scene_depth() const noexcept -> BorrowedGlName {
    return m_scene_depth.id();
  }

private:
  struct RenderTarget {
    FramebufferHandle fbo;
    TextureHandle color;
    int width{0};
    int height{0};
  };

  [[nodiscard]] static auto
  attachments_match(const PassSelection& lhs,
                    const PassSelection& rhs) noexcept -> bool {
    return lhs.bloom == rhs.bloom && lhs.godrays == rhs.godrays &&
           lhs.ambient_occlusion == rhs.ambient_occlusion && lhs.fxaa == rhs.fxaa;
  }

  auto ensure_targets(int width, int height) -> bool;
  void release_targets();
  void release_disabled_targets();
  auto create_color_target(RenderTarget& target,
                           int width,
                           int height,
                           unsigned int internal_format) -> bool;
  void draw_fullscreen();
  void draw_into(const RenderTarget& target);
  void draw_bloom();
  void draw_occlusion();
  void describe_depth(GL::Shader& shader) const;

  // Bright light spreads over a chain of ever smaller pictures: the first holds the
  // glint itself, the last a glow as wide as a tenth of the screen.
  static constexpr std::size_t k_bloom_levels = 5;
  static constexpr int k_bloom_divisor = 3;
  static constexpr float k_bloom_threshold = 0.98F;
  static constexpr float k_bloom_knee = 0.35F;
  static constexpr float k_bloom_intensity = 0.24F;
  static constexpr float k_bloom_spread = 0.62F;
  static constexpr float k_vignette_strength = 0.14F;
  static constexpr int k_occlusion_divisor = 2;
  static constexpr float k_occlusion_strength = 1.0F;
  static constexpr float k_godray_strength = 0.34F;
  static constexpr int k_godray_divisor = 3;

  GL::ShaderCache* m_shader_cache;
  GL::Shader* m_bright_shader{nullptr};
  GL::Shader* m_bloom_down_shader{nullptr};
  GL::Shader* m_bloom_up_shader{nullptr};
  GL::Shader* m_distance_shader{nullptr};
  GL::Shader* m_occlusion_shader{nullptr};
  GL::Shader* m_occlusion_soften_shader{nullptr};
  GL::Shader* m_composite_shader{nullptr};
  GL::Shader* m_fxaa_shader{nullptr};
  GL::Shader* m_sky_shader{nullptr};
  GL::Shader* m_godrays_shader{nullptr};
  PassSelection m_passes{};
  PassSelection m_target_passes{};

  RenderTarget m_scene{};
  RenderTarget m_composite{};
  std::array<RenderTarget, k_bloom_levels> m_bloom{};
  RenderTarget m_distance{};
  std::array<RenderTarget, 2> m_occlusion{};
  RenderTarget m_rays{};
  Render::GroundFogSettings m_ground_fog{};
  QVector2D m_sun_screen{0.5F, 0.5F};
  float m_sun_visibility{0.0F};
  TextureHandle m_scene_depth;
  QVector2D m_portrait_lens;
  float m_near_plane{1.0F};
  float m_far_plane{200.0F};
  QMatrix4x4 m_view_proj;
  QMatrix4x4 m_inverse_view_proj;
  QVector3D m_camera_position;
  float m_fog_start{0.0F};
  float m_fog_end{1.0F};
  std::vector<Render::MistVolume> m_mist_volumes;
  float m_mist_time{0.0F};
  bool m_mist_dirty{false};
  VertexArrayHandle m_empty_vao;

  BorrowedGlName m_output_fbo{0};
  GL::RenderState::Viewport m_output_viewport;
  bool m_capturing{false};
  bool m_scene_is_float{false};
  bool m_initialized{false};
  bool m_targets_failed{false};
};

} // namespace Render::GL::BackendPipelines
