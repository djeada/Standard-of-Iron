#pragma once

#include <QImage>
#include <QString>

#include "render/frame/draw_queue.h"
#include "render/frame/frame_budget.h"
#include "render/frame/i_render_backend.h"
#include "render/software/software_rasterizer.h"

namespace Render::GL {

class ResourceManager;

class SoftwareBackend : public IRenderBackend {
public:
  [[nodiscard]] auto initialize() -> bool override { return true; }
  void begin_frame() override { m_rasterizer.clear(); }
  void execute(const DrawQueue& queue, const Camera& cam) override;

  void set_viewport(int w, int h) override {
    auto settings = m_rasterizer.settings();
    settings.width = w;
    settings.height = h;
    m_rasterizer = Render::Software::SoftwareRasterizer(settings);
  }
  void set_clear_color(float r, float g, float b, float a) override {
    auto settings = m_rasterizer.settings();
    settings.clear_color = QColor::fromRgbF(r, g, b, a);
    m_rasterizer = Render::Software::SoftwareRasterizer(settings);
  }
  void set_animation_time(float) noexcept override {}
  void set_lens_focus(std::optional<QVector3D>) noexcept override {}
  void set_frame_budget(const Render::FrameBudgetConfig&) override {}

  [[nodiscard]] auto resources() const -> ResourceManager* { return nullptr; }
  [[nodiscard]] auto draw_resources() const -> const DrawResources* override {
    return nullptr;
  }
  [[nodiscard]] auto is_ready() const -> bool override { return true; }
  [[nodiscard]] auto presented_frame() const -> const QImage* override {
    return m_image.isNull() ? nullptr : &m_image;
  }
  [[nodiscard]] auto shader(const QString&) const -> Shader* override {
    return nullptr;
  }
  [[nodiscard]] auto supports_shaders() const -> bool override { return false; }
  [[nodiscard]] auto shader_quality() const -> ShaderQuality override {
    return ShaderQuality::None;
  }
  [[nodiscard]] auto frame_tracker() const -> const Render::FrameTimeTracker* override {
    return nullptr;
  }

  void set_settings(const Render::Software::RasterSettings& settings) {
    m_rasterizer = Render::Software::SoftwareRasterizer(settings);
  }

  [[nodiscard]] auto last_frame() const -> const QImage& { return m_image; }
  [[nodiscard]] auto rasterizer() -> Render::Software::SoftwareRasterizer& {
    return m_rasterizer;
  }

private:
  Render::Software::SoftwareRasterizer m_rasterizer;
  QImage m_image;
};

} // namespace Render::GL
