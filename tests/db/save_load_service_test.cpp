#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QSqlDatabase>
#include <QStandardPaths>
#include <QString>
#include <QTemporaryDir>

#include <gtest/gtest.h>
#include <thread>

#include "core/component_core.h"
#include "core/entity.h"
#include "core/world.h"
#include "game/mods/mod_registry.h"
#include "game/session/session_context.h"
#include "save/serialization.h"
#include "systems/persistence/save_format.h"
#include "systems/persistence/save_load_service.h"
#include "systems/persistence/save_storage.h"

using namespace Game::Systems;

namespace {

auto make_world_document(int entity_count) -> QJsonDocument {
  QJsonArray entities;
  for (int i = 0; i < entity_count; ++i) {
    QJsonObject entity;
    entity["id"] = i + 1;
    entity["unit_type"] = QStringLiteral("archer");
    entities.append(entity);
  }

  QJsonObject world;
  world["entities"] = entities;
  world["nextEntityId"] = entity_count + 1;
  return QJsonDocument(world);
}

auto make_request(const QString& slot_name) -> SaveRequest {
  SaveRequest request;
  request.slot_name = slot_name;
  request.title = slot_name;
  request.map_name = QStringLiteral("River Crossing");
  request.map_path = QStringLiteral("assets/maps/river.json");
  request.mode = QStringLiteral("skirmish");
  request.difficulty = QStringLiteral("normal");
  request.metadata = QJsonObject{{"map_name", "River Crossing"}};
  request.world = make_world_document(200);
  return request;
}

void wait_for_saves(SaveLoadService& service) {
  QElapsedTimer timer;
  timer.start();
  while (service.pending_save_count() > 0 && timer.elapsed() < 30000) {
    QCoreApplication::processEvents();
  }
  ASSERT_TRUE(service.wait_for_pending_saves(30000));
  QCoreApplication::processEvents();
}

} // namespace

