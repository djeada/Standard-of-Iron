#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QString>

#include <gtest/gtest.h>
#include <memory>
#include <mutex>

#include "app/persistence/save_slot_controller.h"
#include "app/viewmodels/save_slots_view_model.h"
#include "core/world.h"
#include "systems/persistence/save_load_service.h"

using App::Core::SaveSlotController;
using App::Core::SaveSlotHooks;
using App::Core::SaveToSlotEffects;
using Game::Systems::SaveLoadService;

namespace {

class SaveSlotControllerTest : public ::testing::Test {
protected:
  static void SetUpTestSuite() {
    QStandardPaths::setTestModeEnabled(true);
    s_saved_application_name = QCoreApplication::applicationName();
    QCoreApplication::setApplicationName(
        QStringLiteral("StandardOfIron-slot-controller-%1")
            .arg(QCoreApplication::applicationPid()));
  }

  static void TearDownTestSuite() {
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .removeRecursively();
    QCoreApplication::setApplicationName(s_saved_application_name);
    QStandardPaths::setTestModeEnabled(false);
  }

  void SetUp() override {
    QDir(SaveLoadService::saves_directory()).removeRecursively();
    service = std::make_unique<SaveLoadService>();
    slot_model = std::make_unique<App::ViewModels::SaveSlotsViewModel>(service.get());
    controller = std::make_unique<SaveSlotController>(
        service.get(),
        slot_model.get(),
        &world,
        SaveSlotHooks{
            .simulation_running = [this]() { return running; },
            .capture =
                [this](const QString& slot, Game::Systems::Save::SlotKind kind, int) {
                  ++captures;
                  if (kind == Game::Systems::Save::SlotKind::Checkpoint) {
                    captured_slot = slot;
                    return SaveToSlotEffects{.queued = true, .job_id = 17};
                  }
                  SaveToSlotEffects effects;
                  effects.error = QStringLiteral("no world in this fixture");
                  return effects;
                },
            .lock_frame = [this]() { return std::unique_lock(frame_mutex); },
            .report_error = [this](const QString& message) { errors << message; },
            .autosave_allowed = [this]() { return allowed; },
            .checkpoint_ready =
                [this]() {
                  return barrow_clear;
                }},
        &context);
    controller->connect_view_model();
    controller->connect_service_signals();
  }

  void TearDown() override {
    controller->shutdown();
    controller.reset();
    slot_model.reset();
    service.reset();
    QDir(SaveLoadService::saves_directory()).removeRecursively();
  }

  QObject context;
  Engine::Core::World world;
  std::recursive_mutex frame_mutex;
  std::unique_ptr<SaveLoadService> service;
  std::unique_ptr<App::ViewModels::SaveSlotsViewModel> slot_model;
  std::unique_ptr<SaveSlotController> controller;
  bool running = false;
  int captures = 0;
  bool allowed = true;
  bool barrow_clear = false;
  QString captured_slot;
  QStringList errors;

  static QString s_saved_application_name;
};

QString SaveSlotControllerTest::s_saved_application_name;

} // namespace

TEST_F(SaveSlotControllerTest, AutosaveCapturesOnceAndClearsProgressWhenRefused) {
  controller->autosave();

  EXPECT_EQ(captures, 1);
  ASSERT_EQ(errors.size(), 1);
  EXPECT_EQ(errors.front(), QStringLiteral("no world in this fixture"));
  EXPECT_FALSE(slot_model->save_in_progress());
}

TEST_F(SaveSlotControllerTest, TheAutosaveSignalFromTheViewModelReachesTheController) {
  emit slot_model->autosave_requested();
  EXPECT_EQ(captures, 1);
}

