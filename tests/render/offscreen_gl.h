#pragma once

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QSurfaceFormat>

namespace TestGl {

// The OpenGL 3.3 context the game has to get along with, without a window.
struct OffscreenGl {
  QOffscreenSurface surface;
  QOpenGLContext context;
  bool ready = false;

  OffscreenGl() {
    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(24);
    surface.setFormat(format);
    surface.create();
    if (!surface.isValid()) {
      return;
    }
    context.setFormat(format);
    ready = context.create() && context.makeCurrent(&surface);
  }
  ~OffscreenGl() {
    if (ready) {
      context.doneCurrent();
    }
  }

  OffscreenGl(const OffscreenGl&) = delete;
  auto operator=(const OffscreenGl&) -> OffscreenGl& = delete;
};

} // namespace TestGl