class SaveLoadServiceTest : public ::testing::Test {
protected:
  static void SetUpTestSuite() {
    QStandardPaths::setTestModeEnabled(true);

    s_saved_application_name = QCoreApplication::applicationName();
    const QString base = s_saved_application_name.isEmpty()
                             ? QStringLiteral("StandardOfIron")
                             : s_saved_application_name;
    QCoreApplication::setApplicationName(QStringLiteral("%1-save-tests-%2")
                                             .arg(base)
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
  }

  void TearDown() override {
    if (service) {
      service->shutdown();
      service.reset();
    }
    QDir(SaveLoadService::saves_directory()).removeRecursively();
  }

  std::unique_ptr<SaveLoadService> service;

  static QString s_saved_application_name;
};

QString SaveLoadServiceTest::s_saved_application_name;

TEST_F(SaveLoadServiceTest, SimulationVictoryBanksTrainingOnItsOwnConnection) {
  // Keep the UI connection in a transaction. The simulation should still
  // be able to commit a victory, independent of that transaction's fate.
  QSqlDatabase ui;
  for (const auto& name : QSqlDatabase::connectionNames()) {
    const auto connection = QSqlDatabase::database(name, false);
    if (connection.databaseName() == SaveLoadService::database_path()) {
      ui = connection;
      break;
    }
  }
  ASSERT_TRUE(ui.transaction());
  const QString campaign = QStringLiteral("second_punic_war");
  QString error;
  bool banked = false;
  std::thread simulation([&] {
    banked = service->bank_campaign_weapons(campaign, {}, {}, &error, {}, {100, 9});
  });
  simulation.join();
  ASSERT_TRUE(ui.rollback());
  ASSERT_TRUE(banked) << error.toStdString();
  const auto saved = service->load_campaign_training(campaign, &error);
  ASSERT_TRUE(saved.has_value()) << error.toStdString();
  EXPECT_EQ(saved->experience, 100);
  EXPECT_EQ(saved->learned_mask, 9);
}

TEST_F(SaveLoadServiceTest, BackgroundSaveReportsProgressAndCompletes) {
  int progress_events = 0;
  int finished_events = 0;
  quint64 finished_job = 0;
  QString finished_slot;
  bool finished_success = false;
  QString finished_error;

  QObject::connect(
      service.get(),
      &SaveLoadService::save_progress,
      service.get(),
      [&](quint64, const QString&, int, const QString&) { ++progress_events; });
  QObject::connect(service.get(),
                   &SaveLoadService::save_finished,
                   service.get(),
                   [&](quint64 job_id,
                       const QString& slot_name,
                       bool success,
                       const QString& error) {
                     ++finished_events;
                     finished_job = job_id;
                     finished_slot = slot_name;
                     finished_success = success;
                     finished_error = error;
                   });

  const quint64 job_id = service->begin_save(make_request("slot_a"));
  ASSERT_NE(job_id, 0U);

  wait_for_saves(*service);

  ASSERT_EQ(finished_events, 1);
  EXPECT_EQ(finished_job, job_id);
  EXPECT_EQ(finished_slot, QString("slot_a"));
  EXPECT_TRUE(finished_success) << finished_error.toStdString();

  EXPECT_GT(progress_events, 1);
  EXPECT_TRUE(service->slot_exists("slot_a"));
  EXPECT_TRUE(service->verify_save_slot("slot_a"));
}

TEST_F(SaveLoadServiceTest, CancelledSaveLeavesPreviousSaveIntact) {
  SaveRequest first = make_request("slot_b");
  first.title = QStringLiteral("Original");
  ASSERT_NE(service->begin_save(first), 0U);
  wait_for_saves(*service);
  ASSERT_TRUE(service->slot_exists("slot_b"));

  SaveRequest second = make_request("slot_b");
  second.title = QStringLiteral("Replacement");
  const quint64 job_id = service->begin_save(second);
  ASSERT_NE(job_id, 0U);
  service->cancel_save(job_id);
  wait_for_saves(*service);

  EXPECT_TRUE(service->slot_exists("slot_b"));
  EXPECT_TRUE(service->verify_save_slot("slot_b"));
}

TEST_F(SaveLoadServiceTest, BarrowCheckpointIsSeparateFromManualAndRotatingSaves) {
  const QString slot = QString::fromLatin1(Save::k_barrow_checkpoint_slot);
  ASSERT_FALSE(Save::slot_name_rejection(slot).isEmpty());
  SaveRequest checkpoint = make_request(slot);
  checkpoint.kind = Save::SlotKind::Checkpoint;
  checkpoint.mode = QStringLiteral("mission");
  checkpoint.mission_id = QStringLiteral("iron_sepulcher_watch");
  ASSERT_NE(service->begin_save(checkpoint), 0U);
  for (int i = 1; i <= 3; ++i) {
    SaveRequest automatic = make_request(QStringLiteral("autosave_%1").arg(i));
    automatic.kind = Save::SlotKind::Autosave;
    automatic.autosave_retention = 1;
    ASSERT_NE(service->begin_save(automatic), 0U);
  }
  wait_for_saves(*service);
  EXPECT_TRUE(service->verify_save_slot(slot));
  EXPECT_EQ(service->get_save_slots().size(), 2);
}

TEST_F(SaveLoadServiceTest, AutosaveSlotsRotateWithinRetention) {
  const int retention = 3;
  QStringList used;
  for (int i = 0; i < 5; ++i) {
    const QString slot = service->next_autosave_slot(retention);
    used.append(slot);
    SaveRequest request = make_request(slot);
    request.kind = Save::SlotKind::Autosave;
    request.autosave_retention = retention;
    ASSERT_NE(service->begin_save(request), 0U);
    wait_for_saves(*service);
  }

  int autosave_count = 0;
  for (const QVariant& entry : service->get_save_slots()) {
    if (entry.toMap()["kind"].toString() == QLatin1String("autosave")) {
      ++autosave_count;
    }
  }
  EXPECT_EQ(autosave_count, retention);
  EXPECT_EQ(used.at(0), QString("autosave_1"));
  EXPECT_EQ(used.at(2), QString("autosave_3"));

  EXPECT_TRUE(used.at(3).startsWith(QLatin1String("autosave_")));
}

TEST_F(SaveLoadServiceTest, LoweringRetentionPrunesOldAutosaves) {
  for (int i = 1; i <= 4; ++i) {
    SaveRequest request = make_request(QStringLiteral("autosave_%1").arg(i));
    request.kind = Save::SlotKind::Autosave;
    ASSERT_NE(service->begin_save(request), 0U);
    wait_for_saves(*service);
  }

  EXPECT_EQ(service->prune_autosaves(2), 2);
  EXPECT_FALSE(service->slot_exists("autosave_1"));
  EXPECT_TRUE(service->slot_exists("autosave_4"));
}

TEST_F(SaveLoadServiceTest, ExportedSaveCanBeImportedBack) {
  SaveRequest request = make_request("campaign_slot");
  request.mode = QStringLiteral("campaign");
  request.campaign_id = QStringLiteral("second_punic_war");
  request.mission_id = QStringLiteral("trebia");
  ASSERT_NE(service->begin_save(request), 0U);
  wait_for_saves(*service);

  const QString path = SaveLoadService::exports_directory() +
                       QStringLiteral("/campaign_slot.") + Save::package_file_suffix();
  QString error;
  ASSERT_TRUE(service->export_slot("campaign_slot", path, &error))
      << error.toStdString();
  EXPECT_EQ(service->list_exported_packages().size(), 1);

  ASSERT_TRUE(service->delete_save_slot("campaign_slot"));

  QString imported_slot;
  ASSERT_TRUE(service->import_package(path, imported_slot, &error))
      << error.toStdString();
  EXPECT_EQ(imported_slot, QString("campaign_slot"));
  EXPECT_TRUE(service->verify_save_slot("campaign_slot"));
}

TEST_F(SaveLoadServiceTest, ImportingTwiceCreatesADistinctSlot) {
  ASSERT_NE(service->begin_save(make_request("shared")), 0U);
  wait_for_saves(*service);

  const QString path = SaveLoadService::exports_directory() +
                       QStringLiteral("/shared.") + Save::package_file_suffix();
  QString error;
  ASSERT_TRUE(service->export_slot("shared", path, &error)) << error.toStdString();

  QString imported_slot;
  ASSERT_TRUE(service->import_package(path, imported_slot, &error))
      << error.toStdString();
  EXPECT_EQ(imported_slot, QString("shared_2"));
}

TEST_F(SaveLoadServiceTest, DisablingModsRestoresTheBaseSlotsAndRejectsModdedImports) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  ASSERT_TRUE(QDir(directory.path()).mkdir("hillwatch"));
  QFile manifest(directory.filePath("hillwatch/manifest.json"));
  ASSERT_TRUE(manifest.open(QIODevice::WriteOnly));
  ASSERT_GT(
      manifest.write(
          R"({"id":"hillwatch","name":"Hillwatch","version":"1.0.0","schema":1,"engine":"0.6"})"),
      0);
  manifest.close();
  const QString path = directory.filePath("hillwatch.soisave");
  ASSERT_NE(service->begin_save(make_request("original")), 0U);
  wait_for_saves(*service);
  ASSERT_TRUE(service->slot_exists("original"));
  service.reset();

