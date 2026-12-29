#include "app/session/loading_progress_tracker.h"

#include <algorithm>

LoadingProgressTracker::LoadingProgressTracker(QObject* parent)
    : QObject(parent)
    , m_current_stage(LoadingStage::NOT_STARTED)
    , m_failed(false) {
}

void LoadingProgressTracker::start_loading() {
  m_current_stage = LoadingStage::INITIALIZING;
  m_current_detail = "";
  m_failed = false;
  m_muster_fraction = 0.0F;
  emit stage_changed(m_current_stage, m_current_detail);
  emit progress_changed(progress());
}

void LoadingProgressTracker::set_stage(LoadingStage stage, const QString& detail) {
  if (m_failed || m_current_stage == LoadingStage::COMPLETED) {
    return;
  }

  m_current_stage = stage;
  m_current_detail = detail;
  emit stage_changed(stage, detail);
  emit progress_changed(progress());

  if (stage == LoadingStage::COMPLETED) {
    emit loading_completed();
  }
}

void LoadingProgressTracker::complete_stage(LoadingStage stage) {

  auto next_stage = static_cast<int>(stage) + 1;
  if (next_stage < static_cast<int>(LoadingStage::COMPLETED)) {
    set_stage(static_cast<LoadingStage>(next_stage));
  }
}

void LoadingProgressTracker::report_error(const QString& error_message) {
  m_failed = true;
  m_current_stage = LoadingStage::FAILED;
  m_current_detail = error_message;
  emit stage_changed(m_current_stage, error_message);
  emit loading_failed(error_message);
}

bool LoadingProgressTracker::is_complete() const {
  return m_current_stage == LoadingStage::COMPLETED;
}

bool LoadingProgressTracker::has_failed() const {
  return m_failed;
}

float LoadingProgressTracker::progress() const {
  return stage_to_progress(m_current_stage);
}

QString LoadingProgressTracker::stage_name(LoadingStage stage) const {
  switch (stage) {
  case LoadingStage::NOT_STARTED:
    return tr("Not Started");
  case LoadingStage::INITIALIZING:
    return tr("Initializing...");
  case LoadingStage::LOADING_MAP_DATA:
    return tr("Loading Map Data...");
  case LoadingStage::LOADING_TERRAIN:
    return tr("Loading Terrain...");
  case LoadingStage::LOADING_BIOME:
    return tr("Loading Biome...");
  case LoadingStage::LOADING_WATER_FEATURES:
    return tr("Loading Water Features...");
  case LoadingStage::LOADING_ROADS:
    return tr("Loading Roads...");
  case LoadingStage::LOADING_ENVIRONMENT:
    return tr("Loading Environment...");
  case LoadingStage::LOADING_FOG:
    return tr("Loading Fog...");
  case LoadingStage::LOADING_ENTITIES:
    return tr("Loading Units & Buildings...");
  case LoadingStage::LOADING_AUDIO:
    return tr("Loading Audio...");
  case LoadingStage::GENERATING_MINIMAP:
    return tr("Generating Minimap...");
  case LoadingStage::INITIALIZING_SYSTEMS:
    return tr("Initializing Game Systems...");
  case LoadingStage::FINALIZING:
    return tr("Finalizing...");
  case LoadingStage::COMPLETED:
    return tr("Complete");
  case LoadingStage::FAILED:
    return tr("Failed");
  default:
    return tr("Unknown");
  }
}

float LoadingProgressTracker::stage_to_progress(LoadingStage stage) const {

  if (stage == LoadingStage::FAILED || stage == LoadingStage::NOT_STARTED) {
    return 0.0F;
  }
  if (stage == LoadingStage::COMPLETED) {
    return 1.0F;
  }
  if (stage == LoadingStage::FINALIZING) {
    return 0.90F;
  }
  if (stage == LoadingStage::INITIALIZING_SYSTEMS) {
    return 0.36F + 0.52F * m_muster_fraction;
  }
  return 0.03F * static_cast<float>(stage);
}

void LoadingProgressTracker::report_muster(const QString& detail, float fraction) {
  m_muster_fraction = std::clamp(fraction, m_muster_fraction, 1.0F);
  set_stage(LoadingStage::INITIALIZING_SYSTEMS, detail);
}
