#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>

#include <gtest/gtest.h>
#include <memory>
#include <numbers>

#include "map/campaign_definition.h"
#include "systems/persistence/save_format.h"
#include "systems/persistence/save_storage.h"

using namespace Game::Systems;

namespace {

auto make_record(const QString& slot_name,
                 const QString& title,
                 const QByteArray& world = QByteArray("{\"entities\":[]}"))
    -> Save::Record {
  Save::Record record;
  record.slot_name = slot_name;
  record.title = title;
  record.map_name = QStringLiteral("Test Map");
  record.map_path = QStringLiteral("assets/maps/test.json");
  record.mode = QStringLiteral("skirmish");
  record.difficulty = QStringLiteral("normal");
  record.world = Save::pack(world);
  return record;
}

} // namespace

class SaveStorageTest : public ::testing::Test {
protected:
  void SetUp() override {
    storage = std::make_unique<SaveStorage>(":memory:");
    QString error;
    ASSERT_TRUE(storage->initialize(&error))
        << "Failed to initialize: " << error.toStdString();
  }

  void TearDown() override { storage.reset(); }

  auto database() const -> QSqlDatabase {
    return QSqlDatabase::database(
        QStringLiteral("SaveStorage_%1")
            .arg(reinterpret_cast<quintptr>(storage.get()), 0, 16));
  }

  std::unique_ptr<SaveStorage> storage;
};

TEST_F(SaveStorageTest, SaveAndLoadSlotRoundTrips) {
  QJsonObject metadata;
  metadata["player_name"] = "TestPlayer";
  metadata["game_time"] = 3600;

  Save::Record record = make_record("save_load_test", "Original Title");
  record.metadata = metadata;
  record.screenshot = QByteArray("screenshot-bytes");
  record.play_time_seconds = 42.5;

  QString error;
  ASSERT_TRUE(storage->write_slot(record, &error))
      << "Save failed: " << error.toStdString();

  Save::Record loaded;
  ASSERT_TRUE(storage->read_slot("save_load_test", loaded, &error))
      << "Load failed: " << error.toStdString();

  EXPECT_EQ(loaded.title, QString("Original Title"));
  EXPECT_EQ(loaded.screenshot, record.screenshot);
  EXPECT_DOUBLE_EQ(loaded.play_time_seconds, 42.5);
  EXPECT_EQ(loaded.metadata["player_name"].toString(), QString("TestPlayer"));
  EXPECT_EQ(loaded.metadata["game_time"].toInt(), 3600);

  QByteArray world;
  ASSERT_TRUE(Save::unpack(loaded.world, world, &error))
      << "Unpack failed: " << error.toStdString();
  EXPECT_EQ(world, QByteArray("{\"entities\":[]}"));
}

TEST_F(SaveStorageTest, WorldStateIsStoredCompressed) {
  const QByteArray world(256 * 1024, 'A');
  QString error;
  ASSERT_TRUE(storage->write_slot(make_record("compressed", "Big", world), &error));

  Save::Record loaded;
  ASSERT_TRUE(storage->read_slot("compressed", loaded, &error));
  EXPECT_EQ(loaded.world.compression, Save::Compression::Zlib);
  EXPECT_EQ(loaded.world.raw_size, world.size());
  EXPECT_LT(loaded.world.blob.size(), world.size());

  QByteArray restored;
  ASSERT_TRUE(Save::unpack(loaded.world, restored, &error));
  EXPECT_EQ(restored, world);
}

TEST_F(SaveStorageTest, CampaignAndSkirmishStateAreStoredSeparately) {
  Save::Record campaign = make_record("campaign_slot", "Campaign Save");
  campaign.mode = QStringLiteral("campaign");
  campaign.campaign_id = QStringLiteral("second_punic_war");
  campaign.mission_id = QStringLiteral("cannae");
  campaign.difficulty = QStringLiteral("hard");
  campaign.kind = Save::SlotKind::Manual;

  Save::Record skirmish = make_record("skirmish_slot", "Skirmish Save");
  skirmish.mission_id = QStringLiteral("assets/maps/river.json");
  skirmish.kind = Save::SlotKind::Autosave;

  QString error;
  ASSERT_TRUE(storage->write_slot(campaign, &error)) << error.toStdString();
  ASSERT_TRUE(storage->write_slot(skirmish, &error)) << error.toStdString();

  Save::Record loaded_campaign;
  ASSERT_TRUE(storage->read_slot("campaign_slot", loaded_campaign, &error));
  EXPECT_EQ(loaded_campaign.mode, QString("campaign"));
  EXPECT_EQ(loaded_campaign.campaign_id, QString("second_punic_war"));
  EXPECT_EQ(loaded_campaign.mission_id, QString("cannae"));
  EXPECT_EQ(loaded_campaign.difficulty, QString("hard"));
  EXPECT_EQ(loaded_campaign.kind, Save::SlotKind::Manual);

  Save::Record loaded_skirmish;
  ASSERT_TRUE(storage->read_slot("skirmish_slot", loaded_skirmish, &error));
  EXPECT_EQ(loaded_skirmish.mode, QString("skirmish"));
  EXPECT_TRUE(loaded_skirmish.campaign_id.isEmpty());
  EXPECT_EQ(loaded_skirmish.kind, Save::SlotKind::Autosave);
}

