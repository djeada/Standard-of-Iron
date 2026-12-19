#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include "game/map/map_loader.h"
#include "game/map/player_maps.h"
#include "tools/map_editor/document_files.h"
#include "tools/map_editor/map_data.h"
#include "tools/map_editor/player_export.h"

namespace {

using namespace MapEditor;

void seat(MapData& data, int id) {
  TroopSpawnElement spawn;
  spawn.type = QStringLiteral("spearman");
  spawn.player_id = id;
  spawn.x = static_cast<float>(id * 25);
  spawn.z = 45;
  data.add_troop_spawn(spawn);
}

TEST(PlayerExport, DraftAndPlayableMapRoundTripIndependently) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString draft = dir.filePath(QStringLiteral("draft.json"));
  const QString folder = dir.filePath(QStringLiteral("maps"));
  const QString name = QStringLiteral("The Rhône");
  MapData map;
  map.set_name(QStringLiteral("Draft"));
  seat(map, 1);
  ASSERT_TRUE(map.save_to_json(draft));
  seat(map, 2);
  const auto before = map.to_json_bytes();
  QString error;
  ASSERT_TRUE(PlayerExport::write(map, name, folder, false, error))
      << error.toStdString();
  EXPECT_TRUE(map.is_modified());
  EXPECT_EQ(map.to_json_bytes(), before);
  MapData reopened;
  ASSERT_TRUE(reopened.load_from_json(draft));
  EXPECT_EQ(reopened.troop_spawns().size(), 1);
  const auto path = PlayerExport::destination(folder, name);
  ASSERT_TRUE(reopened.load_from_json(path));
  EXPECT_EQ(reopened.name(), name);
  EXPECT_EQ(reopened.troop_spawns().size(), 2);
  EXPECT_EQ(reopened.extra_root_field(QStringLiteral("player_map_version")).toInt(), 1);
  Game::Map::MapDefinition game_map;
  ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(path, game_map, &error))
      << error.toStdString();
}

TEST(PlayerExport, StartingBasesMustAccommodateTheSkirmishRoster) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  MapData map;
  seat(map, 1);
  seat(map, 2);
  StructureElement base;
  base.type = QStringLiteral("barracks");
  base.x = 25;
  base.z = 25;
  base.player_id = 1;
  map.add_structure(base);
  QString error;
  const QString name = QStringLiteral("Bases");
  EXPECT_FALSE(PlayerExport::write(map, name, dir.path(), false, error));
  EXPECT_TRUE(error.contains(QStringLiteral("barracks"))) << error.toStdString();
  base.x = 50;
  base.player_id = 2;
  map.add_structure(base);
  EXPECT_TRUE(PlayerExport::write(map, name, dir.path(), false, error))
      << error.toStdString();
}

TEST(PlayerExport, InvalidOrUnconfirmedReplacementsLeavePlayableCopyIntact) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  MapData map;
  seat(map, 1);
  QString error;
  const QString name = QStringLiteral("Crossing");
  EXPECT_FALSE(PlayerExport::write(map, name, dir.path(), false, error));
  EXPECT_FALSE(error.isEmpty());
  seat(map, 2);
  ASSERT_TRUE(PlayerExport::write(map, name, dir.path(), false, error))
      << error.toStdString();
  seat(map, 3);
  EXPECT_FALSE(PlayerExport::write(map, name, dir.path(), false, error));
  MapData reopened;
  const auto path = PlayerExport::destination(dir.path(), name);
  ASSERT_TRUE(reopened.load_from_json(path));
  EXPECT_EQ(reopened.troop_spawns().size(), 2);
  ASSERT_TRUE(PlayerExport::write(map, name, dir.path(), true, error));
  map.set_grid({.width = 15, .height = 15, .tile_size = 1.0F});
  EXPECT_FALSE(PlayerExport::write(map, name, dir.path(), true, error));
  ASSERT_TRUE(reopened.load_from_json(path));
  EXPECT_EQ(reopened.troop_spawns().size(), 3);
}

TEST(PlayerExport, NoTraversalSymlinkOrFutureFormatWrites) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  EXPECT_TRUE(
      PlayerExport::destination(dir.path(), QStringLiteral("../escape")).isEmpty());
  EXPECT_TRUE(
      PlayerExport::destination(dir.path(), QStringLiteral("C:\\bad")).isEmpty());
  const QString name = QStringLiteral("Future");
  const auto path = PlayerExport::destination(dir.path(), name);
  QFile future(path);
  ASSERT_TRUE(future.open(QIODevice::WriteOnly));
  future.write(R"({"player_map_version":2})");
  future.close();
  QString error;
  EXPECT_FALSE(EditorFiles::document_kind(path, error).has_value());
  EXPECT_TRUE(error.contains(QStringLiteral("version")));
  EXPECT_TRUE(
      EditorFiles::protected_target(QDir(QCoreApplication::applicationDirPath())
                                        .filePath(QStringLiteral("assets/map.json"))));
#ifndef Q_OS_WIN
  const auto linked = PlayerExport::destination(dir.path(), QStringLiteral("Linked"));
  ASSERT_TRUE(QFile::link(path, linked));
  EXPECT_TRUE(EditorFiles::protected_target(linked));
  MapData map;
  seat(map, 1);
  seat(map, 2);
  EXPECT_FALSE(
      PlayerExport::write(map, QStringLiteral("Linked"), dir.path(), true, error));
  EXPECT_FALSE(EditorFiles::document_kind(path, error).has_value());
#endif
}

} // namespace
