#pragma once

#include <QOpenGLFunctions_3_3_Core>

#include <cstddef>
#include <span>

#include "render/gl/gl_handle.h"

namespace Render::GL {

class RiggedMeshGpu : protected QOpenGLFunctions_3_3_Core {
public:
  // Tells each instance which creature it is. Whoever draws the mesh points it at the
  // list.
  static constexpr unsigned int k_creature_attribute = 5;

  void initialize();

  [[nodiscard]] auto drain_gl_errors() -> unsigned int;
  [[nodiscard]] auto current_gl_error() -> unsigned int;

  void configure_vertex_attributes();
};

} // namespace Render::GL