TEST_F(SaveStorageTest, OverwriteKeepsLatestContent) {
  QString error;
  Save::Record first = make_record("overwrite", "First", QByteArray("state-one"));
  first.metadata = QJsonObject{{"version", 1}};
  first.updated_at = QStringLiteral("2026-01-01T00:00:00.123Z");
  ASSERT_TRUE(storage->write_slot(first, &error));

  Save::Record second = make_record("overwrite", "Second", QByteArray("state-two"));
  second.metadata = QJsonObject{{"version", 2}};
  second.updated_at = QStringLiteral("2026-01-01T00:00:00.456Z");
  ASSERT_TRUE(storage->write_slot(second, &error));

  Save::Record loaded;
  ASSERT_TRUE(storage->read_slot("overwrite", loaded, &error));
  EXPECT_EQ(loaded.title, QString("Second"));
  EXPECT_EQ(loaded.created_at, first.updated_at);
  EXPECT_EQ(loaded.updated_at, second.updated_at);
  EXPECT_EQ(loaded.metadata["version"].toInt(), 2);

  QByteArray world;
  ASSERT_TRUE(Save::unpack(loaded.world, world, &error));
  EXPECT_EQ(world, QByteArray("state-two"));
}

TEST_F(SaveStorageTest, FailedVerificationRollsBackTheWholeOverwrite) {
  Save::Record first = make_record("mine", "Original");
  first.screenshot = QByteArray("first preview");
  first.metadata = QJsonObject{{"version", 1}};
  ASSERT_TRUE(storage->write_slot(first));

  Save::Record next = make_record("mine", "Replacement", QByteArray("state-two"));
  next.screenshot = QByteArray("second preview");
  next.metadata = QJsonObject{{"version", 2}};

  // Change exactly one field after SQLite has accepted each replacement.
  QSqlQuery query(database());
  ASSERT_TRUE(query.exec(QStringLiteral("PRAGMA recursive_triggers = OFF")));
  const QStringList damage = {QStringLiteral("world_state = X'00'"),
                              QStringLiteral("world_raw_size = 0"),
                              QStringLiteral("world_raw_checksum = 'bad'"),
                              QStringLiteral("world_blob_checksum = 'bad'"),
                              QStringLiteral("compression = 'bad'"),
                              QStringLiteral("format_version = -1"),
                              QStringLiteral("snapshot_version = -1"),
                              QStringLiteral("created_at = 'bad'"),
                              QStringLiteral("updated_at = 'bad'"),
                              QStringLiteral("title = 'bad'"),
                              QStringLiteral("kind = 'autosave'"),
                              QStringLiteral("metadata = X'7b7d'"),
                              QStringLiteral("screenshot = NULL")};
  for (const QString& change : damage) {
    SCOPED_TRACE(change.toStdString());
    ASSERT_TRUE(query.exec(QStringLiteral(
                               "CREATE TRIGGER damage_save AFTER UPDATE ON saves "
                               "BEGIN UPDATE saves SET %1 "
                               "WHERE slot_name = NEW.slot_name; END")
                               .arg(change)))
        << query.lastError().text().toStdString();

    QString error;
    EXPECT_FALSE(storage->write_slot(next, &error));
    EXPECT_FALSE(error.isEmpty());
    ASSERT_TRUE(query.exec(QStringLiteral("DROP TRIGGER damage_save")));

    Save::Record loaded;
    ASSERT_TRUE(storage->read_slot(first.slot_name, loaded, &error))
        << error.toStdString();
    EXPECT_EQ(loaded.title, first.title);
    EXPECT_EQ(loaded.world.blob, first.world.blob);
    EXPECT_EQ(loaded.metadata, first.metadata);
    EXPECT_EQ(loaded.screenshot, first.screenshot);
  }
  EXPECT_TRUE(storage->write_slot(next));
}

TEST_F(SaveStorageTest, UnreadableMetadataRefusesLoadAndKeepsTheSlot) {
  ASSERT_TRUE(storage->write_slot(make_record("mine", "Original")));
  QSqlQuery query(database());
  ASSERT_TRUE(query.exec(QStringLiteral("UPDATE saves SET metadata = '[]'")));
  QString error;
  Save::Record loaded;
  EXPECT_FALSE(storage->read_slot("mine", loaded, &error));
  EXPECT_FALSE(error.isEmpty());
  EXPECT_TRUE(storage->slot_exists("mine"));
}

TEST_F(SaveStorageTest, LoadNonExistentSlotFails) {
  Save::Record loaded;
  QString error;
  EXPECT_FALSE(storage->read_slot("nonexistent_slot", loaded, &error));
  EXPECT_FALSE(error.isEmpty());
}

TEST_F(SaveStorageTest, EmptySlotNameIsRejected) {
  QString error;
  EXPECT_FALSE(storage->write_slot(make_record("", "No Slot"), &error));
  EXPECT_FALSE(error.isEmpty());
}

TEST_F(SaveStorageTest, ListSlotsExposesModeAndSizes) {
  QString error;
  ASSERT_TRUE(storage->write_slot(make_record("slot1", "Title 1"), &error));
  ASSERT_TRUE(storage->write_slot(make_record("slot2", "Title 2"), &error));

  const QVariantList slot_list = storage->list_slots(&error);
  ASSERT_TRUE(error.isEmpty()) << error.toStdString();
  ASSERT_EQ(slot_list.size(), 2);

  bool found = false;
  for (const QVariant& entry : slot_list) {
    const QVariantMap slot = entry.toMap();
    if (slot["slot_name"].toString() != "slot1") {
      continue;
    }
    found = true;
    EXPECT_EQ(slot["title"].toString(), QString("Title 1"));
    EXPECT_EQ(slot["mode"].toString(), QString("skirmish"));
    EXPECT_EQ(slot["kind"].toString(), QString("manual"));
    EXPECT_GT(slot["stored_size"].toLongLong(), 0);
    EXPECT_GT(slot["uncompressed_size"].toLongLong(), 0);
  }
  EXPECT_TRUE(found);
}

