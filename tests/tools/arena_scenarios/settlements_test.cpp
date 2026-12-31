#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "game/map/map_definition.h"
#include "game/map/terrain.h"
#include "game/systems/navigation/wall_network_service.h"
#include "game/units/commander_catalog.h"
#include "game/units/spawn_type.h"
#include "tools/arena/arena_scenario.h"
#include "tools/arena/arena_scenarios.h"
#include "tools/arena/arena_structure_lifecycle_scenarios.h"

TEST(ArenaScenariosTest, TheKingdomEstateKeepsItsWorkOutsideTheTown) {
  const auto* scene = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_ai_kingdom_rise_id));
  ASSERT_NE(scene, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*scene).empty());

  ASSERT_EQ(scene->battle_sides.size(), 1U);
  for (const auto& group : scene->groups) {
    EXPECT_EQ(group.owner_id, scene->battle_sides.front().owner_id)
        << group.name.toStdString() << " gives the estate an opponent";
    EXPECT_TRUE(group.ai_controlled) << group.name.toStdString();
  }

  constexpr float k_town_reach = 34.0F;
  const auto is_harvestable = [](const QString& type) {
    return type.endsWith(QStringLiteral("_tree")) ||
           type == QStringLiteral("boulder") || type == QStringLiteral("iron_ore");
  };
  for (const auto& patch : scene->resource_patches) {
    if (!is_harvestable(patch.prop_type)) {
      continue;
    }
    for (int index = 0; index < patch.count; ++index) {
      const QVector3D at = patch.origin + (patch.spacing * index);
      EXPECT_GE(std::hypot(at.x(), at.z()), k_town_reach)
          << patch.prop_type.toStdString() << " " << index << " at " << at.x() << ", "
          << at.z() << " stands where the town will be built";
    }
  }
}

TEST(ArenaScenariosTest, TheKingdomEstateRoadsRunFromEdgeToEdge) {
  const auto* scene = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_ai_kingdom_rise_id));
  ASSERT_NE(scene, nullptr);
  ASSERT_FALSE(scene->roads.empty());

  const float map_reach = static_cast<float>(scene->terrain_grid_extent) * 0.5F;
  constexpr float k_join = 0.01F;

  const auto shares_endpoint = [&](const QVector3D& point) {
    int touches = 0;
    for (const auto& road : scene->roads) {
      touches += static_cast<int>((road.start - point).length() <= k_join);
      touches += static_cast<int>((road.end - point).length() <= k_join);
    }
    return touches > 1;
  };
  const auto lands_on_a_bridge = [&](const QVector3D& point) {
    return std::any_of(scene->bridges.begin(),
                       scene->bridges.end(),
                       [&](const Game::Map::Bridge& bridge) {
                         return (bridge.start - point).length() <= k_join ||
                                (bridge.end - point).length() <= k_join;
                       });
  };
  const auto leaves_the_map = [&](const QVector3D& point) {
    return std::abs(point.x()) >= map_reach || std::abs(point.z()) >= map_reach;
  };

  for (const auto& road : scene->roads) {
    for (const QVector3D& end : {road.start, road.end}) {
      EXPECT_TRUE(shares_endpoint(end) || lands_on_a_bridge(end) || leaves_the_map(end))
          << "a road ends at " << end.x() << ", " << end.z()
          << ", which is neither a junction, a bridge, nor off the map";
    }
  }

  for (const auto& bridge : scene->bridges) {
    for (const QVector3D& landing : {bridge.start, bridge.end}) {
      EXPECT_TRUE(std::any_of(scene->roads.begin(),
                              scene->roads.end(),
                              [&](const Game::Map::RoadSegment& road) {
                                return (road.start - landing).length() <= k_join ||
                                       (road.end - landing).length() <= k_join;
                              }))
          << "the bridge landing at " << landing.x() << ", " << landing.z()
          << " has no road on it";
    }
  }
}

TEST(ArenaScenariosTest, ListsEverySettlementAndEconomyScenario) {
  for (auto const* settlement_id : {Arena::Scenarios::k_village_harvest_cycle_id,
                                    Arena::Scenarios::k_village_day_life_id,
                                    Arena::Scenarios::k_colony_founding_id,
                                    Arena::Scenarios::k_village_raid_id,
                                    Arena::Scenarios::k_frontier_outpost_id,
                                    Arena::Scenarios::k_riverside_mill_town_id,
                                    Arena::Scenarios::k_quarry_camp_id,
                                    Arena::Scenarios::k_trade_road_convoy_id}) {
    EXPECT_NE(Arena::Scenarios::find_definition(QString::fromLatin1(settlement_id)),
              nullptr)
        << settlement_id;
  }
}

TEST(ArenaScenariosTest, EachSettlementLaysItsStreetsInOneStyle) {

  for (const auto& scenario : Arena::Scenarios::definitions()) {

    const bool is_settlement =
        std::any_of(scenario.groups.begin(), scenario.groups.end(), [](auto const& g) {
          return g.spawn_type.has_value() &&
                 Game::Units::is_building_spawn(*g.spawn_type);
        });
    if (!is_settlement) {
      continue;
    }

    std::set<std::string> styles;
    for (const auto& road : scenario.roads) {
      styles.insert(road.style.trimmed().toLower().toStdString());
    }
    EXPECT_LE(styles.size(), 1U)
        << scenario.id.toStdString()
        << " mixes road styles; a settlement paves its streets one way";
  }
}

TEST(ArenaScenariosTest, InhabitedSettlementsProveTheirDailyLife) {

  for (const auto& scenario : Arena::Scenarios::definitions()) {
    std::set<QString> resident_groups;
    for (const auto& group : scenario.groups) {
      if (group.settlement_resident) {
        resident_groups.insert(group.name);
        EXPECT_GT(group.settlement_roam_radius, 0.0F)
            << scenario.id.toStdString() << "/" << group.name.toStdString();
      }
    }
    if (resident_groups.empty()) {
      continue;
    }

    const bool asserts_movement = std::any_of(
        scenario.expectations.begin(),
        scenario.expectations.end(),
        [&](const auto& item) {
          return item.kind == Arena::ArenaExpectationKind::MovementAnimationObserved &&
                 resident_groups.contains(item.group);
        });
    EXPECT_TRUE(asserts_movement)
        << scenario.id.toStdString()
        << " spawns settlement residents but never requires them to be seen "
           "going about the settlement";
  }
}

TEST(ArenaScenariosTest, RampartsCloseWithGatesAndCornerTowers) {
  struct WalledSettlement {
    const char* id;
    const char* prefix;
  };
  for (auto const& walled :
       {WalledSettlement{Arena::Scenarios::k_roman_marching_camp_id, "castrum"},
        WalledSettlement{Arena::Scenarios::k_carthage_trade_town_id, "punic"}}) {
    auto const* scenario =
        Arena::Scenarios::find_definition(QString::fromLatin1(walled.id));
    ASSERT_NE(scenario, nullptr) << walled.id;

    std::set<QString> names;
    for (const auto& group : scenario->groups) {
      names.insert(group.name);
    }
    const QString prefix = QString::fromLatin1(walled.prefix);
    for (auto const* suffix : {"_gate_north",
                               "_gate_south",
                               "_gate_west",
                               "_gate_east",
                               "_tower_nw",
                               "_tower_ne",
                               "_tower_sw",
                               "_tower_se"}) {
      EXPECT_TRUE(names.contains(prefix + QString::fromLatin1(suffix)))
          << walled.id << " is missing " << suffix;
    }
  }
}
