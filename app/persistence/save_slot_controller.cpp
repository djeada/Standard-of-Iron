#include "app/persistence/save_slot_controller.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QDebug>
#include <QMetaObject>

#include <utility>

#include "app/viewmodels/save_slots_view_model.h"
#include "game/audio/audio_cues.h"
#include "game/core/world.h"
#include "game/systems/persistence/save_load_service.h"

namespace App::Core {

namespace Save = Game::Systems::Save;

SaveSlotController::SaveSlotController(Game::Systems::SaveLoadService* service,
                                       App::ViewModels::SaveSlotsViewModel* slot_model,
                                       Engine::Core::World* world,
                                       SaveSlotHooks hooks,
                                       QObject* context)
    : m_service(service)
    , m_slots(slot_model)
    , m_world(world)
    , m_hooks(std::move(hooks))
    , m_context(context)
    , m_orchestrator(SaveOrchestrator::Callbacks{
          .simulation_running = m_hooks.simulation_running,
          .capture = m_hooks.capture,
          .deliver = [this](const QString& slot, const SaveToSlotEffects& effects) {
            QMetaObject::invokeMethod(
                m_context,
                [this, slot, effects]() { finish_request(slot, effects); },
                Qt::QueuedConnection);
          }}) {
}

void SaveSlotController::connect_service_signals() {
  if (m_service == nullptr) {
    return;
  }

  QObject::connect(
      m_service,
      &Game::Systems::SaveLoadService::save_progress,
      m_context,
      [this](
          quint64 job_id, const QString& slot_name, int percent, const QString& stage) {
        if (job_id != m_active_job) {
          return;
        }
        m_slots->set_save_progress(true, percent, stage, slot_name);
      });

  QObject::connect(m_service,
                   &Game::Systems::SaveLoadService::save_finished,
                   m_context,
                   [this](quint64 job_id,
                          const QString& slot_name,
                          bool success,
                          const QString& error) {
                     save_finished(job_id, slot_name, success, error);
                   });

  QObject::connect(m_service,
                   &Game::Systems::SaveLoadService::save_slots_changed,
                   m_slots,
                   &App::ViewModels::SaveSlotsViewModel::save_slots_changed);

  QObject::connect(
      &m_autosave_timer, &QTimer::timeout, m_context, [this]() { autosave(); });
  restart_autosave_timer();
}

void SaveSlotController::save_finished(quint64 job,
                                       const QString& slot,
                                       bool success,
                                       const QString& error) {
  // A fast worker can finish before the simulation thread's queued callback
  // has delivered its job ID to the GUI thread.
  if (slot == QLatin1String(Save::k_barrow_checkpoint_slot)) {
    finish_checkpoint(job, slot, success);
  } else {
    m_last_finished_job = job;
  }
  const bool awaiting_id =
      m_active_job == 0 && m_slots->save_in_progress() && m_progress_slot == slot;
  if (job == m_active_job || awaiting_id) {
    m_active_job = 0;
    m_slots->set_save_progress(false, success ? 100 : 0, QString(), slot);
    if (success) {
      // A refused or cancelled overwrite must keep the previous thumbnail.
      m_screenshot_target_slot = slot;
      m_screenshot_requested.store(true, std::memory_order_release);
    }
  }
  if (success) {
    Game::Audio::play_cue(Game::Audio::Cue::k_state_save_complete);
  } else {
    m_hooks.report_error(error);
    Game::Audio::play_cue(Game::Audio::Cue::k_ui_error);
  }
  emit m_slots->save_completed(slot, success, error);
}

void SaveSlotController::connect_view_model() {
  using ViewModel = App::ViewModels::SaveSlotsViewModel;
  QObject::connect(m_slots,
                   &ViewModel::error_occurred,
                   m_context,
                   [this](const QString& message) { m_hooks.report_error(message); });
  QObject::connect(m_slots, &ViewModel::autosave_interval_changed, m_context, [this] {
    restart_autosave_timer();
  });
  QObject::connect(m_slots,
                   &ViewModel::save_requested,
                   m_context,
                   [this](const QString& slot) { save_game_to_slot(slot); });
  QObject::connect(
      m_slots, &ViewModel::quicksave_requested, m_context, [this] { quicksave(); });
  QObject::connect(
      m_slots, &ViewModel::autosave_requested, m_context, [this] { autosave(); });
  QObject::connect(m_slots, &ViewModel::cancel_save_requested, m_context, [this] {
    cancel_active_save();
  });
}

void SaveSlotController::restart_autosave_timer() {
  const int minutes = m_slots->autosave_interval_minutes();
  if (minutes <= 0) {
    m_autosave_timer.stop();
    return;
  }
  m_autosave_timer.setInterval(minutes * 60 * 1000);
  m_autosave_timer.start();
}

void SaveSlotController::shutdown() {
  m_autosave_timer.stop();
  if (m_service != nullptr) {
    m_service->wait_for_pending_saves();
    m_service->disconnect(m_context);
    m_service->shutdown();
  }
}

void SaveSlotController::clear_progress() {
  m_slots->set_save_progress(false, 0, QString(), QString());
  m_progress_slot.clear();
}

void SaveSlotController::begin_save(const QString& slot_name,
                                    Game::Systems::Save::SlotKind kind,
                                    int autosave_retention) {
  if ((m_service == nullptr) || m_world == nullptr) {
    const auto error =
        QCoreApplication::translate("GameEngine", "Save: not initialized");
    m_hooks.report_error(error);
    emit m_slots->save_completed(slot_name, false, error);
    return;
  }

  if (m_slots->save_in_progress()) {
    emit m_slots->save_completed(
        slot_name,
        false,
        QCoreApplication::translate("GameEngine", "A save is already in progress."));
    return;
  }

  m_progress_slot = slot_name;
  m_slots->set_save_progress(
      true, 0, QCoreApplication::translate("GameEngine", "Queued"), slot_name);

  if (queue_capture(slot_name, kind, autosave_retention)) {
    return;
  }

  SaveToSlotEffects effects;
  {
    const std::unique_lock<std::recursive_mutex> capture_lock = m_hooks.lock_frame();
    effects = m_hooks.capture(slot_name, kind, autosave_retention);
  }
  finish_request(slot_name, effects);
}

auto SaveSlotController::queue_capture(const QString& slot_name,
                                       Game::Systems::Save::SlotKind kind,
                                       int autosave_retention) -> bool {
  return m_orchestrator.queue(slot_name, kind, autosave_retention);
}

void SaveSlotController::reset_checkpoint() {
  m_checkpoint_taken = false;
  m_checkpoint_job = 0;
  m_slots->set_checkpoint_slot({});
}

void SaveSlotController::restore_checkpoint() {
  // Loading a later manual save must not overwrite the original checkpoint.
  m_checkpoint_taken = m_hooks.checkpoint_ready && m_hooks.checkpoint_ready();
  const auto& saved = m_service->get_last_record();
  if (m_checkpoint_taken && saved.kind == Save::SlotKind::Checkpoint &&
      saved.slot_name == QLatin1String(Save::k_barrow_checkpoint_slot)) {
    m_slots->set_checkpoint_slot(saved.slot_name);
  }
}

void SaveSlotController::finish_checkpoint(quint64 job_id,
                                           const QString& slot,
                                           bool success) {
  // A queued write from a previous battle may complete after a restart.
  const auto frame = m_hooks.lock_frame();
  if (job_id != 0 && job_id == m_checkpoint_job) {
    m_checkpoint_job = 0;
    if (success) {
      m_slots->set_checkpoint_slot(slot);
    }
  }
}

void SaveSlotController::drain_pending_capture() {
  m_orchestrator.drain();

  // Capture at a complete simulation frame. Writing runs on the normal save
  // worker but never occupies or prunes the player's rotating autosaves.
  if (m_checkpoint_taken || !m_hooks.checkpoint_ready || !m_hooks.autosave_allowed() ||
      !m_hooks.checkpoint_ready()) {
    return;
  }
  m_checkpoint_taken = true;
  const QString slot = QString::fromLatin1(Save::k_barrow_checkpoint_slot);
  const auto effects = m_hooks.capture(slot, Save::SlotKind::Checkpoint, 0);
  m_checkpoint_job = effects.job_id;
  if (!effects.queued) {
    qWarning() << "Barrow Field checkpoint could not be captured:" << effects.error;
    emit m_slots->save_completed(slot, false, effects.error);
  }
}

void SaveSlotController::finish_request(const QString& slot_name,
                                        const SaveToSlotEffects& effects) {
  if (!effects.queued) {
    clear_progress();
    m_hooks.report_error(effects.error);
    emit m_slots->save_completed(slot_name, false, effects.error);
    return;
  }
  if (effects.job_id <= m_last_finished_job) {
    return;
  }

  m_active_job = effects.job_id;
  m_progress_slot = slot_name;
  m_slots->set_save_progress(
      true, 0, QCoreApplication::translate("GameEngine", "Queued"), slot_name);
}

void SaveSlotController::save_game_to_slot(const QString& slot_name) {
  begin_save(slot_name, Game::Systems::Save::SlotKind::Manual, 0);
}

void SaveSlotController::quicksave() {
  begin_save(QStringLiteral("quicksave"), Game::Systems::Save::SlotKind::Quicksave, 0);
}

void SaveSlotController::autosave() {
  if ((m_service == nullptr) || m_world == nullptr || !m_hooks.autosave_allowed() ||
      m_slots->save_in_progress()) {
    return;
  }
  const int retention = m_slots->autosave_slot_count();
  begin_save(m_service->next_autosave_slot(retention),
             Game::Systems::Save::SlotKind::Autosave,
             retention);
}

void SaveSlotController::cancel_active_save() {
  if (m_orchestrator.cancel_queued()) {
    const QString slot = m_progress_slot;
    clear_progress();
    emit m_slots->save_completed(
        slot, false, QCoreApplication::translate("GameEngine", "Save cancelled"));
    return;
  }

  if (m_active_job == 0 || (m_service == nullptr)) {
    return;
  }
  m_service->cancel_save(m_active_job);
  m_slots->set_save_progress(true,
                             m_slots->save_progress_percent(),
                             QCoreApplication::translate("GameEngine", "Cancelling..."),
                             m_progress_slot);
}

void SaveSlotController::attach_screenshot(const QImage& image) {
  const QString slot_name = m_screenshot_target_slot;
  m_screenshot_target_slot.clear();
  if (slot_name.isEmpty() || (m_service == nullptr) || image.isNull()) {
    return;
  }

  const QByteArray png = Game::Systems::Save::encode_preview(image);
  if (png.isEmpty()) {
    qWarning() << "GameEngine: failed to encode save preview for" << slot_name;
    return;
  }

  m_service->attach_screenshot(slot_name, png);
}

} // namespace App::Core