TEST_F(SaveStorageTest, SlotNamesByKindAreOrderedOldestFirst) {
  QString error;
  for (int i = 1; i <= 3; ++i) {
    Save::Record record =
        make_record(QStringLiteral("autosave_%1").arg(i), QStringLiteral("Auto"));
    record.kind = Save::SlotKind::Autosave;
    record.updated_at = QStringLiteral("2026-01-0%1T00:00:00.000").arg(i);
    ASSERT_TRUE(storage->write_slot(record, &error)) << error.toStdString();
  }
  Save::Record const manual = make_record("manual_slot", "Manual");
  ASSERT_TRUE(storage->write_slot(manual, &error));

  const QStringList autosaves = storage->slot_names_by_kind(Save::SlotKind::Autosave);
  ASSERT_EQ(autosaves.size(), 3);
  EXPECT_EQ(autosaves.at(0), QString("autosave_1"));
  EXPECT_EQ(autosaves.at(2), QString("autosave_3"));
}

TEST_F(SaveStorageTest, ListingAndRotationSortMillisecondsAndBreakTiesConsistently) {
  Save::Record record = make_record("first", "Auto");
  record.kind = Save::SlotKind::Autosave;
  record.updated_at = QStringLiteral("2026-03-01T12:00:00.950Z");
  ASSERT_TRUE(storage->write_slot(record));
  record.slot_name = QStringLiteral("oldest");
  record.updated_at = QStringLiteral("2026-03-01T12:00:00.949Z");
  ASSERT_TRUE(storage->write_slot(record));
  record.slot_name = QStringLiteral("second");
  record.updated_at = QStringLiteral("2026-03-01T12:00:00.950Z");
  ASSERT_TRUE(storage->write_slot(record));

  const QStringList expected = {QStringLiteral("oldest"),
                                QStringLiteral("first"),
                                QStringLiteral("second")};
  EXPECT_EQ(storage->slot_names_by_kind(record.kind), expected);
  const QVariantList listing = storage->list_slots();
  ASSERT_EQ(listing.size(), expected.size());
  for (int i = 0; i < listing.size(); ++i) {
    EXPECT_EQ(listing.at(i).toMap().value(QStringLiteral("slot_name")).toString(),
              expected.at(expected.size() - i - 1));
  }
}

TEST_F(SaveStorageTest, VerifySlotDetectsCorruptedPayload) {
  QString error;
  Save::Record record = make_record("corrupt", "Corrupt", QByteArray(4096, 'x'));

  record.world.blob = record.world.blob.left(record.world.blob.size() / 2);
  ASSERT_TRUE(storage->write_slot(record, &error));

  EXPECT_FALSE(storage->verify_slot("corrupt", &error));
  EXPECT_TRUE(error.contains("corrupted")) << error.toStdString();
}

TEST_F(SaveStorageTest, DeleteSlot) {
  QString error;
  ASSERT_TRUE(storage->write_slot(make_record("delete_test", "Title"), &error));
  EXPECT_TRUE(storage->slot_exists("delete_test"));

  EXPECT_TRUE(storage->delete_slot("delete_test", &error))
      << "Delete failed: " << error.toStdString();
  EXPECT_FALSE(storage->slot_exists("delete_test"));
  EXPECT_EQ(storage->list_slots(&error).size(), 0);
}

TEST_F(SaveStorageTest, DeleteNonExistentSlotFails) {
  QString error;
  EXPECT_FALSE(storage->delete_slot("nonexistent_delete", &error));
  EXPECT_FALSE(error.isEmpty());
}

TEST_F(SaveStorageTest, ComplexMetadataSurvivesRoundTrip) {
  QJsonObject nested;
  nested["nested_field"] = "nested_value";

  QJsonArray array;
  array.append(1);
  array.append(2);
  array.append(3);

  QJsonObject metadata;
  metadata["int_value"] = 42;
  metadata["double_value"] = std::numbers::pi;
  metadata["string_value"] = "test_string";
  metadata["bool_value"] = true;
  metadata["nested"] = nested;
  metadata["array"] = array;

  Save::Record record = make_record("complex_metadata", "Complex");
  record.metadata = metadata;

  QString error;
  ASSERT_TRUE(storage->write_slot(record, &error));

  Save::Record loaded;
  ASSERT_TRUE(storage->read_slot("complex_metadata", loaded, &error));
  EXPECT_EQ(loaded.metadata["int_value"].toInt(), 42);
  EXPECT_DOUBLE_EQ(loaded.metadata["double_value"].toDouble(), std::numbers::pi);
  EXPECT_EQ(loaded.metadata["string_value"].toString(), QString("test_string"));
  EXPECT_TRUE(loaded.metadata["bool_value"].toBool());
  EXPECT_EQ(loaded.metadata["nested"].toObject()["nested_field"].toString(),
            QString("nested_value"));
  EXPECT_EQ(loaded.metadata["array"].toArray().size(), 3);
}

TEST_F(SaveStorageTest, LargeSaveRoundTrips) {
  const QByteArray world(1024 * 1024, 'A');
  Save::Record record = make_record("large_data", "Large", world);
  record.screenshot = QByteArray(512 * 1024, 'B');

  QString error;
  ASSERT_TRUE(storage->write_slot(record, &error))
      << "Failed to save large data: " << error.toStdString();

  Save::Record loaded;
  ASSERT_TRUE(storage->read_slot("large_data", loaded, &error));
  EXPECT_EQ(loaded.screenshot.size(), 512 * 1024);

  QByteArray restored;
  ASSERT_TRUE(Save::unpack(loaded.world, restored, &error));
  EXPECT_EQ(restored.size(), 1024 * 1024);
}

TEST_F(SaveStorageTest, MultipleSavesAndDeletes) {
  QString error;
  for (int i = 0; i < 10; i++) {
    ASSERT_TRUE(storage->write_slot(
        make_record(QString("slot_%1").arg(i), QString("Title %1").arg(i)), &error));
  }

  EXPECT_EQ(storage->list_slots(&error).size(), 10);

  for (int i = 0; i < 5; i++) {
    EXPECT_TRUE(storage->delete_slot(QString("slot_%1").arg(i), &error));
  }

  const QVariantList remaining = storage->list_slots(&error);
  EXPECT_EQ(remaining.size(), 5);
  for (const QVariant& entry : remaining) {
    const int slot_num = entry.toMap()["slot_name"].toString().mid(5).toInt();
    EXPECT_GE(slot_num, 5);
    EXPECT_LT(slot_num, 10);
  }
}

