#pragma once

#include "render/gl/gl_handle.h"

namespace Render::GL {

// What the things of this world are made of: plaster, hewn stone, wool, turf. A shader
// paints them once when the renderer starts, so there are no picture files. The layers
// are listed in surface_textures.glsl and painted in surface_bake.frag.
class SurfaceTextures {
public:
  static constexpr int k_layers = 18;

  // Paints every layer anew if the size has changed. Nothing is kept for size 0.
  void bake(int size);

  // Shaders find the surfaces on a unit of their own (see
  // Shader::replay_uniform_state).
  void bind() const;

private:
  TextureHandle m_texture;
  int m_size = 0;
};

} // namespace Render::GL
