#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMatrix4x4>
#include <QTemporaryDir>

#include <array>
#include <gtest/gtest.h>
#include <sstream>

#include "animation/bpat/bpat_writer.h"
#include "game/map/mission_loader.h"
#include "game/mods/mod_registry.h"

namespace {

using Game::Mods::registry;

class ModRegistryTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(dir.isValid());
    ASSERT_TRUE(registry().initialize(dir.path()));
  }

  void TearDown() override { EXPECT_TRUE(registry().initialize({})); }

  auto write_bytes(const QString& path, const QByteArray& bytes) const -> bool {
    QFile file(dir.filePath(path));
    return QDir().mkpath(QFileInfo(file).absolutePath()) &&
           file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
  }

  auto put(const QString& path, const QJsonObject& data) const -> bool {
    return write_bytes(path, QJsonDocument(data).toJson());
  }

  auto pack(const QString& id,
            const QJsonObject& extra = {},
            const QString& folder = {}) const -> bool {
    QJsonObject spec{{"id", id},
                     {"version", "1.0.0"},
                     {"schema", 1},
                     {"engine", "0.4"},
                     {"name", id}};
    for (auto it = extra.begin(); it != extra.end(); ++it) {
      spec.insert(it.key(), it.value());
    }
    return put((folder.isEmpty() ? id : folder) + "/manifest.json", spec);
  }

  QTemporaryDir dir;
};

TEST_F(ModRegistryTest,
       ResolvesDependenciesThenOptionalOrderAndKeepsSettingsOnFailure) {
  ASSERT_TRUE(pack("addon", {{"dependencies", QJsonArray{"tools"}}}));
  ASSERT_TRUE(pack("tools", {{"load_after", QJsonArray{"zeta", "absent"}}}));
  ASSERT_TRUE(pack("zeta"));
  EXPECT_FALSE(registry().set_enabled("addon", true));
  EXPECT_TRUE(registry().error().contains("requires tools"));
  EXPECT_FALSE(QFileInfo::exists(dir.filePath("enabled.json")));
  ASSERT_TRUE(registry().set_enabled("tools", true));
  ASSERT_TRUE(registry().set_enabled("addon", true));
  ASSERT_TRUE(registry().set_enabled("zeta", true));
  EXPECT_TRUE(registry().active_ids().isEmpty());
  ASSERT_TRUE(registry().initialize(dir.path()));
  EXPECT_EQ(registry().active_ids(), (QStringList{"zeta", "tools", "addon"}));
  const auto profile = registry().profile_id();
  EXPECT_FALSE(profile.isEmpty());
  EXPECT_FALSE(registry().set_enabled("tools", false));
  for (const auto& entry : registry().packages()) {
    EXPECT_TRUE(entry.enabled);
    EXPECT_TRUE(entry.active);
  }
  ASSERT_TRUE(registry().initialize(dir.path()));
  EXPECT_EQ(registry().profile_id(), profile);
  ASSERT_TRUE(registry().reset());
  EXPECT_TRUE(registry().has_active_mods());
  ASSERT_TRUE(registry().initialize(dir.path()));
  EXPECT_FALSE(registry().has_active_mods());
  EXPECT_TRUE(registry().profile_id().isEmpty());
}

TEST_F(ModRegistryTest, RejectsIncompatibleAndConflictingPacksOnlyWhenSelected) {
  ASSERT_TRUE(pack("old", {{"engine", "0.1"}}));
  ASSERT_TRUE(pack("future", {{"schema", 2}}));
  ASSERT_TRUE(pack("clash", {}, "original"));
  ASSERT_TRUE(pack("clash", {}, "another"));
  ASSERT_TRUE(registry().initialize(dir.path()));
  EXPECT_FALSE(registry().set_enabled("old", true));
  EXPECT_TRUE(registry().error().contains("engine 0.4"));
  EXPECT_TRUE(registry().error().contains("targets 0.1"));
  EXPECT_FALSE(registry().set_enabled("future", true));
  EXPECT_TRUE(registry().error().contains("schema 1"));
  EXPECT_TRUE(registry().error().contains("targets 2"));
  EXPECT_FALSE(registry().set_enabled("clash", true));
  EXPECT_TRUE(registry().error().contains("Duplicate package ID clash"));
  EXPECT_TRUE(registry().error().contains("another and original"));
  ASSERT_TRUE(pack("a", {{"load_after", QJsonArray{"b"}}}));
  ASSERT_TRUE(pack("b", {{"dependencies", QJsonArray{"a"}}}));
  ASSERT_TRUE(registry().set_enabled("a", true));
  EXPECT_FALSE(registry().set_enabled("b", true));
  EXPECT_EQ(registry().error(), QStringLiteral("Circular mod order: a, b"));
}