TEST(SaveStorageSchemaTest, DatabaseWithAForeignSchemaIsRebuiltFromScratch) {
  QTemporaryDir const temp_dir;
  ASSERT_TRUE(temp_dir.isValid());
  const QString database_path = temp_dir.filePath(QStringLiteral("saves.sqlite"));

  {
    QSqlDatabase legacy = QSqlDatabase::addDatabase(
        QStringLiteral("QSQLITE"), QStringLiteral("legacy_schema_fixture"));
    legacy.setDatabaseName(database_path);
    ASSERT_TRUE(legacy.open());

    QSqlQuery query(legacy);
    ASSERT_TRUE(query.exec(
        QStringLiteral("CREATE TABLE saves (id INTEGER PRIMARY KEY AUTOINCREMENT, "
                       "slot_name TEXT UNIQUE NOT NULL, title TEXT NOT NULL, "
                       "world_state BLOB NOT NULL)")))
        << query.lastError().text().toStdString();
    ASSERT_TRUE(query.exec(
        QStringLiteral("INSERT INTO saves (slot_name, title, world_state) "
                       "VALUES ('old_slot', 'Legacy Save', 'legacy-bytes')")));
    ASSERT_TRUE(query.exec(QStringLiteral("PRAGMA user_version = 3")));
    legacy.close();
  }
  QSqlDatabase::removeDatabase(QStringLiteral("legacy_schema_fixture"));

  SaveStorage storage(database_path);
  QString error;
  ASSERT_TRUE(storage.initialize(&error)) << error.toStdString();

  EXPECT_TRUE(storage.list_slots(&error).isEmpty());
  EXPECT_FALSE(storage.slot_exists("old_slot"));

  ASSERT_TRUE(storage.write_slot(make_record("fresh", "Fresh Save"), &error))
      << error.toStdString();
  EXPECT_TRUE(storage.verify_slot("fresh", &error)) << error.toStdString();
}

TEST(SaveStorageSchemaTest, ReopeningACurrentDatabaseKeepsExistingSaves) {
  QTemporaryDir const temp_dir;
  ASSERT_TRUE(temp_dir.isValid());
  const QString database_path = temp_dir.filePath(QStringLiteral("saves.sqlite"));

  QString error;
  {
    SaveStorage storage(database_path);
    ASSERT_TRUE(storage.initialize(&error)) << error.toStdString();
    ASSERT_TRUE(storage.write_slot(make_record("kept", "Kept Save"), &error))
        << error.toStdString();
  }

  SaveStorage const reopened(database_path);
  ASSERT_TRUE(reopened.initialize(&error)) << error.toStdString();
  EXPECT_TRUE(reopened.slot_exists("kept"));

  Save::Record loaded;
  ASSERT_TRUE(reopened.read_slot("kept", loaded, &error)) << error.toStdString();
  EXPECT_EQ(loaded.title, QString("Kept Save"));
}

TEST_F(SaveStorageTest, ScreenshotCanBeAttachedAfterTheSaveIsWritten) {
  QString error;
  ASSERT_TRUE(storage->write_slot(make_record("with_preview", "Preview"), &error));

  Save::Record before;
  ASSERT_TRUE(storage->read_slot("with_preview", before, &error));
  EXPECT_TRUE(before.screenshot.isEmpty());

  const QByteArray preview("fake-png-bytes");
  ASSERT_TRUE(storage->update_screenshot("with_preview", preview, &error))
      << error.toStdString();

  Save::Record after;
  ASSERT_TRUE(storage->read_slot("with_preview", after, &error));
  EXPECT_EQ(after.screenshot, preview);

  EXPECT_EQ(after.title, before.title);
  EXPECT_EQ(after.world.raw_checksum, before.world.raw_checksum);
  EXPECT_TRUE(storage->verify_slot("with_preview", &error)) << error.toStdString();

  const QVariantList slot_list = storage->list_slots(&error);
  ASSERT_EQ(slot_list.size(), 1);
  EXPECT_EQ(slot_list.at(0).toMap()["thumbnail"].toString(),
            QString::fromLatin1(preview.toBase64()));
}

TEST_F(SaveStorageTest, AttachingAScreenshotToAMissingSlotFails) {
  QString error;
  EXPECT_FALSE(storage->update_screenshot("nope", QByteArray("png"), &error));
  EXPECT_FALSE(error.isEmpty());
}

