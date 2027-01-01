#pragma once

#include "render/gl/render_state.h"

namespace Render::GL {

// Each scope changes one driver state and puts the previous value back.

class DepthMaskScope {
public:
  explicit DepthMaskScope(bool enable_write)
      : m_previous(render_state().depth_write()) {
    render_state().set_depth_write(enable_write);
  }
  ~DepthMaskScope() { render_state().set_depth_write(m_previous); }

  DepthMaskScope(const DepthMaskScope&) = delete;
  auto operator=(const DepthMaskScope&) -> DepthMaskScope& = delete;

private:
  bool m_previous;
};

class CapabilityScope {
public:
  CapabilityScope(GLenum capability, bool enable)
      : m_capability(capability)
      , m_previous(render_state().is_enabled(capability)) {
    render_state().set_enabled(capability, enable);
  }
  ~CapabilityScope() { render_state().set_enabled(m_capability, m_previous); }

  CapabilityScope(const CapabilityScope&) = delete;
  auto operator=(const CapabilityScope&) -> CapabilityScope& = delete;

  [[nodiscard]] auto was_enabled() const noexcept -> bool { return m_previous; }

private:
  GLenum m_capability;
  bool m_previous;
};

class CullFaceScope : public CapabilityScope {
public:
  explicit CullFaceScope(bool enable)
      : CapabilityScope(GL_CULL_FACE, enable) {}
};

class DepthTestScope : public CapabilityScope {
public:
  explicit DepthTestScope(bool enable)
      : CapabilityScope(GL_DEPTH_TEST, enable) {}
};

class PolygonOffsetScope : public CapabilityScope {
public:
  PolygonOffsetScope(float factor, float units)
      : CapabilityScope(GL_POLYGON_OFFSET_FILL, true) {
    render_state().set_polygon_offset(factor, units);
  }
};

// Whatever is drawn inside the scope leaves no color behind.
class NoColorScope {
public:
  NoColorScope()
      : m_previous(render_state().color_write()) {
    render_state().set_color_write(false);
  }
  ~NoColorScope() { render_state().set_color_write(m_previous); }

  NoColorScope(const NoColorScope&) = delete;
  auto operator=(const NoColorScope&) -> NoColorScope& = delete;

private:
  bool m_previous;
};

class StencilScope : public CapabilityScope {
public:
  StencilScope(GLenum func, GLenum on_pass)
      : CapabilityScope(GL_STENCIL_TEST, true) {
    render_state().set_stencil(func, on_pass);
  }
};

class PolygonModeScope {
public:
  explicit PolygonModeScope(GLenum mode)
      : m_previous(render_state().polygon_mode()) {
    render_state().set_polygon_mode(mode);
  }
  ~PolygonModeScope() { render_state().set_polygon_mode(m_previous); }

  PolygonModeScope(const PolygonModeScope&) = delete;
  auto operator=(const PolygonModeScope&) -> PolygonModeScope& = delete;

private:
  GLenum m_previous;
};

// Whoever blends inside the scope may pick its own factors and equation; both
// go back to what they were.
class BlendScope : public CapabilityScope {
public:
  explicit BlendScope(bool enable = true)
      : CapabilityScope(GL_BLEND, enable)
      , m_factors(render_state().blend_func())
      , m_equation(render_state().blend_equation()) {}
  ~BlendScope() {
    render_state().set_blend_func(m_factors.source, m_factors.destination);
    render_state().set_blend_equation(m_equation);
  }

  BlendScope(const BlendScope&) = delete;
  auto operator=(const BlendScope&) -> BlendScope& = delete;

private:
  RenderState::BlendFactors m_factors;
  GLenum m_equation;
};

class DepthFuncScope {
public:
  explicit DepthFuncScope(GLenum func)
      : m_previous(render_state().depth_func()) {
    render_state().set_depth_func(func);
  }
  ~DepthFuncScope() { render_state().set_depth_func(m_previous); }

  DepthFuncScope(const DepthFuncScope&) = delete;
  auto operator=(const DepthFuncScope&) -> DepthFuncScope& = delete;

private:
  GLenum m_previous;
};

} // namespace Render::GL
