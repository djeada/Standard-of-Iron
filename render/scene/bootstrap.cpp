#include "render/scene/bootstrap.h"

#include <QDebug>
#include <qglobal.h>

#include "render/backend/render_backend_factory.h"
#include "render/frame/graphics_adapter.h"
#include "render/frame/graphics_settings.h"
#include "render/scene/scene_renderer.h"
#include "scene/camera.h"

namespace Render::GL {

auto RenderBootstrap::initialize(Renderer& renderer, Camera& camera) -> bool {
  qInfo() << "RenderBootstrap::initialize() - Starting OpenGL initialization...";

  qInfo() << "RenderBootstrap: Logging OpenGL capabilities...";
  const GraphicsContextProbe probe =
      Render::RenderBackendFactory::probe_current_context();
  if (!probe.context_valid) {
    qCritical() << "RenderBootstrap: no current valid OpenGL context";
    return false;
  }
  RenderBootstrap::remember_adapter(probe.adapter);
  qInfo() << "RenderBootstrap: OpenGL context is valid; capabilities logged";

  if (!probe.meets_minimum_version) {
    qCritical() << "RenderBootstrap: the driver is below the OpenGL"
                << probe.required_major << "." << probe.required_minor
                << "Core floor the renderer requires";
    return false;
  }

  auto& graphics = Render::GraphicsSettings::instance();

  if (!graphics.quality_chosen_by_user() &&
      qEnvironmentVariableIntValue("SOI_IGNORE_ADAPTER_CLASS") == 0) {
    const auto& adapter = RenderBootstrap::adapter();
    const AdapterClass adapter_class = classify_adapter(adapter.renderer);
    Render::GraphicsQuality cap = first_run_quality_cap(adapter_class);
    if (probe.low_end) {
      cap = Render::GraphicsQuality::Low;
    }
    if (cap < graphics.quality()) {
      qInfo() << "RenderBootstrap: no saved graphics preset; starting on"
              << Render::graphics_quality_key(cap) << "for" << adapter.renderer;
      graphics.set_quality(cap);
    }
  }

  qInfo() << "RenderBootstrap: Calling renderer.initialize()...";
  if (!renderer.initialize()) {
    qCritical() << "RenderBootstrap: renderer initialize failed";
    return false;
  }

  qInfo() << "RenderBootstrap: Setting camera...";
  renderer.set_camera(&camera);
  qInfo() << "RenderBootstrap: Camera set, initialization complete";

  return true;
}

namespace {
GraphicsAdapter g_adapter;
} // namespace

void RenderBootstrap::remember_adapter(const GraphicsAdapter& adapter) {
  g_adapter = adapter;
}

auto RenderBootstrap::adapter() -> const GraphicsAdapter& {
  return g_adapter;
}

} // namespace Render::GL