  auto& mods = Game::Mods::registry();
  const auto cleanup = qScopeGuard([&mods] { mods.initialize(QString{}); });
  ASSERT_TRUE(mods.initialize(directory.path(), true)) << mods.error().toStdString();
  QString error;
  {
    SaveLoadService modded;
    EXPECT_FALSE(modded.slot_exists("original"));
    ASSERT_NE(modded.begin_save(make_request("hillwatch")), 0U);
    wait_for_saves(modded);
    ASSERT_TRUE(modded.export_slot("hillwatch", path, &error)) << error.toStdString();
  }
  ASSERT_TRUE(mods.initialize(QString{}));
  service = std::make_unique<SaveLoadService>();
  EXPECT_TRUE(service->slot_exists("original"));
  EXPECT_FALSE(service->slot_exists("hillwatch"));
  QString imported;
  EXPECT_FALSE(service->import_package(path, imported, &error));
  EXPECT_TRUE(error.contains(QStringLiteral("mods"))) << error.toStdString();
  EXPECT_TRUE(imported.isEmpty());
  EXPECT_FALSE(service->slot_exists("hillwatch"));
}

TEST_F(SaveLoadServiceTest, EmptySlotNameIsRejected) {
  EXPECT_EQ(service->begin_save(make_request("")), 0U);
  EXPECT_FALSE(service->get_last_error().isEmpty());
}

TEST_F(SaveLoadServiceTest, ScreenshotQueuedRightAfterASaveLandsOnThatSave) {

  const quint64 job_id = service->begin_save(make_request("with_preview"));
  ASSERT_NE(job_id, 0U);

  const QByteArray preview("fake-png-bytes");
  service->attach_screenshot("with_preview", preview);

  wait_for_saves(*service);

  bool found = false;
  for (const QVariant& entry : service->get_save_slots()) {
    const QVariantMap slot = entry.toMap();
    if (slot["slot_name"].toString() != QLatin1String("with_preview")) {
      continue;
    }
    found = true;
    EXPECT_EQ(slot["thumbnail"].toString(), QString::fromLatin1(preview.toBase64()));
  }
  EXPECT_TRUE(found);
  EXPECT_TRUE(service->verify_save_slot("with_preview"));
}

