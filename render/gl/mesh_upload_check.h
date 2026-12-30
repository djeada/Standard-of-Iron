#pragma once

#include <QDebug>
#include <QOpenGLFunctions_3_3_Core>

namespace Render::GL {

// Only check cold uploads. Separate inherited errors from allocation failures
// so the latter cannot leave a permanent, empty mesh in a GPU cache.
inline auto take_mesh_upload_errors(QOpenGLFunctions_3_3_Core& gl,
                                    const char* stage) -> bool {
  const GLenum first = gl.glGetError();
  if (first == GL_NO_ERROR) {
    return false;
  }
  qWarning() << "GL error" << stage << "mesh upload" << first;
  while (gl.glGetError() != GL_NO_ERROR) {
  }
  return true;
}

} // namespace Render::GL
