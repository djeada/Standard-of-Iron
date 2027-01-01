#pragma once

#include <QObject>
#include <QString>

class LoadingProgressTracker : public QObject {
  Q_OBJECT

public:
  enum class LoadingStage {
    NOT_STARTED,
    INITIALIZING,
    LOADING_AUDIO,
    LOADING_MAP_DATA,
    LOADING_ENTITIES,
    LOADING_TERRAIN,
    LOADING_BIOME,
    LOADING_WATER_FEATURES,
    LOADING_ROADS,
    LOADING_ENVIRONMENT,
    LOADING_FOG,
    GENERATING_MINIMAP,
    INITIALIZING_SYSTEMS,
    FINALIZING,
    COMPLETED,
    FAILED
  };
  Q_ENUM(LoadingStage)

  explicit LoadingProgressTracker(QObject* parent = nullptr);

  void start_loading();

  void set_stage(LoadingStage stage, const QString& detail = {}, float fraction = 0.0F);

  void complete_stage(LoadingStage stage);

  void report_error(const QString& error_message);

  [[nodiscard]] bool is_complete() const;

  [[nodiscard]] bool has_failed() const;

  [[nodiscard]] LoadingStage current_stage() const { return m_current_stage; }

  [[nodiscard]] float progress() const { return m_progress; }

  [[nodiscard]] QString stage_name(LoadingStage stage) const;

  [[nodiscard]] QString current_detail() const { return m_current_detail; }

signals:

  void stage_changed(LoadingStage stage, QString detail);

  void progress_changed(float progress);

  void loading_completed();

  void loading_failed(QString error_message);

private:
  LoadingStage m_current_stage;
  QString m_current_detail;
  bool m_failed;
  float m_progress = 0.0F;

  static float stage_to_progress(LoadingStage stage, float fraction);
};

// Synchronous load steps must let Qt paint before starting the next block of work.
void present_loading_stage(LoadingProgressTracker* tracker,
                           LoadingProgressTracker::LoadingStage stage,
                           const QString& detail = {},
                           float fraction = 0.0F);