TEST_F(SaveLoadServiceTest, EmptyScreenshotIsIgnored) {
  ASSERT_NE(service->begin_save(make_request("no_preview")), 0U);
  service->attach_screenshot("no_preview", QByteArray());
  service->attach_screenshot(QString(), QByteArray("png"));
  wait_for_saves(*service);

  EXPECT_TRUE(service->slot_exists("no_preview"));
}

TEST_F(SaveLoadServiceTest, AManualSaveCannotUseANameTheGameRotates) {
  for (const QString& reserved : {QStringLiteral("quicksave"),
                                  QStringLiteral("autosave_1"),
                                  QStringLiteral("AUTOSAVE_12")}) {
    EXPECT_FALSE(Save::slot_name_rejection(reserved).isEmpty())
        << reserved.toStdString() << " should be refused";
  }
  EXPECT_TRUE(Save::slot_name_rejection(QStringLiteral("Before Cannae")).isEmpty());
  EXPECT_TRUE(Save::slot_name_rejection(QStringLiteral("autosaves of Rome")).isEmpty())
      << "only the exact rotation names are reserved";

  SaveRequest request = make_request(QStringLiteral("quicksave"));
  request.kind = Save::SlotKind::Manual;
  ASSERT_NE(service->begin_save(request), 0U);
  wait_for_saves(*service);
  EXPECT_FALSE(service->slot_exists("quicksave"));
  EXPECT_FALSE(service->get_last_error().isEmpty());
}

TEST_F(SaveLoadServiceTest, TheRotationStepsPastASlotHoldingAnotherKind) {
  SaveRequest quick = make_request(QStringLiteral("autosave_1"));
  quick.kind = Save::SlotKind::Quicksave;
  ASSERT_NE(service->begin_save(quick), 0U);
  wait_for_saves(*service);
  ASSERT_TRUE(service->slot_exists("autosave_1"));

  EXPECT_EQ(service->next_autosave_slot(3), QStringLiteral("autosave_2"))
      << "the rotation must not choose a slot another kind is holding";
}

TEST_F(SaveLoadServiceTest, AnImportedSaveIsNeverGivenARotatedName) {
  SaveRequest request = make_request(QStringLiteral("keeper"));
  request.kind = Save::SlotKind::Quicksave;
  ASSERT_NE(service->begin_save(request), 0U);
  wait_for_saves(*service);

  const QString package =
      SaveLoadService::exports_directory() + QStringLiteral("/quicksave.soisave");
  QString error;
  ASSERT_TRUE(service->export_slot(QStringLiteral("keeper"), package, &error))
      << error.toStdString();

  Save::Record record;
  QFile file(package);
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  ASSERT_TRUE(Save::decode_package(file.readAll(), record, &error))
      << error.toStdString();
  file.close();
  record.slot_name = QStringLiteral("autosave_1");
  QFile rewritten(package);
  ASSERT_TRUE(rewritten.open(QIODevice::WriteOnly));
  rewritten.write(Save::encode_package(record));
  rewritten.close();

  QString imported;
  ASSERT_TRUE(service->import_package(package, imported, &error))
      << error.toStdString();
  EXPECT_TRUE(Save::slot_name_rejection(imported).isEmpty())
      << imported.toStdString() << " is a name the game rotates";
}

TEST_F(SaveLoadServiceTest, APackageFromAnotherSnapshotVersionIsRefusedOnImport) {
  SaveRequest request = make_request(QStringLiteral("travelling"));
  ASSERT_NE(service->begin_save(request), 0U);
  wait_for_saves(*service);

  const QString package =
      SaveLoadService::exports_directory() + QStringLiteral("/travelling.soisave");
  QString error;
  ASSERT_TRUE(service->export_slot(QStringLiteral("travelling"), package, &error))
      << error.toStdString();

  Save::Record record;
  QFile file(package);
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  ASSERT_TRUE(Save::decode_package(file.readAll(), record, &error));
  file.close();
  record.snapshot_version = Save::k_snapshot_version + 3;
  QFile rewritten(package);
  ASSERT_TRUE(rewritten.open(QIODevice::WriteOnly));
  rewritten.write(Save::encode_package(record));
  rewritten.close();

  QString imported;
  EXPECT_FALSE(service->import_package(package, imported, &error));
  EXPECT_TRUE(error.contains("different version")) << error.toStdString();
}

