#pragma once

#include "render/gl/gl_handle.h"
#include "render/gl/platform_gl.h"
#include "render/gl/render_state.h"

namespace Render::GL {

// A bake paints a texture in the middle of somebody else's drawing: it takes the
// target, and gives back what it found when it goes.
class BakeTarget {
public:
  BakeTarget(GLuint framebuffer, int size)
      : m_framebuffer(render_state().framebuffer())
      , m_viewport(render_state().viewport())
      , m_depth_test(render_state().is_enabled(GL_DEPTH_TEST))
      , m_blend(render_state().is_enabled(GL_BLEND))
      , m_cull_face(render_state().is_enabled(GL_CULL_FACE)) {
    render_state().bind_framebuffer(framebuffer);
    render_state().set_viewport(0, 0, size, size);
    render_state().disable(GL_DEPTH_TEST);
    render_state().disable(GL_BLEND);
    render_state().disable(GL_CULL_FACE);
  }
  ~BakeTarget() {
    render_state().bind_framebuffer(m_framebuffer);
    render_state().set_viewport(m_viewport);
    render_state().set_enabled(GL_DEPTH_TEST, m_depth_test);
    render_state().set_enabled(GL_BLEND, m_blend);
    render_state().set_enabled(GL_CULL_FACE, m_cull_face);
  }

  BakeTarget(const BakeTarget&) = delete;
  auto operator=(const BakeTarget&) -> BakeTarget& = delete;

private:
  BorrowedGlName m_framebuffer;
  RenderState::Viewport m_viewport;
  bool m_depth_test;
  bool m_blend;
  bool m_cull_face;
};

} // namespace Render::GL
