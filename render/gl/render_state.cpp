#include "render/gl/render_state.h"

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>

namespace Render::GL {

namespace {

constexpr std::array<GLenum, 6> k_tracked_capabilities{GL_BLEND,
                                                       GL_CULL_FACE,
                                                       GL_DEPTH_TEST,
                                                       GL_POLYGON_OFFSET_FILL,
                                                       GL_STENCIL_TEST,
                                                       GL_SCISSOR_TEST};

[[nodiscard]] auto slot_of(GLenum capability) noexcept -> std::size_t {
  for (std::size_t slot = 0; slot < k_tracked_capabilities.size(); ++slot) {
    if (k_tracked_capabilities[slot] == capability) {
      return slot;
    }
  }
  Q_ASSERT_X(false, "RenderState", "capability is not tracked");
  return 0U;
}

[[nodiscard]] auto driver() -> QOpenGLExtraFunctions& {
  return *QOpenGLContext::currentContext()->extraFunctions();
}

[[nodiscard]] auto ask_integer(GLenum name) -> GLint {
  GLint value = 0;
  glGetIntegerv(name, &value);
  return value;
}

[[nodiscard]] auto ask_enum(GLenum name) -> GLenum {
  return static_cast<GLenum>(ask_integer(name));
}

[[nodiscard]] auto ask_depth_write() -> bool {
  GLboolean value = GL_TRUE;
  glGetBooleanv(GL_DEPTH_WRITEMASK, &value);
  return value != GL_FALSE;
}

[[nodiscard]] auto ask_color_write() -> bool {
  std::array<GLboolean, 4> value{};
  glGetBooleanv(GL_COLOR_WRITEMASK, value.data());
  return value[0] != GL_FALSE;
}

[[nodiscard]] auto ask_blend_func() -> RenderState::BlendFactors {
  return {.source = ask_enum(GL_BLEND_SRC_RGB),
          .destination = ask_enum(GL_BLEND_DST_RGB)};
}

[[nodiscard]] auto ask_viewport() -> RenderState::Viewport {
  std::array<GLint, 4> value{};
  glGetIntegerv(GL_VIEWPORT, value.data());
  return {.x = value[0], .y = value[1], .width = value[2], .height = value[3]};
}

// True when the driver has to be told.
template <typename Value>
[[nodiscard]] auto remember(std::optional<Value>& known, const Value& wanted) -> bool {
  if (known == wanted) {
    return false;
  }
  known = wanted;
  return true;
}

template <typename Value, typename Ask>
[[nodiscard]] auto recall(std::optional<Value>& known, Ask&& ask) -> Value {
  if (!known.has_value()) {
    known = ask();
  }
  return *known;
}

} // namespace

void RenderState::set_enabled(GLenum capability, bool on) {
  if (!remember(m_enabled[slot_of(capability)], on)) {
    return;
  }
  if (on) {
    glEnable(capability);
  } else {
    glDisable(capability);
  }
}

auto RenderState::is_enabled(GLenum capability) -> bool {
  return recall(m_enabled[slot_of(capability)],
                [capability] { return glIsEnabled(capability) != GL_FALSE; });
}

void RenderState::set_depth_write(bool on) {
  if (remember(m_depth_write, on)) {
    glDepthMask(on ? GL_TRUE : GL_FALSE);
  }
}

auto RenderState::depth_write() -> bool {
  return recall(m_depth_write, ask_depth_write);
}

void RenderState::set_color_write(bool on) {
  if (remember(m_color_write, on)) {
    const GLboolean mask = on ? GL_TRUE : GL_FALSE;
    glColorMask(mask, mask, mask, mask);
  }
}

auto RenderState::color_write() -> bool {
  return recall(m_color_write, ask_color_write);
}

void RenderState::set_depth_func(GLenum func) {
  if (remember(m_depth_func, func)) {
    glDepthFunc(func);
  }
}

auto RenderState::depth_func() -> GLenum {
  return recall(m_depth_func, [] { return ask_enum(GL_DEPTH_FUNC); });
}

void RenderState::set_blend_func(GLenum source, GLenum destination) {
  if (remember(m_blend_func, {.source = source, .destination = destination})) {
    glBlendFunc(source, destination);
  }
}

auto RenderState::blend_func() -> BlendFactors {
  return recall(m_blend_func, ask_blend_func);
}

void RenderState::set_blend_equation(GLenum equation) {
  if (remember(m_blend_equation, equation)) {
    driver().glBlendEquation(equation);
  }
}

auto RenderState::blend_equation() -> GLenum {
  return recall(m_blend_equation, [] { return ask_enum(GL_BLEND_EQUATION_RGB); });
}

void RenderState::set_cull_face(GLenum face) {
  if (remember(m_cull_face, face)) {
    glCullFace(face);
  }
}

auto RenderState::cull_face() -> GLenum {
  return recall(m_cull_face, [] { return ask_enum(GL_CULL_FACE_MODE); });
}

void RenderState::set_front_face(GLenum winding) {
  if (remember(m_front_face, winding)) {
    glFrontFace(winding);
  }
}

auto RenderState::front_face() -> GLenum {
  return recall(m_front_face, [] { return ask_enum(GL_FRONT_FACE); });
}

void RenderState::set_polygon_offset(float factor, float units) {
  if (remember(m_polygon_offset, {.factor = factor, .units = units})) {
    glPolygonOffset(factor, units);
  }
}

void RenderState::set_stencil(GLenum func, GLenum on_pass) {
  if (remember(m_stencil, {.func = func, .on_pass = on_pass})) {
    glStencilFunc(func, 1, 0xFFU);
    glStencilOp(GL_KEEP, GL_KEEP, on_pass);
  }
}

void RenderState::set_polygon_mode(GLenum mode) {
  if (remember(m_polygon_mode, mode)) {
    glPolygonMode(GL_FRONT_AND_BACK, mode);
  }
}

void RenderState::bind_framebuffer(GLuint framebuffer) {
  m_framebuffer = framebuffer;
  driver().glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
}

auto RenderState::framebuffer() -> GLuint {
  return recall(m_framebuffer, [] {
    return static_cast<GLuint>(ask_integer(GL_FRAMEBUFFER_BINDING));
  });
}

void RenderState::set_viewport(const Viewport& viewport) {
  if (remember(m_viewport, viewport)) {
    glViewport(viewport.x, viewport.y, viewport.width, viewport.height);
  }
}

auto RenderState::viewport() -> Viewport {
  return recall(m_viewport, ask_viewport);
}

auto RenderState::disagreement() const -> const char* {
  constexpr std::array<const char*, k_capabilities> names{
      "blend", "cull face", "depth test", "polygon offset", "stencil test", "scissor"};
  for (std::size_t slot = 0; slot < k_capabilities; ++slot) {
    if (m_enabled[slot].has_value() &&
        *m_enabled[slot] != (glIsEnabled(k_tracked_capabilities[slot]) != GL_FALSE)) {
      return names[slot];
    }
  }
  if (m_depth_write.has_value() && *m_depth_write != ask_depth_write()) {
    return "depth write";
  }
  if (m_color_write.has_value() && *m_color_write != ask_color_write()) {
    return "color write";
  }
  if (m_depth_func.has_value() && *m_depth_func != ask_enum(GL_DEPTH_FUNC)) {
    return "depth func";
  }
  if (m_blend_func.has_value() && *m_blend_func != ask_blend_func()) {
    return "blend func";
  }
  if (m_blend_equation.has_value() &&
      *m_blend_equation != ask_enum(GL_BLEND_EQUATION_RGB)) {
    return "blend equation";
  }
  if (m_cull_face.has_value() && *m_cull_face != ask_enum(GL_CULL_FACE_MODE)) {
    return "culled face";
  }
  if (m_front_face.has_value() && *m_front_face != ask_enum(GL_FRONT_FACE)) {
    return "front face";
  }
  if (m_framebuffer.has_value() &&
      *m_framebuffer != static_cast<GLuint>(ask_integer(GL_FRAMEBUFFER_BINDING))) {
    return "framebuffer";
  }
  if (m_viewport.has_value() && *m_viewport != ask_viewport()) {
    return "viewport";
  }
  return nullptr;
}

auto render_state() noexcept -> RenderState& {
  thread_local RenderState state;
  return state;
}

} // namespace Render::GL
