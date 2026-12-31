#include "app/session/loading_progress_tracker.h"

#include <QCoreApplication>
#include <QEventLoop>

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
  m_progress = stage_to_progress(m_current_stage, 0.0F);
  emit stage_changed(m_current_stage, m_current_detail);
  emit progress_changed(progress());
}

void LoadingProgressTracker::set_stage(LoadingStage stage,
                                       const QString& detail,
                                       float fraction) {
  if (m_failed || is_complete() || stage < m_current_stage) {
    return;
  }

  // Readiness can fall back to waiting after some frames have already arrived.
  // Keep the new detail without rolling back the progress shown for this load.
  const float previous = m_progress;
  const bool changed = stage != m_current_stage || detail != m_current_detail;
  m_current_stage = stage;
  m_current_detail = detail;
  m_progress = std::max(previous, stage_to_progress(stage, fraction));
  if (changed) {
    emit stage_changed(stage, detail);
  }
  if (m_progress != previous) {
    emit progress_changed(m_progress);
  }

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

float LoadingProgressTracker::stage_to_progress(LoadingStage stage, float fraction) {
  fraction = std::clamp(fraction, 0.0F, 1.0F);
  switch (stage) {
  case LoadingStage::INITIALIZING:
    return 0.03F;
  case LoadingStage::LOADING_AUDIO:
    return 0.06F;
  case LoadingStage::LOADING_MAP_DATA:
    return 0.09F;
  case LoadingStage::LOADING_ENTITIES:
    return 0.12F;
  case LoadingStage::LOADING_TERRAIN:
    return 0.18F;
  case LoadingStage::LOADING_BIOME:
    return 0.21F;
  case LoadingStage::LOADING_WATER_FEATURES:
  case LoadingStage::LOADING_ROADS:
    return 0.24F;
  case LoadingStage::LOADING_ENVIRONMENT:
    return 0.27F;
  case LoadingStage::LOADING_FOG:
    return 0.30F;
  case LoadingStage::GENERATING_MINIMAP:
    return 0.33F;
  case LoadingStage::INITIALIZING_SYSTEMS:
    return 0.36F + 0.52F * fraction;
  case LoadingStage::FINALIZING:
    return 0.90F + 0.09F * fraction;
  case LoadingStage::COMPLETED:
    return 1.0F;
  default:
    return 0.0F;
  }
}

void present_loading_stage(LoadingProgressTracker* tracker,
                           LoadingProgressTracker::LoadingStage stage,
                           const QString& detail,
                           float fraction) {
  if (tracker != nullptr) {
    tracker->set_stage(stage, detail, fraction);
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
  }
}
