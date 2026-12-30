#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <gtest/gtest.h>

#include "systems/persistence/save_format.h"

using namespace Game::Systems::Save;

namespace {

auto sample_world() -> QByteArray {
  QByteArray world;
  for (int i = 0; i < 2000; ++i) {
    world.append("{\"id\":");
    world.append(QByteArray::number(i));
    world.append(R"(,"type":"archer"},)");
  }
  return world;
}

auto sample_record() -> Record {
  Record record;
  record.slot_name = QStringLiteral("shared_save");
  record.title = QStringLiteral("Shared Save");
  record.map_name = QStringLiteral("River Crossing");
  record.map_path = QStringLiteral("assets/maps/river.json");
  record.mode = QStringLiteral("campaign");
  record.campaign_id = QStringLiteral("second_punic_war");
  record.mission_id = QStringLiteral("trebia");
  record.difficulty = QStringLiteral("hard");
  record.kind = SlotKind::Manual;
  record.play_time_seconds = 1234.5;
  record.created_at = QStringLiteral("2026-07-25T10:00:00.000");
  record.updated_at = QStringLiteral("2026-07-25T10:30:00.000");
  record.metadata = QJsonObject{{"map_name", "River Crossing"}, {"local_owner_id", 1}};
  record.screenshot = QByteArray("preview-bytes");
  record.world = pack(sample_world());
  return record;
}

} // namespace

TEST(SaveFormatTest, PackShrinksRepetitiveDataAndRoundTrips) {
  const QByteArray world = sample_world();
  const Payload payload = pack(world);

  EXPECT_EQ(payload.compression, Compression::Zlib);
  EXPECT_EQ(payload.raw_size, world.size());
  EXPECT_LT(payload.blob.size(), world.size());

  QString error;
  QByteArray restored;
  ASSERT_TRUE(unpack(payload, restored, &error)) << error.toStdString();
  EXPECT_EQ(restored, world);
}

TEST(SaveFormatTest, UncompressedPayloadRoundTrips) {
  const QByteArray world("raw world state");
  const Payload payload = pack(world, Compression::None);

  EXPECT_EQ(payload.blob, world);

  QString error;
  QByteArray restored;
  ASSERT_TRUE(unpack(payload, restored, &error)) << error.toStdString();
  EXPECT_EQ(restored, world);
}

TEST(SaveFormatTest, TruncatedBlobIsRejectedBeforeDecompression) {
  Payload payload = pack(sample_world());
  payload.blob.truncate(payload.blob.size() / 2);

  QString error;
  EXPECT_FALSE(verify_blob(payload, &error));
  EXPECT_TRUE(error.contains("corrupted")) << error.toStdString();

  QByteArray restored;
  EXPECT_FALSE(unpack(payload, restored, &error));
  EXPECT_TRUE(restored.isEmpty());
}

TEST(SaveFormatTest, FlippedByteIsRejected) {
  Payload payload = pack(sample_world());
  payload.blob[payload.blob.size() / 2] =
      static_cast<char>(payload.blob.at(payload.blob.size() / 2) ^ 0xFF);

  QString error;
  QByteArray restored;
  EXPECT_FALSE(unpack(payload, restored, &error));
  EXPECT_TRUE(restored.isEmpty());
}

TEST(SaveFormatTest, ContentChecksumMismatchIsRejected) {
  Payload payload = pack(QByteArray("world"));
  payload.raw_checksum = checksum_of(QByteArray("a different world"));

  QString error;
  QByteArray restored;
  EXPECT_FALSE(unpack(payload, restored, &error));
  EXPECT_TRUE(error.contains("checksum")) << error.toStdString();
}

TEST(SaveFormatTest, PackageRoundTripsEveryField) {
  const Record record = sample_record();
  const QByteArray package = encode_package(record);

  Record decoded;
  QString error;
  ASSERT_TRUE(decode_package(package, decoded, &error)) << error.toStdString();

  EXPECT_EQ(decoded.slot_name, record.slot_name);
  EXPECT_EQ(decoded.title, record.title);
  EXPECT_EQ(decoded.map_name, record.map_name);
  EXPECT_EQ(decoded.map_path, record.map_path);
  EXPECT_EQ(decoded.mode, record.mode);
  EXPECT_EQ(decoded.campaign_id, record.campaign_id);
  EXPECT_EQ(decoded.mission_id, record.mission_id);
  EXPECT_EQ(decoded.difficulty, record.difficulty);
  EXPECT_EQ(decoded.kind, record.kind);
  EXPECT_DOUBLE_EQ(decoded.play_time_seconds, record.play_time_seconds);
  EXPECT_EQ(decoded.created_at, record.created_at);
  EXPECT_EQ(decoded.updated_at, record.updated_at);
  EXPECT_EQ(decoded.metadata, record.metadata);
  EXPECT_EQ(decoded.screenshot, record.screenshot);

  QByteArray world;
  ASSERT_TRUE(unpack(decoded.world, world, &error)) << error.toStdString();
  EXPECT_EQ(world, sample_world());
}

TEST(SaveFormatTest, ForeignFileIsRejected) {
  Record decoded;
  QString error;
  EXPECT_FALSE(decode_package(QByteArray("this is not a save file"), decoded, &error));
  EXPECT_FALSE(error.isEmpty());
}

TEST(SaveFormatTest, TruncatedPackageIsRejected) {
  QByteArray package = encode_package(sample_record());
  package.truncate(package.size() - 64);

  Record decoded;
  QString error;
  EXPECT_FALSE(decode_package(package, decoded, &error));
  EXPECT_FALSE(error.isEmpty());
}