TEST_F(ModRegistryTest, PointsToBrokenJsonInEachPackageFile) {
  const QByteArray bad = "{\n  \"Hügel\": !}";
  ASSERT_TRUE(write_bytes("hills/manifest.json", bad));
  EXPECT_FALSE(registry().initialize(dir.path(), true));
  EXPECT_TRUE(registry().error().contains("manifest.json (line 2, column 12)"))
      << registry().error().toStdString();

  ASSERT_TRUE(write_bytes("hills/content.json", bad));
  for (const auto& field : {"missions", "maps", "battlefields", "translations"}) {
    QJsonObject spec;
    if (QString::fromLatin1(field) == "translations") {
      spec[field] = QJsonObject{{"de", "content.json"}};
    } else {
      spec[field] = QJsonArray{"content.json"};
    }
    ASSERT_TRUE(pack("hills", spec));
    EXPECT_FALSE(registry().initialize(dir.path(), true));
    EXPECT_TRUE(registry().error().contains("content.json (line 2, column 12)"))
        << field << " " << registry().error().toStdString();
  }
}

TEST_F(ModRegistryTest, ExplainsInvalidDefinitionFieldsAndStatRanges) {
  QJsonObject troop{{"id", "hills.guard"}, {"name", "Guard"}, {"base", "spearman"}};
  troop["heath"] = 100;
  ASSERT_TRUE(pack("hills", {{"troops", QJsonArray{troop}}}));
  EXPECT_FALSE(registry().initialize(dir.path(), true));
  EXPECT_TRUE(registry().error().contains("hills.guard"));
  EXPECT_TRUE(registry().error().contains("Unknown troop field heath"));
  troop.remove("heath");
  troop["health"] = 12.5;
  ASSERT_TRUE(pack("hills", {{"troops", QJsonArray{troop}}}));
  EXPECT_FALSE(registry().initialize(dir.path(), true));
  EXPECT_TRUE(
      registry().error().contains("health must be an integer from 1 to 1000000"));
  troop["health"] = 100;
  QJsonObject nation{{"id", "hills.watch"},
                     {"name", "Watch"},
                     {"base", "roman_republic"},
                     {"troops", QJsonObject{{"archer", "hills.guard"}}}};
  ASSERT_TRUE(
      pack("hills", {{"troops", QJsonArray{troop}}, {"nations", QJsonArray{nation}}}));
  EXPECT_FALSE(registry().initialize(dir.path(), true));
  EXPECT_TRUE(registry().error().contains("hills.guard must use base archer"));
  nation["troops"] = QJsonObject{{"spearman", "hills.guard"}};
  nation["tropos"] = QJsonObject{};
  ASSERT_TRUE(
      pack("hills", {{"troops", QJsonArray{troop}}, {"nations", QJsonArray{nation}}}));
  EXPECT_FALSE(registry().initialize(dir.path(), true));
  EXPECT_TRUE(registry().error().contains("Unknown nation field tropos"));
}