namespace {

void write_legacy_v2_database(const QString& database_path) {
  const QString connection = QStringLiteral("legacy_v2_fixture");
  {
    QSqlDatabase legacy =
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
    legacy.setDatabaseName(database_path);
    ASSERT_TRUE(legacy.open());

    QSqlQuery query(legacy);
    ASSERT_TRUE(query.exec(QStringLiteral(
        "CREATE TABLE saves (slot_name TEXT PRIMARY KEY NOT NULL, title TEXT NOT "
        "NULL, map_name TEXT NOT NULL, map_path TEXT NOT NULL, mode TEXT NOT NULL, "
        "campaign_id TEXT NOT NULL, mission_id TEXT NOT NULL, difficulty TEXT NOT "
        "NULL, kind TEXT NOT NULL, play_time_seconds REAL NOT NULL, created_at TEXT "
        "NOT NULL, updated_at TEXT NOT NULL, format_version INTEGER NOT NULL, "
        "compression TEXT NOT NULL, world_raw_size INTEGER NOT NULL, "
        "world_raw_checksum TEXT NOT NULL, world_blob_checksum TEXT NOT NULL, "
        "metadata BLOB NOT NULL, world_state BLOB NOT NULL, screenshot BLOB)")))
        << query.lastError().text().toStdString();
    ASSERT_TRUE(query.exec(QStringLiteral(
        "CREATE TABLE campaign_progress (campaign_id TEXT PRIMARY KEY NOT NULL, "
        "completed INTEGER NOT NULL DEFAULT 0, unlocked INTEGER NOT NULL DEFAULT 0, "
        "completed_at TEXT)")));
    ASSERT_TRUE(query.exec(QStringLiteral(
        "CREATE TABLE campaign_missions (campaign_id TEXT NOT NULL, mission_id TEXT "
        "NOT NULL, order_index INTEGER NOT NULL, unlocked INTEGER NOT NULL DEFAULT "
        "0, completed INTEGER NOT NULL DEFAULT 0, completed_at TEXT, PRIMARY KEY "
        "(campaign_id, mission_id))")));
    ASSERT_TRUE(query.exec(QStringLiteral(
        "CREATE TABLE mission_results (mission_id TEXT NOT NULL, mode TEXT NOT NULL, "
        "campaign_id TEXT NOT NULL, completed INTEGER NOT NULL DEFAULT 0, "
        "completion_time REAL, difficulty TEXT, result TEXT, completed_at TEXT, "
        "created_at TEXT NOT NULL, updated_at TEXT NOT NULL, PRIMARY KEY (mission_id, "
        "mode, campaign_id))")));

    const Save::Payload payload = Save::pack(QByteArray("{\"entities\":[]}"));
    QSqlQuery insert(legacy);
    ASSERT_TRUE(insert.prepare(QStringLiteral(
        "INSERT INTO saves VALUES ('old_campaign_save', 'Before Cannae', 'Apulia', "
        "'assets/maps/apulia.json', 'campaign', 'second_punic_war', 'cannae', "
        "'normal', 'manual', 900.0, '2026-01-01T00:00:00.000Z', "
        "'2026-01-01T00:00:00.000Z', 1, :compression, :raw_size, :raw_checksum, "
        ":blob_checksum, '{}', :blob, NULL)")));
    insert.bindValue(QStringLiteral(":compression"),
                     Save::compression_to_string(payload.compression));
    insert.bindValue(QStringLiteral(":raw_size"), payload.raw_size);
    insert.bindValue(QStringLiteral(":raw_checksum"), payload.raw_checksum);
    insert.bindValue(QStringLiteral(":blob_checksum"), payload.blob_checksum);
    insert.bindValue(QStringLiteral(":blob"), payload.blob);
    ASSERT_TRUE(insert.exec()) << insert.lastError().text().toStdString();

    ASSERT_TRUE(query.exec(QStringLiteral(
        "INSERT INTO campaign_missions VALUES ('second_punic_war', 'ticinus', 0, 1, "
        "1, '2026-01-01T00:00:00.000Z')")));
    ASSERT_TRUE(query.exec(QStringLiteral(
        "INSERT INTO campaign_missions VALUES ('second_punic_war', 'cannae', 1, 1, "
        "0, NULL)")));
    ASSERT_TRUE(query.exec(QStringLiteral("PRAGMA user_version = 2")));
    legacy.close();
  }
  QSqlDatabase::removeDatabase(connection);
}

auto quarantined_siblings(const QString& database_path) -> QStringList {
  const QFileInfo info(database_path);
  return QDir(info.absolutePath())
      .entryList({info.fileName() + QStringLiteral(".unreadable-*")}, QDir::Files);
}

} // namespace

TEST(SaveStorageSafetyTest, OpenErrorsLeaveThePathUntouchedAndAllowRetry) {
  QTemporaryDir const dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("saves.sqlite"));
  ASSERT_TRUE(QDir().mkdir(path));

  SaveStorage storage(path);
  QString error;
  EXPECT_FALSE(storage.initialize(&error));
  EXPECT_FALSE(error.isEmpty());
  EXPECT_TRUE(storage.quarantined_path().isEmpty());
  ASSERT_TRUE(QFileInfo(path).isDir());

  ASSERT_TRUE(QDir().rmdir(path));
  ASSERT_TRUE(storage.initialize(&error)) << error.toStdString();
  EXPECT_TRUE(storage.health_error().isEmpty());
}

TEST(SaveStorageSafetyTest, MigrationBackupIncludesWalAndKeepsOlderBackups) {
  QTemporaryDir const dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("player's saves.sqlite"));
  write_legacy_v2_database(path);
  const QString backup = path + QStringLiteral(".v2-backup");
  QFile prior(backup);
  ASSERT_TRUE(prior.open(QIODevice::WriteOnly));
  ASSERT_EQ(prior.write("previous"), 8);
  prior.close();

  const QString writer_name = QStringLiteral("wal_writer");
  const QString reader_name = QStringLiteral("backup_reader");
  {
    QSqlDatabase writer =
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), writer_name);
    writer.setDatabaseName(path);
    ASSERT_TRUE(writer.open());
    QSqlQuery update(writer);
    ASSERT_TRUE(update.exec(QStringLiteral("PRAGMA journal_mode = WAL")));
    ASSERT_TRUE(update.next());
    ASSERT_EQ(update.value(0).toString(), QStringLiteral("wal"));
    update.finish();
    ASSERT_TRUE(update.exec(QStringLiteral("PRAGMA wal_autocheckpoint = 0")));
    update.finish();
    ASSERT_TRUE(update.exec(QStringLiteral("UPDATE saves SET title = 'In WAL'")));
    ASSERT_GT(QFileInfo(path + QStringLiteral("-wal")).size(), 0);

    // Keep the writer open so SQLite cannot checkpoint the last connection.
    SaveStorage storage(path);
    QString error;
    ASSERT_TRUE(storage.initialize(&error)) << error.toStdString();
    ASSERT_TRUE(prior.open(QIODevice::ReadOnly));
    EXPECT_EQ(prior.readAll(), QByteArray("previous"));

    QSqlDatabase reader =
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), reader_name);
    reader.setDatabaseName(backup + QStringLiteral("-2"));
    reader.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
    ASSERT_TRUE(reader.open()) << reader.lastError().text().toStdString();
    QSqlQuery check(reader);
    ASSERT_TRUE(check.exec(QStringLiteral("PRAGMA user_version")));
    ASSERT_TRUE(check.next());
    EXPECT_EQ(check.value(0).toInt(), 2);
    ASSERT_TRUE(check.exec(QStringLiteral("SELECT title FROM saves")));
    ASSERT_TRUE(check.next());
    EXPECT_EQ(check.value(0).toString(), QStringLiteral("In WAL"));
  }
  QSqlDatabase::removeDatabase(reader_name);
  QSqlDatabase::removeDatabase(writer_name);
}

