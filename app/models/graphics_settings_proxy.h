#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include <cstdint>

namespace App::Models {

class GraphicsSettingsProxy : public QObject {
  Q_OBJECT
  Q_PROPERTY(int quality_level READ quality_level WRITE set_quality_level NOTIFY
                 quality_level_changed)
  Q_PROPERTY(QString quality_name READ quality_name NOTIFY quality_level_changed)
  Q_PROPERTY(QStringList quality_options READ quality_options CONSTANT)
  Q_PROPERTY(QString quality_description READ get_quality_description NOTIFY
                 quality_level_changed)
  Q_PROPERTY(double render_scale READ render_scale WRITE set_render_scale NOTIFY
                 quality_level_changed)
  Q_PROPERTY(int shadows_tier READ shadows_tier WRITE set_shadows_tier NOTIFY
                 quality_level_changed)
  Q_PROPERTY(QStringList shadow_options READ shadow_options CONSTANT)
  Q_PROPERTY(double grass_density READ grass_density WRITE set_grass_density NOTIFY
                 quality_level_changed)
  Q_PROPERTY(bool post_process_enabled READ post_process_enabled WRITE
                 set_post_process_enabled NOTIFY quality_level_changed)
  Q_PROPERTY(
      bool has_custom_overrides READ has_custom_overrides NOTIFY quality_level_changed)
  Q_PROPERTY(int frame_rate_limit READ frame_rate_limit WRITE set_frame_rate_limit
                 NOTIFY quality_level_changed)
  Q_PROPERTY(QVariantList frame_rate_options READ frame_rate_options CONSTANT)

public:
  explicit GraphicsSettingsProxy(QObject* parent = nullptr);
  ~GraphicsSettingsProxy() override = default;

  [[nodiscard]] int quality_level() const;
  void set_quality_level(int level);

  [[nodiscard]] QString quality_name() const;

  [[nodiscard]] QStringList quality_options() const;

  [[nodiscard]] double render_scale() const;
  void set_render_scale(double scale);

  [[nodiscard]] int shadows_tier() const;
  void set_shadows_tier(int tier);
  [[nodiscard]] QStringList shadow_options() const;

  [[nodiscard]] double grass_density() const;
  void set_grass_density(double density);

  [[nodiscard]] bool post_process_enabled() const;
  void set_post_process_enabled(bool enabled);

  [[nodiscard]] bool has_custom_overrides() const;

  [[nodiscard]] int frame_rate_limit() const;
  void set_frame_rate_limit(int fps);
  [[nodiscard]] QVariantList frame_rate_options() const;

  Q_INVOKABLE void set_quality_by_name(const QString& name);
  Q_INVOKABLE QString get_quality_description() const;
  Q_INVOKABLE void reset_overrides_to_preset();

signals:
  void quality_level_changed();

private:
  void poll_render_settings();

  QTimer m_poll;
  std::uint32_t m_seen_generation = 0;
};

} // namespace App::Models
