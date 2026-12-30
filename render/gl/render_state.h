#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "render/gl/platform_gl.h"

namespace Render::GL {

// What the renderer last told the driver about depth, blending, culling,
// polygon drawing and the target it draws into.
//
// Asking the driver instead (glIsEnabled, glGet*) can stop the CPU until the
// driver's own thread has caught up, and the renderer used to do it several
// hundred times a frame. Nobody asks any more: every change goes through this
// object, a change that changes nothing is not sent, and code that has to put a
// state back reads it here.
//
// Qt draws with the same context between our frames and does not report here,
// so a frame starts with forget(). The first read of a state nobody has set
// since then asks the driver once.
//
// scripts/check-render-state.py keeps the raw calls out of the renderer.
class RenderState {
public:
  struct BlendFactors {
    GLenum source{GL_ONE};
    GLenum destination{GL_ZERO};

    auto operator==(const BlendFactors&) const -> bool = default;
  };

  struct Viewport {
    GLint x{0};
    GLint y{0};
    GLsizei width{0};
    GLsizei height{0};

    auto operator==(const Viewport&) const -> bool = default;
  };

  void forget() noexcept { *this = RenderState{}; }

  void enable(GLenum capability) { set_enabled(capability, true); }
  void disable(GLenum capability) { set_enabled(capability, false); }
  void set_enabled(GLenum capability, bool on);
  [[nodiscard]] auto is_enabled(GLenum capability) -> bool;

  void set_depth_write(bool on);
  [[nodiscard]] auto depth_write() -> bool;

  void set_color_write(bool on);
  [[nodiscard]] auto color_write() -> bool;

  void set_depth_func(GLenum func);
  [[nodiscard]] auto depth_func() -> GLenum;

  void set_blend_func(GLenum source, GLenum destination);
  [[nodiscard]] auto blend_func() -> BlendFactors;

  void set_blend_equation(GLenum equation);
  [[nodiscard]] auto blend_equation() -> GLenum;

  void set_cull_face(GLenum face);
  [[nodiscard]] auto cull_face() -> GLenum;

  void set_front_face(GLenum winding);
  [[nodiscard]] auto front_face() -> GLenum;

  // Whoever turns the offset, the wire mode or the stencil test on sets its value
  // first, so the value the previous user left behind never has to be read back.
  void set_polygon_offset(float factor, float units);
  // There is one kind of mark in the stencil buffer. `func` compares it with what is
  // there, and `on_pass` is what becomes of it where something is drawn.
  void set_stencil(GLenum func, GLenum on_pass);
  void set_polygon_mode(GLenum mode);
  [[nodiscard]] auto polygon_mode() const noexcept -> GLenum {
    return m_polygon_mode.value_or(GL_FILL);
  }

  // The target for drawing and reading. Always sent: a read target bound on its
  // own in between would otherwise survive.
  void bind_framebuffer(GLuint framebuffer);
  [[nodiscard]] auto framebuffer() -> GLuint;

  void set_viewport(const Viewport& viewport);
  void set_viewport(GLint x, GLint y, GLsizei width, GLsizei height) {
    set_viewport(Viewport{.x = x, .y = y, .width = width, .height = height});
  }
  [[nodiscard]] auto viewport() -> Viewport;

  // Compares everything remembered with the driver and names the first state
  // that differs; nullptr when all agree. For tests and debug builds: this is
  // the question the rest of the class exists to avoid.
  [[nodiscard]] auto disagreement() const -> const char*;

private:
  static constexpr std::size_t k_capabilities = 6U;

  struct PolygonOffset {
    float factor{0.0F};
    float units{0.0F};

    auto operator==(const PolygonOffset&) const -> bool = default;
  };
  struct StencilRule {
    GLenum func{GL_ALWAYS};
    GLenum on_pass{GL_KEEP};

    auto operator==(const StencilRule&) const -> bool = default;
  };

  std::array<std::optional<bool>, k_capabilities> m_enabled{};
  std::optional<bool> m_depth_write;
  std::optional<bool> m_color_write;
  std::optional<GLenum> m_depth_func;
  std::optional<BlendFactors> m_blend_func;
  std::optional<GLenum> m_blend_equation;
  std::optional<GLenum> m_cull_face;
  std::optional<GLenum> m_front_face;
  std::optional<PolygonOffset> m_polygon_offset;
  std::optional<StencilRule> m_stencil;
  std::optional<GLenum> m_polygon_mode;
  std::optional<GLuint> m_framebuffer;
  std::optional<Viewport> m_viewport;
};

// The state of the context current on this thread. Whoever starts drawing on a
// context that others use as well calls forget() first.
[[nodiscard]] auto render_state() noexcept -> RenderState&;

} // namespace Render::GL