TEST(SaveStorageSafetyTest, FailedMigrationLeavesTheOriginalDatabaseReadyToRetry) {
  QTemporaryDir const dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("saves.sqlite"));
  write_legacy_v2_database(path);

  const QString connection = QStringLiteral("migration_failure");
  {
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
    db.setDatabaseName(path);
    ASSERT_TRUE(db.open());
    QSqlQuery query(db);
    ASSERT_TRUE(query.exec(QStringLiteral(
        "CREATE TRIGGER fail_upgrade BEFORE UPDATE ON campaign_missions "
        "BEGIN SELECT RAISE(ABORT, 'upgrade failed'); END")));

    SaveStorage storage(path);
    QString error;
    EXPECT_FALSE(storage.initialize(&error));
    EXPECT_FALSE(error.isEmpty());
    EXPECT_TRUE(storage.quarantined_path().isEmpty());
    EXPECT_TRUE(quarantined_siblings(path).isEmpty());

    ASSERT_TRUE(query.exec(QStringLiteral("PRAGMA user_version")));
    ASSERT_TRUE(query.next());
    EXPECT_EQ(query.value(0).toInt(), 2);
    query.finish();
    ASSERT_TRUE(query.exec(QStringLiteral("DROP TRIGGER fail_upgrade")));
    ASSERT_TRUE(storage.initialize(&error)) << error.toStdString();
    EXPECT_TRUE(storage.slot_exists("old_campaign_save"));
  }
  QSqlDatabase::removeDatabase(connection);
}

TEST(SaveStorageSafetyTest, UpgradingFromTheOldSchemaKeepsSavesAndCampaignProgress) {
  QTemporaryDir const temp_dir;
  ASSERT_TRUE(temp_dir.isValid());
  const QString database_path = temp_dir.filePath(QStringLiteral("saves.sqlite"));
  write_legacy_v2_database(database_path);

  SaveStorage storage(database_path);
  QString error;
  ASSERT_TRUE(storage.initialize(&error)) << error.toStdString();

  EXPECT_TRUE(storage.quarantined_path().isEmpty())
      << "a database we can upgrade must not be moved aside";
  EXPECT_TRUE(storage.slot_exists("old_campaign_save"))
      << "the upgrade dropped the player's save";

  const QVariantList missions =
      storage.get_campaign_mission_progress(QStringLiteral("second_punic_war"), &error);
  ASSERT_EQ(missions.size(), 2) << "the upgrade dropped campaign progress";
  EXPECT_TRUE(missions.at(0).toMap()[QStringLiteral("completed")].toBool());

  const QString campaign = QStringLiteral("second_punic_war");
  const auto initial = storage.load_campaign_training(campaign, &error);
  ASSERT_TRUE(initial.has_value()) << error.toStdString();
  EXPECT_EQ(initial->experience, 0);
  EXPECT_EQ(initial->learned_mask, 0);
  ASSERT_TRUE(storage.bank_campaign_weapons(campaign, {}, {}, &error, {}, {40, 1}))
      << error.toStdString();
  const auto trained =
      SaveStorage(database_path).load_campaign_training(campaign, &error);
  ASSERT_TRUE(trained.has_value()) << error.toStdString();
  EXPECT_EQ(trained->experience, 40);
  EXPECT_EQ(trained->learned_mask, 1);

  const QVariantList listing = storage.list_slots(&error);
  ASSERT_EQ(listing.size(), 1);
  EXPECT_EQ(listing.at(0).toMap()[QStringLiteral("snapshot_version")].toInt(), 2)
      << "a row carried over from schema 2 was written by snapshot 2";
}

TEST_F(SaveStorageTest, ASaveFromAnotherSnapshotVersionIsRefusedButKept) {
  QString error;
  ASSERT_TRUE(storage->write_slot(make_record("mine", "This Build"), &error));
  ASSERT_TRUE(storage->write_slot(make_record("theirs", "Another Build"), &error));

  QSqlQuery bump(database());
  ASSERT_TRUE(bump.exec(QStringLiteral("UPDATE saves SET snapshot_version = %1 "
                                       "WHERE slot_name = 'theirs'")
                            .arg(Save::k_snapshot_version + 7)))
      << bump.lastError().text().toStdString();

  Save::Record loaded;
  EXPECT_FALSE(storage->read_slot("theirs", loaded, &error));
  EXPECT_TRUE(error.contains("different version")) << error.toStdString();

  EXPECT_TRUE(storage->slot_exists("theirs")) << "the refused save was deleted";
  EXPECT_TRUE(storage->read_slot("mine", loaded, &error)) << error.toStdString();

  const QVariantList listing = storage->list_slots(&error);
  ASSERT_EQ(listing.size(), 2);
  for (const QVariant& entry : listing) {
    const QVariantMap slot = entry.toMap();
    EXPECT_EQ(slot[QStringLiteral("loadable")].toBool(),
              slot[QStringLiteral("slot_name")].toString() == QStringLiteral("mine"))
        << "the listing must say which rows this build can open";
  }
}