TEST_F(ModRegistryTest, InvalidSelectionFallsBackToBaseWithoutPartialContent) {
  const QJsonObject troop{
      {"id", "first.guard"}, {"base", "spearman"}, {"name", "Guard"}};
  ASSERT_TRUE(pack("first", {{"troops", QJsonArray{troop}}}));
  ASSERT_TRUE(pack("second", {{"maps", QJsonArray{"../outside.json"}}}));
  ASSERT_TRUE(put("enabled.json", {{"enabled", QJsonArray{"first", "second"}}}));
  EXPECT_FALSE(registry().initialize(dir.path()));
  EXPECT_FALSE(registry().has_active_mods());
  EXPECT_TRUE(registry().troop("first.guard").isEmpty());
  EXPECT_TRUE(registry().profile_id().isEmpty());
  ASSERT_TRUE(pack("first", {{"troops", QJsonArray{troop, troop}}}));
  EXPECT_FALSE(registry().initialize(dir.path()));
  EXPECT_TRUE(registry().error().contains("duplicate troops"));
  ASSERT_TRUE(put("enabled.json", {{"bad", 1}}));
  EXPECT_FALSE(registry().initialize(dir.path()));
  EXPECT_TRUE(registry().reset());
  EXPECT_TRUE(registry().initialize(dir.path()));
}

TEST_F(ModRegistryTest, ReloadsOnlyValidTranslationsAndRejectsConflictingOverrides) {
  const QJsonObject entries{{"translations", QJsonObject{{"de", "text.json"}}}};
  ASSERT_TRUE(pack("hills", entries));
  ASSERT_TRUE(put("hills/text.json", {{"Hill", "Hügel"}}));
  ASSERT_TRUE(registry().set_enabled("hills", true));
  ASSERT_TRUE(registry().initialize(dir.path()));
  const auto profile = registry().profile_id();
  EXPECT_EQ(registry().translate("de", "Hill"), QStringLiteral("Hügel"));
  ASSERT_TRUE(put("hills/text.json", {{"Hill", "Berg"}}));
  ASSERT_TRUE(registry().reload_translations());
  EXPECT_TRUE(registry().packages().front().enabled);
  EXPECT_TRUE(registry().packages().front().active);
  EXPECT_EQ(registry().translate("de", "Hill"), QStringLiteral("Berg"));
  ASSERT_TRUE(pack("extra", entries));
  ASSERT_TRUE(put("extra/text.json", {{"Hill", "Anhöhe"}}));
  EXPECT_FALSE(registry().set_enabled("extra", true));
  EXPECT_TRUE(registry().error().contains("duplicate de translation"));
  auto changed = entries;
  changed["version"] = "1.0.1";
  ASSERT_TRUE(pack("hills", changed));
  ASSERT_TRUE(put("hills/text.json", {{"Hill", "Höhe"}}));
  registry().refresh();
  EXPECT_FALSE(registry().reload_translations());
  EXPECT_EQ(registry().translate("de", "Hill"), QStringLiteral("Berg"));
  ASSERT_TRUE(registry().initialize(dir.path()));
  EXPECT_NE(registry().profile_id(), profile);
}

TEST_F(ModRegistryTest, RequiresDeclaredOwnershipAndRejectsDirectoryEscapes) {
  const QJsonObject troop{{"id", "levy.pike"}, {"name", "Pike"}, {"base", "spearman"}};
  ASSERT_TRUE(pack("levy", {{"troops", QJsonArray{troop}}}));
  const QJsonObject nation{{"id", "ward.watch"},
                           {"name", "Ward"},
                           {"base", "roman_republic"},
                           {"troops", QJsonObject{{"spearman", "levy.pike"}}}};
  QJsonObject spec{{"nations", QJsonArray{nation}}};
  ASSERT_TRUE(pack("ward", spec));
  EXPECT_FALSE(registry().initialize(dir.path(), true));
  spec["dependencies"] = QJsonArray{"levy"};
  ASSERT_TRUE(pack("ward", spec));
  ASSERT_TRUE(registry().initialize(dir.path(), true))
      << registry().error().toStdString();
  ASSERT_TRUE(put("levy/text.json", {{"Guard", "Wache"}}));
  spec["translations"] = QJsonObject{{"de", "../levy/text.json"}};
  ASSERT_TRUE(pack("ward", spec));
  EXPECT_FALSE(registry().initialize(dir.path(), true));
  EXPECT_TRUE(registry().error().contains("translations"));
}

