#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryFile>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>

#include "game/map/map_loader.h"
#include "game/wildlife/wildlife_config.h"

namespace {

auto load_map(const QJsonObject& root, Game::Map::MapDefinition& out) -> bool {
  QTemporaryFile temp_file;
  if (!temp_file.open()) {
    return false;
  }
  temp_file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
  temp_file.flush();
  QString error;
  bool const loaded =
      Game::Map::MapLoader::load_from_json_file(temp_file.fileName(), out, &error);
  if (!loaded) {
    ADD_FAILURE() << error.toStdString();
  }
  return loaded;
}

auto base_root() -> QJsonObject {
  return QJsonObject{
      {"name", "Wildlife Test"},
      {"grid", QJsonObject{{"width", 41}, {"height", 41}, {"tile_size", 1.0}}}};
}

} // namespace

TEST(MapWildlifeConfigTest, MapsWithoutWildlifeGetAPopulatedDefault) {
  Game::Map::MapDefinition map;
  ASSERT_TRUE(load_map(base_root(), map));

  EXPECT_TRUE(map.wildlife.enabled);
  EXPECT_TRUE(map.wildlife.sheep.enabled);
  EXPECT_TRUE(map.wildlife.wolves.enabled);
  EXPECT_TRUE(map.wildlife.birds.enabled);

  EXPECT_FALSE(map.wildlife.sheep.spawn_areas.empty());
  EXPECT_FALSE(map.wildlife.wolves.spawn_areas.empty());
  EXPECT_FALSE(map.wildlife.birds.spawn_areas.empty());
}

TEST(MapWildlifeConfigTest, AuthoredSpawnAreasAreNotOverwritten) {
  QJsonObject root = base_root();
  root["wildlife"] = QJsonObject{
      {"enabled", true},
      {"sheep",
       QJsonObject{{"enabled", true},
                   {"groups", 2},
                   {"spawn_areas",
                    QJsonArray{QJsonObject{{"x", 20}, {"z", 20}, {"radius", 6}}}}}}};

  Game::Map::MapDefinition map;
  ASSERT_TRUE(load_map(root, map));

  ASSERT_EQ(map.wildlife.sheep.spawn_areas.size(), 1U);
  EXPECT_FLOAT_EQ(map.wildlife.sheep.spawn_areas[0].radius, 6.0F);
}

TEST(MapWildlifeConfigTest, EnabledSpeciesWithoutAreasAreGivenGround) {
  QJsonObject root = base_root();
  root["wildlife"] = QJsonObject{
      {"enabled", true}, {"wolves", QJsonObject{{"enabled", true}, {"groups", 2}}}};

  Game::Map::MapDefinition map;
  ASSERT_TRUE(load_map(root, map));

  EXPECT_FALSE(map.wildlife.wolves.spawn_areas.empty());
  EXPECT_TRUE(map.wildlife.sheep.spawn_areas.empty());
}

TEST(MapWildlifeConfigTest, PlacementStaysInsideTheMapAndOffThePlayerBase) {
  QJsonObject root = base_root();
  root["grid"] = QJsonObject{{"width", 81}, {"height", 81}, {"tile_size", 1.0}};
  root["structures"] = QJsonArray{QJsonObject{{"type", "barracks"},
                                              {"x", 10},
                                              {"z", 10},
                                              {"player_id", 1},
                                              {"max_population", 100}}};

  Game::Map::MapDefinition map;
  ASSERT_TRUE(load_map(root, map));

  constexpr float k_half = 40.0F;
  auto const check = [&](const Game::Wildlife::SpeciesConfig& config) {
    for (const auto& area : config.spawn_areas) {
      EXPECT_LE(std::abs(area.x), k_half);
      EXPECT_LE(std::abs(area.z), k_half);
      EXPECT_GT(std::hypot(area.x + 30.0F, area.z + 30.0F), 20.0F);
    }
  };
  check(map.wildlife.sheep);
  check(map.wildlife.wolves);
  check(map.wildlife.birds);
}