TEST(SaveFormatTest, TamperedPackageBodyIsRejected) {
  QByteArray package = encode_package(sample_record());
  const int index = package.size() - 32;
  package[index] = static_cast<char>(package.at(index) ^ 0xFF);

  Record decoded;
  QString error;
  EXPECT_FALSE(decode_package(package, decoded, &error));
  EXPECT_FALSE(error.isEmpty());
}

TEST(SaveFormatTest, SlotKindNamesRoundTrip) {
  for (const SlotKind kind : {SlotKind::Manual,
                              SlotKind::Quicksave,
                              SlotKind::Autosave,
                              SlotKind::Checkpoint}) {
    SlotKind parsed{};
    ASSERT_TRUE(slot_kind_from_string(slot_kind_to_string(kind), parsed));
    EXPECT_EQ(parsed, kind);
  }

  SlotKind parsed{};
  EXPECT_FALSE(slot_kind_from_string(QStringLiteral("nonsense"), parsed));
}

TEST(SaveFormatTest, FileStemSanitizationStripsPathSeparators) {
  EXPECT_EQ(sanitize_file_stem(QStringLiteral("../../etc/passwd")),
            QString("______etc_passwd"));
  EXPECT_EQ(sanitize_file_stem(QStringLiteral("Save 2026-07-25")),
            QString("Save_2026-07-25"));
  EXPECT_EQ(sanitize_file_stem(QStringLiteral("keep_me-1")), QString("keep_me-1"));
  EXPECT_TRUE(sanitize_file_stem(QString()).isEmpty());
}

TEST(SaveFormatTest, MismatchedDecompressionHintIsRejected) {
  Payload payload = pack(QByteArray("world"));
  payload.blob[0] = 0x7f;
  payload.blob_checksum = checksum_of(payload.blob);
  QByteArray output("unchanged");
  QString error;
  EXPECT_FALSE(unpack(payload, output, &error));
  EXPECT_EQ(output, "unchanged");
}

TEST(SaveFormatTest, InvalidVersionAndFractionalSizesAreNotSilentlyCoerced) {
  auto record = sample_record();
  record.snapshot_version = 0;
  Record result;
  QString error;
  EXPECT_FALSE(decode_package(encode_package(record), result, &error));

  record.snapshot_version = k_snapshot_version;
  record.world = pack(QByteArray(1024, 'A'));
  auto damaged = encode_package(record);
  const auto size = damaged.indexOf(R"("world_raw_size":1024)");
  ASSERT_GE(size, 0);
  damaged.replace(damaged.indexOf("1024", size), 4, "1.25");
  EXPECT_FALSE(decode_package(damaged, result, &error));
}

TEST(SaveFormatTest, WorldValidationRunsBeforeRegistryOrTerrainAllocation) {
  QString error;
  for (const auto* source : {
           R"({"entities":false})",
           R"({"entities":[{"id":1,"unit":null}]})",
           R"({"entities":[{"id":1},{"id":4294967297}]})",
           R"({"entities":[{"id":4294967295}]})",
           R"({"entities":[],"nextEntityId":4294967295})",
           R"({"entities":[],"schemaVersion":999})",
           R"({"entities":[],"terrain":{"width":70000,"height":70000,"tile_size":1}})",
           R"({"entities":[],"terrain":{"width":2,"height":2,"tile_size":1}})",
       }) {
    const auto doc = QJsonDocument::fromJson(source);
    ASSERT_TRUE(doc.isObject());
    EXPECT_FALSE(validate_world(doc, {}, &error)) << source;
    EXPECT_FALSE(error.isEmpty());
  }
  const auto valid = QJsonDocument::fromJson(R"({"entities":[{"id":4294967297}]})");
  EXPECT_TRUE(validate_world(valid, {}, &error)) << error.toStdString();
}

TEST(SaveFormatTest, CaptureStampsMustMatchBothSimulationCountersWhenPresent) {
  QString error;
  const auto stamped =
      QJsonDocument::fromJson(R"({"entities":[],"captureTick":7,"captureRngDraws":3})");
  const auto legacy = QJsonDocument::fromJson(R"({"entities":[]})");
  QJsonObject runtime{{"simulation_tick", 7}, {"rng_seed", -1}, {"rng_draw_count", 3}};
  const auto check = [&](const QJsonDocument& document) {
    return validate_world(document, {{"runtime", runtime}}, &error);
  };
  EXPECT_TRUE(check(stamped)) << error.toStdString();
  EXPECT_TRUE(check(legacy));
  runtime["simulation_tick"] = 6;
  EXPECT_FALSE(check(stamped));
  runtime["simulation_tick"] = 7;
  runtime["rng_draw_count"] = 4;
  EXPECT_FALSE(check(stamped));
  runtime["rng_draw_count"] = -1;
  EXPECT_FALSE(check(legacy));
  runtime["rng_draw_count"] = 1.0e15;
  EXPECT_FALSE(check(legacy));
  runtime["rng_words"] = QJsonArray{0, 0, 0, 0};
  EXPECT_FALSE(check(legacy));
  runtime["rng_words"] = QJsonArray{1, 2, 3};
  EXPECT_FALSE(check(legacy));
  runtime["rng_words"] = QJsonArray{1, 2, 3, -4};
  EXPECT_TRUE(check(legacy)) << error.toStdString();
}
