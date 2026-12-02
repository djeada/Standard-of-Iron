#include "render/backend/render_backend_factory.h"

#include <QOpenGLContext>

#include "render/backend/backend.h"
#include "render/backend/software_backend.h"
#include "render/gl/gl_capabilities.h"

namespace Render {

auto RenderBackendFactory::create(ShaderQuality quality)
    -> std::unique_ptr<GL::IRenderBackend> {
  if (quality == ShaderQuality::None) {
    return std::make_unique<GL::SoftwareBackend>();
  }
  return std::make_unique<GL::Backend>(quality);
}

auto RenderBackendFactory::probe_current_context() -> GL::GraphicsContextProbe {
  using GL::GLCapabilities;
  GL::GraphicsContextProbe probe;
  probe.required_major = GLCapabilities::k_required_major;
  probe.required_minor = GLCapabilities::k_required_minor;

  QOpenGLContext* ctx = QOpenGLContext::currentContext();
  if ((ctx == nullptr) || !ctx->isValid()) {
    return probe;
  }
  probe.context_valid = true;

  GLCapabilities::log_capabilities();
  GLCapabilities::report_minimum_version();
  const GLCapabilities::AdapterDescription described =
      GLCapabilities::describe_adapter();
  probe.adapter.vendor = described.vendor;
  probe.adapter.renderer = described.renderer;
  probe.adapter.version = described.version;
  probe.meets_minimum_version = GLCapabilities::meets_minimum_version();
  probe.found_version = GLCapabilities::describe_version(ctx->format());
  probe.low_end = GLCapabilities::is_low_end_adapter(described);
  return probe;
}

auto RenderBackendFactory::check_current_context_floor() -> GL::GraphicsContextProbe {
  using GL::GLCapabilities;
  GL::GraphicsContextProbe probe;
  probe.required_major = GLCapabilities::k_required_major;
  probe.required_minor = GLCapabilities::k_required_minor;
  QOpenGLContext* ctx = QOpenGLContext::currentContext();
  if ((ctx == nullptr) || !ctx->isValid()) {
    return probe;
  }
  probe.context_valid = true;
  probe.meets_minimum_version = GLCapabilities::meets_minimum_version();
  if (!probe.meets_minimum_version) {
    GLCapabilities::report_minimum_version();
    probe.found_version = GLCapabilities::describe_version(ctx->format());
  }
  return probe;
}

auto RenderBackendFactory::has_current_context() -> bool {
  return QOpenGLContext::currentContext() != nullptr;
}

auto RenderBackendFactory::render_software_image(const GL::DrawQueue& queue,
                                                 const GL::Camera& camera,
                                                 int width,
                                                 int height) -> QImage {
  GL::SoftwareBackend backend;
  Render::Software::RasterSettings settings;
  settings.width = width;
  settings.height = height;
  backend.set_settings(settings);
  backend.begin_frame();
  backend.execute(queue, camera);
  return backend.last_frame().copy();
}

} // namespace Render
