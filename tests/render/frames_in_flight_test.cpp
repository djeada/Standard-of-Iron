#include <QOpenGLExtraFunctions>
#include <QOpenGLFramebufferObject>

#include <deque>
#include <gtest/gtest.h>

#include "render/gl/frames_in_flight.h"
#include "tests/render/offscreen_gl.h"

namespace {

auto is_drawn(QOpenGLExtraFunctions& gl, GLsync fence) -> bool {
  GLint status = GL_UNSIGNALED;
  gl.glGetSynciv(fence, GL_SYNC_STATUS, 1, nullptr, &status);
  return status == GL_SIGNALED;
}

} // namespace

TEST(FramesInFlight, OnlyTheLastFrameMayStillBeDrawingWhenTheNextOneStarts) {
  const TestGl::OffscreenGl context;
  if (!context.ready) {
    GTEST_SKIP() << "No OpenGL 3.3 context available in this environment";
  }
  auto& gl = *QOpenGLContext::currentContext()->extraFunctions();
  QOpenGLFramebufferObject target(2048, 2048);
  ASSERT_TRUE(target.bind());

  Render::GL::FramesInFlight frames;
  std::deque<GLsync> drawing;
  for (int frame = 0; frame < 8; ++frame) {
    frames.wait_for_room();
    while (drawing.size() > 1U) {
      EXPECT_TRUE(is_drawn(gl, drawing.front())) << "before frame " << frame;
      gl.glDeleteSync(drawing.front());
      drawing.pop_front();
    }
    for (int layer = 0; layer < 64; ++layer) {
      gl.glClearColor(static_cast<float>(layer) / 64.0F, 0.0F, 0.0F, 1.0F);
      gl.glClear(GL_COLOR_BUFFER_BIT);
    }
    drawing.push_back(gl.glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0));
    frames.frame_submitted();
  }
  for (const GLsync fence : drawing) {
    gl.glDeleteSync(fence);
  }
  frames.reset();
}

TEST(FramesInFlight, NeverWaitsForAFrameThatWasNotDrawn) {
  Render::GL::FramesInFlight frames;
  frames.wait_for_room();
  frames.wait_for_room();
  frames.reset();
  frames.wait_for_room();
}
