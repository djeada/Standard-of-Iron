#include "app/models/graphics_settings_proxy.h"

#include <QDebug>

#include <algorithm>
#include <cmath>

#include "app/core/user_settings.h"
#include "render/frame/graphics_settings.h"

namespace App::Models {

GraphicsSettingsProxy::GraphicsSettingsProxy(QObject* parent)
    : QObject(parent) {
  const auto& graphics = Render::GraphicsSettings::instance();
  m_seen_generation = graphics.generation();
  constexpr int k_poll_interval_ms = 500;
  m_poll.setInterval(k_poll_interval_ms);
  connect(
      &m_poll, &QTimer::timeout, this, &GraphicsSettingsProxy::poll_render_settings);
  m_poll.start();
}

void GraphicsSettingsProxy::poll_render_settings() {
  const auto& graphics = Render::GraphicsSettings::instance();
  const std::uint32_t generation = graphics.generation();
  if (generation != m_seen_generation) {
    m_seen_generation = generation;
    emit quality_level_changed();
  }
}

int GraphicsSettingsProxy::quality_level() const {
  return static_cast<int>(Render::GraphicsSettings::instance().quality());
}

void GraphicsSettingsProxy::set_quality_level(int level) {
  if (level < 0 || level > 3) {
    qWarning() << "Ignoring invalid graphics quality level:" << level;
    return;
  }

  auto newQuality = static_cast<Render::GraphicsQuality>(level);
  auto& graphics = Render::GraphicsSettings::instance();

  if (newQuality != graphics.quality() || !graphics.quality_chosen_by_user() ||
      graphics.has_custom_overrides()) {
    graphics.set_quality(newQuality);
    App::Core::UserSettings::clear_saved_graphics_overrides();
    App::Core::UserSettings::save_graphics_quality_level(level);
    m_seen_generation = graphics.generation();
    emit quality_level_changed();
  }
}

double GraphicsSettingsProxy::render_scale() const {
  return static_cast<double>(Render::GraphicsSettings::instance().render_scale().scale);
}

void GraphicsSettingsProxy::set_render_scale(double scale) {
  if (!std::isfinite(scale)) {
    return;
  }
  const float clamped = static_cast<float>(std::clamp(scale, 0.50, 1.00));
  auto& graphics = Render::GraphicsSettings::instance();
  if (std::abs(graphics.render_scale().scale - clamped) < 1e-4F) {
    return;
  }
  graphics.set_render_scale_override(clamped);
  App::Core::UserSettings::save_graphics_render_scale_override(clamped);
  m_seen_generation = graphics.generation();
  emit quality_level_changed();
}

int GraphicsSettingsProxy::shadows_tier() const {
  return Render::GraphicsSettings::instance().effective_shadows_tier();
}

void GraphicsSettingsProxy::set_shadows_tier(int tier) {
  const int clamped = std::clamp(tier, 0, 2);
  auto& graphics = Render::GraphicsSettings::instance();
  if (graphics.effective_shadows_tier() == clamped) {
    return;
  }
  graphics.set_shadows_override(clamped);
  App::Core::UserSettings::save_graphics_shadows_override(clamped);
  m_seen_generation = graphics.generation();
  emit quality_level_changed();
}

QStringList GraphicsSettingsProxy::shadow_options() const {
  return {tr("Off"), tr("Medium"), tr("High")};
}

double GraphicsSettingsProxy::grass_density() const {
  return static_cast<double>(
      Render::GraphicsSettings::instance().profile().grass_density);
}

void GraphicsSettingsProxy::set_grass_density(double density) {
  if (!std::isfinite(density)) {
    return;
  }
  const float clamped = static_cast<float>(std::clamp(density, 0.25, 1.00));
  auto& graphics = Render::GraphicsSettings::instance();
  if (std::abs(graphics.profile().grass_density - clamped) < 1e-4F) {
    return;
  }
  graphics.set_grass_density_override(clamped);
  App::Core::UserSettings::save_graphics_grass_density_override(clamped);
  m_seen_generation = graphics.generation();
  emit quality_level_changed();
}

bool GraphicsSettingsProxy::post_process_enabled() const {
  return Render::GraphicsSettings::instance().effective_post_process_enabled();
}

void GraphicsSettingsProxy::set_post_process_enabled(bool enabled) {
  auto& graphics = Render::GraphicsSettings::instance();
  if (graphics.effective_post_process_enabled() == enabled) {
    return;
  }
  graphics.set_post_process_override(enabled);
  App::Core::UserSettings::save_graphics_post_process_override(enabled);
  m_seen_generation = graphics.generation();
  emit quality_level_changed();
}

bool GraphicsSettingsProxy::has_custom_overrides() const {
  return Render::GraphicsSettings::instance().has_custom_overrides();
}

int GraphicsSettingsProxy::frame_rate_limit() const {
  return Render::GraphicsSettings::instance().frame_rate_limit();
}

void GraphicsSettingsProxy::set_frame_rate_limit(int fps) {
  const int normalized = fps > 0 ? std::clamp(fps, 15, 360) : 0;
  auto& graphics = Render::GraphicsSettings::instance();
  if (graphics.frame_rate_limit() == normalized) {
    return;
  }
  graphics.set_frame_rate_limit(normalized);
  App::Core::UserSettings::save_display_frame_rate_limit(normalized);
  m_seen_generation = graphics.generation();
  emit quality_level_changed();
}

QVariantList GraphicsSettingsProxy::frame_rate_options() const {
  return {0, 30, 60, 120, 144};
}

void GraphicsSettingsProxy::reset_overrides_to_preset() {
  auto& graphics = Render::GraphicsSettings::instance();
  if (!graphics.has_custom_overrides()) {
    return;
  }
  graphics.clear_overrides();
  App::Core::UserSettings::clear_saved_graphics_overrides();
  m_seen_generation = graphics.generation();
  emit quality_level_changed();
}

QString GraphicsSettingsProxy::quality_name() const {
  switch (Render::GraphicsSettings::instance().quality()) {
  case Render::GraphicsQuality::Low:
    return tr("Low");
  case Render::GraphicsQuality::Medium:
    return tr("Medium");
  case Render::GraphicsQuality::High:
    return tr("High");
  case Render::GraphicsQuality::Ultra:
    return tr("Ultra");
  }
  return tr("Medium");
}

QStringList GraphicsSettingsProxy::quality_options() const {
  return {tr("Low"), tr("Medium"), tr("High"), tr("Ultra")};
}

void GraphicsSettingsProxy::set_quality_by_name(const QString& name) {
  if (name == tr("Low")) {
    set_quality_level(0);
  } else if (name == tr("Medium")) {
    set_quality_level(1);
  } else if (name == tr("High")) {
    set_quality_level(2);
  } else if (name == tr("Ultra")) {
    set_quality_level(3);
  }
}

QString GraphicsSettingsProxy::get_quality_description() const {
  switch (Render::GraphicsSettings::instance().quality()) {
  case Render::GraphicsQuality::Low:
    return tr("For older laptops and integrated graphics. Lower battlefield "
              "resolution, simpler distant troops and sparse grass. The interface "
              "stays sharp.");
  case Render::GraphicsQuality::Medium:
    return tr("Small cast shadows, lighter shaders, reduced detail at distance. "
              "For integrated graphics.");
  case Render::GraphicsQuality::High:
    return tr("Everything as designed: full detail everywhere, full shadows and "
              "post-processing. Recommended.");
  case Render::GraphicsQuality::Ultra:
    return tr("High plus contact-hardening shadows, foliage translucency, extra "
              "terrain detail and 8x anti-aliasing. Needs a strong GPU.");
  }
  return {};
}

} // namespace App::Models
