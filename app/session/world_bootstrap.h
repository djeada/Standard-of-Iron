#pragma once

#include <QString>

namespace Render::GL {
class Renderer;
class Camera;
} // namespace Render::GL

namespace App::Core {

class WorldBootstrap {
public:
  static auto initialize(Render::GL::Renderer& renderer,
                         Render::GL::Camera& camera,
                         QString* out_error = nullptr) -> bool;

  static void ensure_initialized(bool& initialized,
                                 Render::GL::Renderer& renderer,
                                 Render::GL::Camera& camera,
                                 QString* out_error = nullptr);
};

} // namespace App::Core