TEST_F(SaveLoadServiceTest, ALoadThatCannotStartLeavesTheWorldAlone) {
  Engine::Core::World world;
  const auto entity = world.create_entity();
  ASSERT_NE(entity, nullptr);

  EXPECT_FALSE(service->load_game_from_slot(world, QStringLiteral("no_such_slot")));
  EXPECT_EQ(world.entity_count(), 1U) << "a failed load cleared the live match";
}

TEST_F(SaveLoadServiceTest, ARefusedLoadReportsThatTheWorldWasNotTouched) {
  Engine::Core::World world;
  ASSERT_NE(world.create_entity(), nullptr);

  bool discarded = true;
  EXPECT_FALSE(
      service->load_game_from_slot(world, QStringLiteral("no_such_slot"), &discarded));
  EXPECT_FALSE(discarded)
      << "a load that never reached the world must not claim it destroyed one";
  EXPECT_EQ(world.entity_count(), 1U);
}

TEST_F(SaveLoadServiceTest, APayloadWithoutABattlefieldIsRefusedBeforeTheClear) {
  SaveStorage storage(SaveLoadService::database_path());
  Save::Record record;
  record.slot_name = "no_entities";
  record.world = Save::pack(R"({"players":[]})");
  QString error;
  ASSERT_TRUE(storage.write_slot(record, &error)) << error.toStdString();

  Engine::Core::World world;
  ASSERT_NE(world.create_entity(), nullptr);

  bool discarded = true;
  EXPECT_FALSE(
      service->load_game_from_slot(world, QStringLiteral("no_entities"), &discarded));
  EXPECT_FALSE(discarded);
  EXPECT_EQ(world.entity_count(), 1U) << "the live match was cleared for a bad save";
  EXPECT_TRUE(service->get_last_error().contains("battlefield"))
      << service->get_last_error().toStdString();
}

TEST_F(SaveLoadServiceTest, ASaveThatRestoresNoUnitsIsRefusedWithTheMatchIntact) {
  SaveRequest request = make_request(QStringLiteral("hollow"));
  QJsonObject hollow;
  hollow["entities"] = QJsonArray{QJsonObject{{"id", 1}}};
  hollow["nextEntityId"] = 4;
  request.world = QJsonDocument(hollow);
  ASSERT_NE(service->begin_save(request), 0U);
  wait_for_saves(*service);

  Engine::Core::World world;
  (void)world.create_entity();
  const std::size_t before = world.entity_count();
  ASSERT_GT(before, 0U);

  bool discarded = false;
  int resets = 0;
  EXPECT_FALSE(service->load_game_from_slot(
      world, QStringLiteral("hollow"), &discarded, [&]() { ++resets; }));
  EXPECT_EQ(resets, 0);
  EXPECT_FALSE(discarded)
      << "an unusable save must be found out about before the live match is cleared";
  EXPECT_EQ(world.entity_count(), before)
      << "the battle that was running was thrown away for a save that had no units";
  EXPECT_TRUE(service->get_last_error().contains("restored no units"))
      << service->get_last_error().toStdString();
}

TEST_F(SaveLoadServiceTest, AcceptedLoadResetsTheOldMatchOnceAfterStaging) {
  SaveRequest request = make_request("accepted");
  request.world = QJsonDocument::fromJson(
      R"({"entities":[{"id":7,"unit":{"unit_type":"archer"}}]})");
  ASSERT_NE(service->begin_save(request), 0U);
  wait_for_saves(*service);

  Game::Session::SessionContext live;
  auto& world = live.world();
  const auto original = world.create_entity()->get_id();
  int resets = 0;
  bool discarded = false;
  const auto before_replace = [&]() {
    ++resets;
    EXPECT_NE(world.get_entity(original), nullptr);
    EXPECT_EQ(world.get_entity(7), nullptr);
  };
  ASSERT_TRUE(
      service->load_game_from_slot(world, "accepted", &discarded, before_replace))
      << service->get_last_error().toStdString();
  EXPECT_TRUE(discarded);
  EXPECT_EQ(resets, 1);
  EXPECT_EQ(world.get_entity(original), nullptr);
  EXPECT_NE(world.try_get<Engine::Core::UnitComponent>(7), nullptr);
}

