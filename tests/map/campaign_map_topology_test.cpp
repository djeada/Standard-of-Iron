#include <QDir>
#include <QString>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <ranges>
#include <utility>
#include <variant>

#include "game/map/map_loader.h"
#include "game/map/terrain.h"
#include "game/map/terrain_topology_audit.h"
#include "game/units/building_body.h"

namespace {

struct CampaignTopology {
  const char* file;
  int road_components;
  int hills_with_one_approach;
};

constexpr CampaignTopology k_reviewed_campaign_maps[] = {
    {"map_battle_cannae.json", 1, 0},
    {"map_battle_ticino.json", 1, 0},
    {"map_battle_trasimene.json", 1, 0},
    {"map_battle_trebia.json", 1, 0},
    {"map_battle_zama.json", 1, 1},
    {"map_campania_campaign.json", 1, 0},
    {"map_crossing_alps.json", 1, 0},
    {"map_crossing_rhone.json", 2, 0},
    {"map_victumulae.json", 1, 2},
};

} // namespace

TEST(CampaignMapTopology, RoadNetworksAndHillApproachesMatchTheReview) {
  const QDir maps(QStringLiteral("assets/maps"));
  ASSERT_TRUE(maps.exists()) << maps.absolutePath().toStdString();

  for (const auto& reviewed : k_reviewed_campaign_maps) {
    Game::Map::MapDefinition map;
    QString error;
    ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
        maps.filePath(QString::fromLatin1(reviewed.file)), map, &error))
        << reviewed.file << ": " << error.toStdString();

    const auto audit = Game::Map::audit_terrain_topology(map);
    EXPECT_EQ(audit.road_components, reviewed.road_components)
        << reviewed.file
        << ": a road network split or joined; an accidental break must be "
           "repaired, an intentional one reviewed";
    EXPECT_EQ(audit.hills_without_two_approaches, reviewed.hills_with_one_approach)
        << reviewed.file
        << ": a contested hill lost its second approach, or a single-approach "
           "hill changed without review";
    EXPECT_EQ(audit.dead_road_ends, 0) << reviewed.file;
    EXPECT_EQ(audit.roads_through_water, 0) << reviewed.file;
    EXPECT_EQ(audit.invalid_river_endpoints, 0) << reviewed.file;
  }
}

TEST(CityMapTopology, RomeAndCarthageRoadsAndRiversAllLeadSomewhere) {
  const QDir maps(QStringLiteral("assets/maps"));
  for (const char* file : {"map_rome.json", "map_carthage.json"}) {
    Game::Map::MapDefinition map;
    QString error;
    ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
        maps.filePath(QString::fromLatin1(file)), map, &error))
        << file << ": " << error.toStdString();

    const auto audit = Game::Map::audit_terrain_topology(map);
    EXPECT_EQ(audit.dead_road_ends, 0) << file;
    EXPECT_EQ(audit.invalid_river_endpoints, 0) << file;
    EXPECT_EQ(audit.roads_through_water, 0) << file;
    EXPECT_TRUE(audit.passed())
        << file << ": " << audit.details.join("\n").toStdString();
  }
}

TEST(CityMapTopology, SenateAndPalaceStairsMeetLevelGround) {
  for (auto const& [file, style] : {std::pair{"map_rome.json", "curia_julia"},
                                    std::pair{"map_carthage.json", "byrsa_palace"}}) {
    SCOPED_TRACE(file);
    Game::Map::MapDefinition map;
    QString error;
    ASSERT_TRUE(Game::Map::MapLoader::load_from_json_file(
        QDir(QStringLiteral("assets/maps")).filePath(QString::fromLatin1(file)),
        map,
        &error))
        << error.toStdString();
    auto const lot = std::ranges::find(
        map.structures, QString::fromLatin1(style), &Game::Map::StructureEntry::style);
    ASSERT_NE(lot, map.structures.end());
    auto const* site = std::get_if<Game::Map::PointStructureGeometry>(&lot->geometry);
    ASSERT_NE(site, nullptr);
    auto const& plans = Game::Units::k_marketplace_landmark_plans;
    auto const plan =
        std::ranges::find(plans, style, &Game::Units::LandmarkPlan::style);
    ASSERT_NE(plan, plans.end());

    // Both maps are centred on the world origin. Keep the same grid alignment
    // and a margin for erosion without rebuilding the distant countryside.
    auto const& center = site->position;
    float const radius = 0.5F * std::hypot(plan->width, plan->depth);
    auto const extent = [&](float coordinate) {
      int const half = static_cast<int>(
          std::ceil((std::abs(coordinate) + radius) / map.grid.tile_size));
      return 2 * (half + 8) + 1;
    };
    Game::Map::TerrainHeightMap terrain(
        extent(center.x()), extent(center.z()), map.grid.tile_size);
    terrain.apply_biome_variation(map.biome);
    terrain.build_from_features(map.terrain);
    float const base = terrain.get_height_at(center.x(), center.z());
    float const yaw = lot->rotation * std::numbers::pi_v<float> / 180.0F;
    for (float x : {-plan->width * 0.5F, 0.0F, plan->width * 0.5F}) {
      for (float z : {-plan->depth * 0.5F, 0.0F, plan->depth * 0.5F}) {
        float const wx = center.x() + x * std::cos(yaw) + z * std::sin(yaw);
        float const wz = center.z() - x * std::sin(yaw) + z * std::cos(yaw);
        EXPECT_NEAR(terrain.get_height_at(wx, wz), base, 0.01F) << wx << ", " << wz;
      }
    }
  }
}