TEST(SaveStorageSafetyTest, ADatabaseFromANewerBuildIsMovedAsideNotDeleted) {
  QTemporaryDir const temp_dir;
  ASSERT_TRUE(temp_dir.isValid());
  const QString database_path = temp_dir.filePath(QStringLiteral("saves.sqlite"));

  {
    SaveStorage storage(database_path);
    QString error;
    ASSERT_TRUE(storage.initialize(&error)) << error.toStdString();
    ASSERT_TRUE(storage.write_slot(make_record("from_the_future", "Later"), &error));
  }
  {
    QSqlDatabase future = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"),
                                                    QStringLiteral("future_fixture"));
    future.setDatabaseName(database_path);
    ASSERT_TRUE(future.open());
    QSqlQuery query(future);
    ASSERT_TRUE(query.exec(QStringLiteral("PRAGMA user_version = %1")
                               .arg(Save::k_database_schema_version + 5)));
    future.close();
  }
  QSqlDatabase::removeDatabase(QStringLiteral("future_fixture"));

  SaveStorage storage(database_path);
  QString error;
  ASSERT_TRUE(storage.initialize(&error)) << error.toStdString();

  EXPECT_FALSE(storage.quarantined_path().isEmpty())
      << "the newer database should have been moved aside";
  EXPECT_TRUE(QFile::exists(storage.quarantined_path()))
      << "the player's file was deleted instead of preserved";
  EXPECT_FALSE(quarantined_siblings(database_path).isEmpty());
  EXPECT_TRUE(storage.list_slots(&error).isEmpty());
  EXPECT_TRUE(storage.write_slot(make_record("fresh_start", "Fresh"), &error))
      << error.toStdString();
}

TEST(SaveStorageSafetyTest, AnUnreadableFileIsMovedAsideAndReplaced) {
  QTemporaryDir const temp_dir;
  ASSERT_TRUE(temp_dir.isValid());
  const QString database_path = temp_dir.filePath(QStringLiteral("saves.sqlite"));

  {
    QFile rubbish(database_path);
    ASSERT_TRUE(rubbish.open(QIODevice::WriteOnly));
    rubbish.write(QByteArray(8192, '\x7f'));
    rubbish.close();
  }

  SaveStorage storage(database_path);
  QString error;
  ASSERT_TRUE(storage.initialize(&error)) << error.toStdString();
  EXPECT_TRUE(storage.health_error().isEmpty());
  EXPECT_FALSE(storage.quarantined_path().isEmpty());
  EXPECT_TRUE(QFile::exists(storage.quarantined_path()));
  EXPECT_TRUE(storage.write_slot(make_record("after_repair", "Repaired"), &error))
      << error.toStdString();
  EXPECT_TRUE(storage.verify_slot("after_repair", &error)) << error.toStdString();
}

TEST_F(SaveStorageTest, AManualSaveCannotTakeASlotNameTheGameRotates) {
  QString error;
  EXPECT_FALSE(storage->write_slot(make_record("quicksave", "Mine"), &error));
  EXPECT_TRUE(error.contains("reserved")) << error.toStdString();
  EXPECT_FALSE(storage->write_slot(make_record("autosave_3", "Mine"), &error));
  EXPECT_TRUE(error.contains("reserved")) << error.toStdString();

  Save::Record autosave = make_record("autosave_3", "Rotation");
  autosave.kind = Save::SlotKind::Autosave;
  EXPECT_TRUE(storage->write_slot(autosave, &error)) << error.toStdString();
}

TEST_F(SaveStorageTest, TheRotationRefusesToOverwriteASaveOfADifferentKind) {
  QString error;
  Save::Record manual = make_record("autosave_1", "Hand Written");
  manual.kind = Save::SlotKind::Quicksave;
  ASSERT_TRUE(storage->write_slot(manual, &error)) << error.toStdString();

  Save::Record autosave = make_record("autosave_1", "Rotation");
  autosave.kind = Save::SlotKind::Autosave;
  EXPECT_FALSE(storage->write_slot(autosave, &error));
  EXPECT_TRUE(error.contains("Delete it from the Load menu")) << error.toStdString();

  Save::Record kept;
  ASSERT_TRUE(storage->read_slot("autosave_1", kept, &error));
  EXPECT_EQ(kept.title, QString("Hand Written"));
}

TEST_F(SaveStorageTest, VerifyRejectsAPayloadThatIsNotAWorld) {
  QString error;
  ASSERT_TRUE(storage->write_slot(
      make_record("not_a_world", "Nonsense", QByteArray("not json at all")), &error));
  EXPECT_FALSE(storage->verify_slot("not_a_world", &error));
  EXPECT_TRUE(error.contains("readable world")) << error.toStdString();

  ASSERT_TRUE(storage->write_slot(
      make_record("no_units", "Empty", QByteArray("{\"players\":[]}")), &error));
  EXPECT_FALSE(storage->verify_slot("no_units", &error));
  EXPECT_TRUE(error.contains("units")) << error.toStdString();

  ASSERT_TRUE(storage->write_slot(make_record("good", "Good"), &error));
  EXPECT_TRUE(storage->verify_slot("good", &error)) << error.toStdString();
}