TEST(MapWildlifeConfigTest, ParsesPerSpeciesPopulationAndBehaviourKnobs) {
  QJsonObject root = base_root();
  root["wildlife"] = QJsonObject{
      {"enabled", true},
      {"seed", 1234},
      {"sheep",
       QJsonObject{{"enabled", true},
                   {"groups", 3},
                   {"group_size_min", 4},
                   {"group_size_max", 7},
                   {"roam_radius", 11.0},
                   {"move_speed", 0.9},
                   {"flee_speed", 3.6},
                   {"alert_radius", 12.0},
                   {"respawn", false},
                   {"respawn_delay", 33.0}}},
      {"wolves",
       QJsonObject{{"enabled", true},
                   {"groups", 2},
                   {"group_size_min", 3},
                   {"group_size_max", 3},
                   {"aggression", 0.8}}},
      {"birds", QJsonObject{{"enabled", true}, {"groups", 4}, {"flight_height", 9.5}}}};

  Game::Map::MapDefinition map;
  ASSERT_TRUE(load_map(root, map));

  EXPECT_TRUE(map.wildlife.enabled);
  EXPECT_EQ(map.wildlife.seed, 1234U);

  EXPECT_TRUE(map.wildlife.sheep.enabled);
  EXPECT_EQ(map.wildlife.sheep.group_count, 3);
  EXPECT_EQ(map.wildlife.sheep.group_size_min, 4);
  EXPECT_EQ(map.wildlife.sheep.group_size_max, 7);
  EXPECT_FLOAT_EQ(map.wildlife.sheep.roam_radius, 11.0F);
  EXPECT_FLOAT_EQ(map.wildlife.sheep.alert_radius, 12.0F);
  EXPECT_FALSE(map.wildlife.sheep.respawn);
  EXPECT_FLOAT_EQ(map.wildlife.sheep.respawn_delay, 33.0F);

  EXPECT_TRUE(map.wildlife.wolves.enabled);
  EXPECT_EQ(map.wildlife.wolves.group_count, 2);
  EXPECT_FLOAT_EQ(map.wildlife.wolves.aggression, 0.8F);

  EXPECT_TRUE(map.wildlife.birds.enabled);
  EXPECT_EQ(map.wildlife.birds.group_count, 4);
  EXPECT_FLOAT_EQ(map.wildlife.birds.flight_height, 9.5F);
}

TEST(MapWildlifeConfigTest, SpeciesOmittedFromTheBlockStayDisabled) {
  QJsonObject root = base_root();
  root["wildlife"] = QJsonObject{
      {"enabled", true}, {"sheep", QJsonObject{{"enabled", true}, {"groups", 1}}}};

  Game::Map::MapDefinition map;
  ASSERT_TRUE(load_map(root, map));

  EXPECT_TRUE(map.wildlife.sheep.enabled);
  EXPECT_FALSE(map.wildlife.wolves.enabled);
  EXPECT_FALSE(map.wildlife.birds.enabled);
}

TEST(MapWildlifeConfigTest, GridSpawnAreasBecomeWorldCoordinates) {
  QJsonObject root = base_root();
  root["wildlife"] = QJsonObject{
      {"enabled", true},
      {"sheep",
       QJsonObject{{"enabled", true},
                   {"groups", 1},
                   {"spawn_areas",
                    QJsonArray{QJsonObject{{"x", 20}, {"z", 20}, {"radius", 6}},
                               QJsonObject{{"x", 0}, {"z", 0}, {"radius", 4}}}}}}};

  Game::Map::MapDefinition map;
  ASSERT_TRUE(load_map(root, map));

  ASSERT_EQ(map.wildlife.sheep.spawn_areas.size(), 2U);
  EXPECT_FLOAT_EQ(map.wildlife.sheep.spawn_areas[0].x, 0.0F);
  EXPECT_FLOAT_EQ(map.wildlife.sheep.spawn_areas[0].z, 0.0F);
  EXPECT_FLOAT_EQ(map.wildlife.sheep.spawn_areas[0].radius, 6.0F);
  EXPECT_FLOAT_EQ(map.wildlife.sheep.spawn_areas[1].x, -20.0F);
  EXPECT_FLOAT_EQ(map.wildlife.sheep.spawn_areas[1].z, -20.0F);
}