TEST_F(SaveLoadServiceTest, InconsistentCaptureCannotReplaceThePreviousSlot) {
  auto request = make_request("safe");
  ASSERT_NE(service->begin_save(request), 0U);
  wait_for_saves(*service);
  request.title = "Broken";
  request.world =
      QJsonDocument::fromJson(R"({"entities":[{"id":42},{"id":4294967338}]})");
  ASSERT_NE(service->begin_save(request), 0U);
  wait_for_saves(*service);

  SaveStorage storage(SaveLoadService::database_path());
  Save::Record saved;
  QString error;
  ASSERT_TRUE(storage.read_slot("safe", saved, &error)) << error.toStdString();
  EXPECT_EQ(saved.title, "safe");
  EXPECT_TRUE(storage.verify_slot("safe", &error)) << error.toStdString();
}

TEST_F(SaveLoadServiceTest, DamagedWorldCannotBeImportedOrReplaceAnActiveGame) {
  Save::Record record;
  record.slot_name = "invalid";
  record.world = Save::pack(R"({"entities":[{"id":1,"unit":null}]})");
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  QFile file(directory.filePath("invalid.soisave"));
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  ASSERT_GT(file.write(Save::encode_package(record)), 0);
  file.close();
  QString imported;
  QString error;
  EXPECT_FALSE(service->import_package(file.fileName(), imported, &error));
  EXPECT_FALSE(service->slot_exists(record.slot_name));

  SaveStorage storage(SaveLoadService::database_path());
  ASSERT_TRUE(storage.write_slot(record, &error)) << error.toStdString();
  EXPECT_FALSE(service->verify_save_slot(record.slot_name, &error));
  Engine::Core::World world;
  const auto original = world.create_entity()->get_id();
  bool discarded = true;
  int resets = 0;
  EXPECT_FALSE(service->load_game_from_slot(
      world, record.slot_name, &discarded, [&]() { ++resets; }));
  EXPECT_FALSE(discarded);
  EXPECT_EQ(resets, 0);
  EXPECT_NE(world.get_entity(original), nullptr);
}

TEST_F(SaveLoadServiceTest, RepeatedImportReservesSpaceForTheSuffix) {
  const QString name(Save::k_max_slot_name_length, QLatin1Char('a'));
  ASSERT_NE(service->begin_save(make_request(name)), 0U);
  wait_for_saves(*service);
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QString path = directory.filePath("long.soisave");
  QString error;
  ASSERT_TRUE(service->export_slot(name, path, &error)) << error.toStdString();
  QString imported;
  for (const auto* suffix : {"_2", "_3"}) {
    ASSERT_TRUE(service->import_package(path, imported, &error)) << error.toStdString();
    EXPECT_EQ(imported, name.left(name.size() - 2) + suffix);
    EXPECT_TRUE(service->verify_save_slot(imported, &error)) << error.toStdString();
  }
}

TEST_F(SaveLoadServiceTest, ShutdownLeavesEverySaveInTheMainDatabaseFile) {
  ASSERT_NE(service->begin_save(make_request("cloud_slot")), 0U);
  wait_for_saves(*service);
  ASSERT_TRUE(service->slot_exists("cloud_slot"));

  const QString database = SaveLoadService::database_path();
  service->shutdown();
  service.reset();

  const QFile wal(database + QStringLiteral("-wal"));
  EXPECT_TRUE(!wal.exists() || wal.size() == 0)
      << "a clean exit left " << wal.size() << " bytes in the WAL";

  QTemporaryDir other_machine;
  ASSERT_TRUE(other_machine.isValid());
  const QString synced = other_machine.filePath(QStringLiteral("saves.sqlite"));
  ASSERT_TRUE(QFile::copy(database, synced));

  SaveStorage storage(synced);
  QString error;
  ASSERT_TRUE(storage.initialize(&error)) << error.toStdString();
  Save::Record record;
  ASSERT_TRUE(storage.read_slot(QStringLiteral("cloud_slot"), record, &error))
      << error.toStdString();
  EXPECT_TRUE(storage.verify_slot(QStringLiteral("cloud_slot"), &error))
      << error.toStdString();
}