TEST_F(ModRegistryTest, ChecksTrackNamesAnimationSpeciesAndOverrideConflicts) {
  namespace Bpat = Render::Creature::Bpat;
  const QJsonObject tracks{{"voice.roman.archer", "voice.wav"}};
  QJsonObject spec{{"audio", tracks},
                   {"animations", QJsonObject{{"horse.bpat", "pose.bpat"}}}};
  ASSERT_TRUE(pack("river", spec));
  // One silent mono PCM sample.
  const auto wav = QByteArray::fromHex("524946462600000057415645666d7420100000000100010"
                                       "0401f0000803e00000200100064617461020000000000");
  QFile voice(dir.filePath("river/voice.wav"));
  ASSERT_TRUE(voice.open(QIODevice::WriteOnly));
  ASSERT_EQ(voice.write(wav), wav.size());
  voice.close();
  Bpat::BpatWriter writer(Bpat::k_species_horse, 1U);
  writer.add_clip({.name = "idle", .frame_count = 1U});
  const std::array<QMatrix4x4, 1> frame{};
  writer.append_clip_palettes(frame);
  std::ostringstream stream;
  ASSERT_TRUE(writer.write(stream));
  QFile pose(dir.filePath("river/pose.bpat"));
  ASSERT_TRUE(pose.open(QIODevice::WriteOnly));
  const auto data = QByteArray::fromStdString(stream.str());
  ASSERT_EQ(pose.write(data), data.size());
  pose.close();
  ASSERT_TRUE(registry().initialize(dir.path(), true))
      << registry().error().toStdString();
  EXPECT_EQ(registry().audio_path("voice.roman.archer"),
            QFileInfo(voice).canonicalFilePath());
  EXPECT_EQ(registry().animations().value("horse.bpat"),
            QFileInfo(pose).canonicalFilePath());
  ASSERT_TRUE(pack("ford", {{"audio", tracks}}));
  ASSERT_TRUE(voice.copy(dir.filePath("ford/voice.wav")));
  EXPECT_FALSE(registry().initialize(dir.path(), true));
  EXPECT_TRUE(registry().error().contains("duplicate audio track"));
  ASSERT_TRUE(pack("ford"));
  spec["animations"] = QJsonObject{{"sheep.bpat", "pose.bpat"}};
  ASSERT_TRUE(pack("river", spec));
  EXPECT_FALSE(registry().initialize(dir.path(), true));
  EXPECT_TRUE(registry().error().contains("species mismatch"));
  EXPECT_TRUE(registry().audio_path("voice.roman.archer").isEmpty());
}

TEST_F(ModRegistryTest, HillwatchAddsOnePlayableMissionAndTroopWithoutWritingSettings) {
  const auto root = QFileInfo(QString::fromUtf8(__FILE__))
                        .absoluteDir()
                        .absoluteFilePath("../../examples/mods");
  ASSERT_TRUE(registry().initialize(root, true)) << registry().error().toStdString();
  EXPECT_EQ(registry().troop("hillwatch.guard").value("health").toInt(), 1180);
  EXPECT_EQ(registry().translate("de", "The Last Watch"),
            QStringLiteral("Die letzte Wache"));
  ASSERT_EQ(registry().mission_paths().size(), 1);
  Game::Mission::MissionDefinition mission;
  QString error;
  ASSERT_TRUE(Game::Mission::MissionLoader::load_from_json_file(
      registry().mission_paths().front(), mission, &error))
      << error.toStdString();
  EXPECT_EQ(mission.id, QStringLiteral("hillwatch.last_watch"));
  EXPECT_EQ(mission.player_setup.nation, QStringLiteral("roman_republic"));
  ASSERT_FALSE(mission.player_setup.starting_units.empty());
  EXPECT_EQ(mission.player_setup.starting_units.front().mod_troop_id,
            QStringLiteral("hillwatch.guard"));
}

} // namespace
