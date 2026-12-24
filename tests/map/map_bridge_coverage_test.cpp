#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <string>

#include "game/map/map_loader.h"
#include "game/map/terrain.h"

namespace {

struct ShippedMap {
  std::string name;
  QJsonArray written_bridges;
  Game::Map::MapDefinition map;
};

auto shipped_maps_with_bridges() -> std::vector<ShippedMap> {
  const QDir folder(QStringLiteral("assets/maps"));
  std::vector<ShippedMap> shipped;
  for (const QString& file_name :
       folder.entryList({QStringLiteral("map_*.json")}, QDir::Files, QDir::Name)) {
    QFile file(folder.filePath(file_name));
    EXPECT_TRUE(file.open(QIODevice::ReadOnly)) << file_name.toStdString();
    ShippedMap entry;
    entry.name = file_name.toStdString();
    entry.written_bridges = QJsonDocument::fromJson(file.readAll())
                                .object()
                                .value(QStringLiteral("bridges"))
                                .toArray();
    if (entry.written_bridges.isEmpty()) {
      continue;
    }
    QString error;
    EXPECT_TRUE(Game::Map::MapLoader::load_from_json_file(
        folder.filePath(file_name), entry.map, &error))
        << entry.name << ": " << error.toStdString();
    shipped.push_back(std::move(entry));
  }
  EXPECT_FALSE(shipped.empty());
  return shipped;
}

auto written_in_world(const QJsonArray& point,
                      const Game::Map::MapDefinition& map) -> QVector3D {
  const auto x = static_cast<float>(point.at(0).toDouble());
  const auto z = static_cast<float>(point.at(1).toDouble());
  if (map.coordSystem == Game::Map::CoordSystem::World) {
    return {x, 0.0F, z};
  }
  return {(x - (map.grid.width * 0.5F - 0.5F)) * map.grid.tile_size,
          0.0F,
          (z - (map.grid.height * 0.5F - 0.5F)) * map.grid.tile_size};
}

auto distance_on_ground(const QVector3D& a, const QVector3D& b) -> float {
  return std::hypot(a.x() - b.x(), a.z() - b.z());
}

} // namespace

TEST(MapBridgeCoverageTest, TheGameDrawsEveryBridgeWhereItsMapWritesIt) {
  for (const auto& [name, written, map] : shipped_maps_with_bridges()) {
    Game::Map::TerrainHeightMap terrain(
        map.grid.width, map.grid.height, map.grid.tile_size);
    terrain.add_river_segments(map.rivers);
    terrain.add_bridges(map.bridges);

    const auto& drawn = terrain.get_bridges();
    ASSERT_EQ(drawn.size(), static_cast<std::size_t>(written.size())) << name;
    for (qsizetype index = 0; index < written.size(); ++index) {
      const QJsonObject bridge = written.at(index).toObject();
      const auto& deck = drawn[static_cast<std::size_t>(index)];
      const QVector3D start = written_in_world(bridge["start"].toArray(), map);
      const QVector3D end = written_in_world(bridge["end"].toArray(), map);
      EXPECT_LT(distance_on_ground(deck.start, start), 0.01F)
          << name << " bridge " << index << ": run scripts/fix-map-bridges.py";
      EXPECT_LT(distance_on_ground(deck.end, end), 0.01F)
          << name << " bridge " << index << ": run scripts/fix-map-bridges.py";
      EXPECT_GE(distance_on_ground(deck.start, deck.end), deck.width)
          << name << " bridge " << index << " is wider than long";
    }
  }
}

TEST(MapBridgeCoverageTest, EveryBridgeRunsFromDryGroundToDryGround) {
  for (const auto& [name, written, map] : shipped_maps_with_bridges()) {
    for (std::size_t index = 0; index < map.bridges.size(); ++index) {
      const auto& bridge = map.bridges[index];
      const float length = distance_on_ground(bridge.start, bridge.end);
      const float landing = Game::Map::bridge_visual_landing_run(
          std::max(bridge.width, Game::Map::k_min_bridge_width));
      const auto wet_between = [&, &shipped = map](float from, float to) {
        return Game::Map::drawn_water_level_under_bridge(
                   bridge,
                   shipped.rivers,
                   shipped.lakes,
                   Game::Map::drawn_lake_padding(shipped.grid.tile_size),
                   from,
                   to)
            .has_value();
      };
      EXPECT_FALSE(wet_between(-landing, 0.0F)) << name << " bridge " << index;
      EXPECT_FALSE(wet_between(length, length + landing))
          << name << " bridge " << index;
      EXPECT_TRUE(wet_between(0.0F, length)) << name << " bridge " << index;
    }
  }
}