TEST(MapWildlifeConfigTest, OutOfRangeValuesAreClamped) {
  QJsonObject root = base_root();
  root["wildlife"] = QJsonObject{{"enabled", true},
                                 {"wolves",
                                  QJsonObject{{"enabled", true},
                                              {"groups", 5000},
                                              {"group_size_min", 9},
                                              {"group_size_max", 2},
                                              {"aggression", 12.0},
                                              {"roam_radius", -4.0}}}};

  Game::Map::MapDefinition map;
  ASSERT_TRUE(load_map(root, map));

  EXPECT_LE(map.wildlife.wolves.group_count, 64);
  EXPECT_GE(map.wildlife.wolves.group_size_max, map.wildlife.wolves.group_size_min);
  EXPECT_FLOAT_EQ(map.wildlife.wolves.aggression, 1.0F);
  EXPECT_GT(map.wildlife.wolves.roam_radius, 0.0F);
}

TEST(MapWildlifeConfigTest, MonkeysLiveOnlyWhereAMapAsksForThem) {
  Game::Map::MapDefinition silent;
  ASSERT_TRUE(load_map(base_root(), silent));
  EXPECT_FALSE(silent.wildlife.monkeys.enabled);

  QJsonObject root = base_root();
  root["wildlife"] = QJsonObject{
      {"enabled", true}, {"monkeys", QJsonObject{{"enabled", true}, {"groups", 2}}}};
  Game::Map::MapDefinition map;
  ASSERT_TRUE(load_map(root, map));
  EXPECT_TRUE(map.wildlife.monkeys.enabled);
  EXPECT_EQ(map.wildlife.monkeys.group_count, 2);
  EXPECT_FALSE(map.wildlife.monkeys.spawn_areas.empty());
  EXPECT_FALSE(map.wildlife.sheep.enabled);
}

TEST(MapWildlifeConfigTest, MonkeyTroopsHaveRoomToRoamBesideTrees) {
  for (const char* name :
       {"carthage", "amber_delta", "copper_canyons", "battle_zama"}) {
    SCOPED_TRACE(name);
    Game::Map::MapDefinition map;
    QString error;
    ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
        QStringLiteral("assets/maps/map_%1.json").arg(name), map, &error))
        << error.toStdString();
    const auto& monkeys = map.wildlife.monkeys;
    ASSERT_TRUE(map.wildlife.enabled && monkeys.enabled);
    EXPECT_FLOAT_EQ(monkeys.aggression, 0.0F);
    ASSERT_GT(monkeys.group_count, 0);
    ASSERT_EQ(monkeys.spawn_areas.size(),
              static_cast<std::size_t>(monkeys.group_count));

    const float half_x = (map.grid.width - 1) * 0.5F * map.grid.tile_size;
    const float half_z = (map.grid.height - 1) * 0.5F * map.grid.tile_size;
    for (const auto& area : monkeys.spawn_areas) {
      const float reach = area.radius + monkeys.roam_radius;
      EXPECT_LT(std::abs(area.x) + reach, half_x);
      EXPECT_LT(std::abs(area.z) + reach, half_z);

      // The loader converts spawn areas to world space. Trees and forests
      // still use the coordinates in which the map was written.
      auto distance = [&](const auto& point) {
        if (map.coordSystem == Game::Map::CoordSystem::Grid) {
          return std::hypot(point.x * map.grid.tile_size - half_x - area.x,
                            point.z * map.grid.tile_size - half_z - area.z);
        }
        return std::hypot(point.x - area.x, point.z - area.z);
      };
      EXPECT_TRUE(std::any_of(map.forests.begin(),
                              map.forests.end(),
                              [&](const auto& wood) {
                                return distance(wood) <= wood.radius;
                              }) ||
                  std::any_of(map.world_props.begin(),
                              map.world_props.end(),
                              [&](const auto& prop) {
                                return Game::Map::is_tree_world_prop_type(prop.type) &&
                                       distance(prop) <= monkeys.roam_radius;
                              }));
      for (const auto& spawn : map.spawns) {
        EXPECT_GT(distance(spawn), reach);
      }
    }
  }
}