TEST_F(SaveStorageTest, PruningRemovedMissionsNeverDropsAFinishedOne) {
  QString error;
  Game::Campaign::CampaignDefinition campaign;
  campaign.id = QStringLiteral("punic");
  campaign.missions.push_back(
      {.mission_id = QStringLiteral("rhone"), .order_index = 0});
  campaign.missions.push_back({.mission_id = QStringLiteral("alps"), .order_index = 1});
  ASSERT_TRUE(storage->ensure_campaign_missions_in_db(campaign, &error))
      << error.toStdString();

  ASSERT_TRUE(
      storage->complete_campaign_mission(campaign.id, QStringLiteral("rhone"), &error)
          .has_value())
      << error.toStdString();

  Game::Campaign::CampaignDefinition broken;
  broken.id = campaign.id;
  ASSERT_TRUE(storage->ensure_campaign_missions_in_db(broken, &error))
      << error.toStdString();

  const QVariantList rows = storage->get_campaign_mission_progress(campaign.id);
  bool kept_the_win = false;
  for (const QVariant& entry : rows) {
    const QVariantMap row = entry.toMap();
    if (row.value(QStringLiteral("mission_id")).toString() == QStringLiteral("rhone")) {
      kept_the_win = row.value(QStringLiteral("completed")).toBool();
    }
    EXPECT_NE(row.value(QStringLiteral("mission_id")).toString(),
              QStringLiteral("alps"))
        << "an unfinished mission the definition dropped should still be pruned";
  }
  EXPECT_TRUE(kept_the_win)
      << "a finished mission was erased because the definition stopped listing it";
}

TEST(SaveStorageSafetyTest, UpgradingKeepsAWinsDifficultyAndNeverInventsOne) {
  QTemporaryDir const temp_dir;
  ASSERT_TRUE(temp_dir.isValid());
  const QString database_path = temp_dir.filePath(QStringLiteral("saves.sqlite"));
  write_legacy_v2_database(database_path);

  {
    const QString connection = QStringLiteral("legacy_results_fixture");
    {
      QSqlDatabase legacy =
          QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
      legacy.setDatabaseName(database_path);
      ASSERT_TRUE(legacy.open());
      QSqlQuery query(legacy);
      ASSERT_TRUE(query.exec(QStringLiteral(
          "INSERT INTO campaign_missions VALUES ('second_punic_war', 'no_record', 2, "
          "1, 1, '2026-01-01T00:00:00.000Z')")))
          << query.lastError().text().toStdString();
      ASSERT_TRUE(query.exec(QStringLiteral(
          "INSERT INTO mission_results VALUES ('ticinus', 'campaign', "
          "'second_punic_war', 1, 0.0, 'hard', 'victory', '2026-01-01T00:00:00.000Z', "
          "'2026-01-01T00:00:00.000Z', '2026-01-01T00:00:00.000Z')")))
          << query.lastError().text().toStdString();
      legacy.close();
    }
    QSqlDatabase::removeDatabase(connection);
  }

  SaveStorage storage(database_path);
  QString error;
  ASSERT_TRUE(storage.initialize(&error)) << error.toStdString();
  EXPECT_TRUE(storage.quarantined_path().isEmpty());

  const auto rank_of = [&](const QString& mission_id) {
    for (const QVariant& row : storage.get_campaign_mission_progress(
             QStringLiteral("second_punic_war"), &error)) {
      if (row.toMap()[QStringLiteral("mission_id")].toString() == mission_id) {
        return row.toMap()[QStringLiteral("best_difficulty_rank")].toInt();
      }
    }
    return -99;
  };
  EXPECT_EQ(rank_of(QStringLiteral("ticinus")), 2)
      << "the difficulty a win was recorded on is carried forward";
  EXPECT_EQ(rank_of(QStringLiteral("no_record")), -1)
      << "a win with nothing recorded must stay unknown, not become Normal";
  EXPECT_EQ(rank_of(QStringLiteral("cannae")), -1)
      << "a mission that was never won has no difficulty";
}

TEST_F(SaveStorageTest, VictoryBanksOneTrainingProfileWithoutCombiningBranches) {
  const QString campaign = QStringLiteral("second_punic_war");
  QString error;
  const auto bank = [&](int experience, int learned_mask) {
    return storage->bank_campaign_weapons(
        campaign, {}, {}, &error, {}, {experience, learned_mask});
  };
  ASSERT_TRUE(bank(40, 1)) << error.toStdString();
  ASSERT_TRUE(bank(100, 2)) << error.toStdString();
  ASSERT_TRUE(bank(100, 3)) << error.toStdString();
  ASSERT_TRUE(bank(100, 9)) << error.toStdString();
  ASSERT_TRUE(bank(40, 4)) << error.toStdString();
  const auto kept = storage->load_campaign_training(campaign, &error);
  ASSERT_TRUE(kept.has_value()) << error.toStdString();
  EXPECT_EQ(kept->experience, 100);
  EXPECT_EQ(kept->learned_mask, 3);
  const auto other = storage->load_campaign_training(QStringLiteral("other"), &error);
  ASSERT_TRUE(other.has_value()) << error.toStdString();
  EXPECT_EQ(other->experience, 0);
  EXPECT_EQ(other->learned_mask, 0);
}

TEST_F(SaveStorageTest, AWeaponThrownAwayLeavesTheCampaignArmoury) {
  const QString campaign = QStringLiteral("second_punic_war");
  const std::vector<CampaignWeapon> won{
      {.key = "m1/bow", .item = "punic_horn_bow", .mission_id = "m1"},
      {.key = "m1/spear", .item = "hasta", .mission_id = "m1"}};
  QString error;
  ASSERT_TRUE(storage->bank_campaign_weapons(campaign, won, {}, &error))
      << error.toStdString();

  ASSERT_TRUE(storage->bank_campaign_weapons(
      campaign, {}, {}, &error, QStringList{QStringLiteral("m1/bow")}))
      << error.toStdString();

  const auto kept = storage->load_campaign_armoury(campaign, &error);
  ASSERT_EQ(kept.size(), 1U);
  EXPECT_EQ(kept.front().key, QString("m1/spear"));
}
