#pragma once

#include <memory>

#include "render/frame/graphics_adapter.h"

namespace Render::GL {
class Renderer;
class Camera;
class DrawResources;

class RenderBootstrap {
public:
  static auto initialize(Renderer& renderer, Camera& camera) -> bool;

  static void remember_adapter(const GraphicsAdapter& adapter);
  [[nodiscard]] static auto adapter() -> const GraphicsAdapter&;
};

} // namespace Render::GL