TEST_F(SaveSlotControllerTest, CheckpointAppearsOnlyAfterTheFirstClearIsWritten) {
  controller->drain_pending_capture();
  EXPECT_EQ(captures, 0);
  barrow_clear = true;
  allowed = false;
  controller->drain_pending_capture();
  EXPECT_EQ(captures, 0);
  allowed = true;
  controller->drain_pending_capture();
  controller->drain_pending_capture();
  EXPECT_EQ(captures, 1);
  EXPECT_EQ(captured_slot,
            QString::fromLatin1(Game::Systems::Save::k_barrow_checkpoint_slot));
  EXPECT_TRUE(slot_model->checkpoint_slot().isEmpty());

  emit service->save_finished(17, captured_slot, true, {});
  EXPECT_EQ(slot_model->checkpoint_slot(), captured_slot);
  controller->reset_checkpoint();
  EXPECT_TRUE(slot_model->checkpoint_slot().isEmpty());
}

TEST_F(SaveSlotControllerTest, RestartIgnoresAWriteFromThePreviousWatch) {
  barrow_clear = true;
  controller->drain_pending_capture();
  controller->reset_checkpoint();
  emit service->save_finished(17, captured_slot, true, {});
  EXPECT_TRUE(slot_model->checkpoint_slot().isEmpty());

  // A manual save made later in the battle must not replace the checkpoint.
  controller->restore_checkpoint();
  controller->drain_pending_capture();
  EXPECT_EQ(captures, 1);
  EXPECT_TRUE(slot_model->checkpoint_slot().isEmpty());
}

TEST_F(SaveSlotControllerTest, QuicksaveUsesTheSameCapturePath) {
  controller->quicksave();
  EXPECT_EQ(captures, 1);
  EXPECT_FALSE(slot_model->save_in_progress());
}

TEST_F(SaveSlotControllerTest, RefusedCaptureSignalsCompletionAndAllowsRetry) {
  int failures = 0;
  QObject::connect(slot_model.get(),
                   &App::ViewModels::SaveSlotsViewModel::save_completed,
                   &context,
                   [&](const QString& slot, bool success, const QString& error) {
                     EXPECT_EQ(slot, "manual");
                     EXPECT_FALSE(success);
                     EXPECT_FALSE(error.isEmpty());
                     ++failures;
                   });
  controller->save_game_to_slot("manual");
  controller->save_game_to_slot("manual");
  EXPECT_EQ(failures, 2);
  EXPECT_EQ(captures, 2);
  EXPECT_FALSE(slot_model->save_in_progress());
  EXPECT_FALSE(controller->consume_screenshot_request());
}

TEST_F(SaveSlotControllerTest, DrainedCaptureStaysBusyUntilTheGuiReceivesIt) {
  running = true;
  controller->quicksave();
  controller->drain_pending_capture();
  EXPECT_TRUE(slot_model->save_in_progress());
  controller->autosave();
  controller->drain_pending_capture();
  EXPECT_EQ(captures, 1);
  QCoreApplication::processEvents();
  EXPECT_FALSE(slot_model->save_in_progress());
  EXPECT_FALSE(controller->consume_screenshot_request());
}

TEST_F(SaveSlotControllerTest, CompletedJobCannotBeReopenedByLateCaptureDelivery) {
  running = true;
  controller->quicksave();
  const QString slot = QStringLiteral("quicksave");
  emit service->save_finished(42, slot, true, {});
  controller->finish_request(slot, {.queued = true, .job_id = 42});
  EXPECT_FALSE(slot_model->save_in_progress());
  EXPECT_TRUE(controller->consume_screenshot_request());
  EXPECT_FALSE(controller->consume_screenshot_request());
}

TEST_F(SaveSlotControllerTest, CheckpointCompletionDoesNotFinishAPendingQuicksave) {
  running = true;
  controller->quicksave();
  barrow_clear = true;
  controller->drain_pending_capture();
  ASSERT_FALSE(captured_slot.isEmpty());
  emit service->save_finished(17, captured_slot, true, {});
  EXPECT_EQ(slot_model->checkpoint_slot(), captured_slot);
  EXPECT_TRUE(slot_model->save_in_progress());
  EXPECT_FALSE(controller->consume_screenshot_request());
  QCoreApplication::processEvents();
  EXPECT_FALSE(slot_model->save_in_progress());
  EXPECT_EQ(errors.size(), 1);
}
