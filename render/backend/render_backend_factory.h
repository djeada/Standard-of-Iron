#pragma once

#include <QImage>

#include <memory>

#include "render/frame/graphics_adapter.h"
#include "render/frame/i_render_backend.h"

namespace Render::GL {
class DrawQueue;
class Camera;
} // namespace Render::GL

namespace Render {

// The one door from the scene layer into render/backend. It names no GL type:
// the scene gets an IRenderBackend, a context probe made of plain values, and
// software frames as images.
class RenderBackendFactory {
public:
  static auto create(ShaderQuality quality) -> std::unique_ptr<GL::IRenderBackend>;

  // Looks at the graphics context current on this thread, logs what it found,
  // and reports the adapter and whether it meets the renderer's floor.
  static auto probe_current_context() -> GL::GraphicsContextProbe;

  // The cheap check a host runs before each frame: is there a valid context
  // and does it meet the renderer's version floor? Logs only on failure, and
  // fills no adapter description.
  static auto check_current_context_floor() -> GL::GraphicsContextProbe;

  // Whether this thread has a current graphics context at all.
  static auto has_current_context() -> bool;

  // Draws a queue with the CPU rasteriser into a fresh image of this size.
  static auto render_software_image(const GL::DrawQueue& queue,
                                    const GL::Camera& camera,
                                    int width,
                                    int height) -> QImage;
};

} // namespace Render
