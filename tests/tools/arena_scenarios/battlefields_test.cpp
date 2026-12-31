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

TEST(ArenaScenariosTest,
     CampaignScaleBattleMatchesCannaePopulationAndUsesProductionLod) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_campaign_scale_battle_id));
  ASSERT_NE(scenario, nullptr);

  int unit_count = 0;
  int individual_count = 0;
  for (auto const& group : scenario->groups) {
    unit_count += group.count;
    individual_count += group.count * group.individuals_per_unit;
  }

  EXPECT_EQ(unit_count, 79);
  EXPECT_EQ(individual_count, 1264);
  EXPECT_FALSE(scenario->force_full_creature_lod);
  EXPECT_FALSE(scenario->collect_animation_diagnostics);
  EXPECT_NE(std::find_if(scenario->expectations.begin(),
                         scenario->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                      Arena::ArenaExpectationKind::FrameBudget &&
                                  item.threshold <= 10.0F;
                         }),
            scenario->expectations.end());
}

TEST(ArenaScenariosTest, PerformanceBattlesHaveExactArmySizesAndOver100FpsBudget) {
  struct ExpectedScenario {
    const char* id;
    int units_per_side;
  };
  for (auto const expected :
       {ExpectedScenario{Arena::Scenarios::k_performance_20v20_id, 20},
        ExpectedScenario{Arena::Scenarios::k_performance_30v30_id, 30}}) {
    auto const* scenario =
        Arena::Scenarios::find_definition(QString::fromLatin1(expected.id));
    ASSERT_NE(scenario, nullptr);

    std::map<int, int> unit_count_by_owner;
    std::map<int, int> soldier_count_by_owner;
    for (auto const& group : scenario->groups) {
      unit_count_by_owner[group.owner_id] += group.count;
      soldier_count_by_owner[group.owner_id] +=
          group.count * group.individuals_per_unit;
    }

    EXPECT_EQ(unit_count_by_owner[1], expected.units_per_side);
    EXPECT_EQ(unit_count_by_owner[2], expected.units_per_side);
    EXPECT_EQ(soldier_count_by_owner[1], expected.units_per_side);
    EXPECT_EQ(soldier_count_by_owner[2], expected.units_per_side);
    EXPECT_TRUE(scenario->force_full_creature_lod);
    EXPECT_TRUE(scenario->require_rigged_instancing);
    EXPECT_EQ(scenario->graphics_quality, Render::GraphicsQuality::Ultra);
    EXPECT_FALSE(scenario->collect_animation_diagnostics);

    auto const budget =
        std::find_if(scenario->expectations.begin(),
                     scenario->expectations.end(),
                     [](auto const& item) {
                       return item.kind == Arena::ArenaExpectationKind::FrameBudget;
                     });
    ASSERT_NE(budget, scenario->expectations.end());
    EXPECT_LT(budget->threshold, 10.0F);
    EXPECT_GE(budget->start_seconds, 2.0F);
  }
}

TEST(ArenaScenariosTest, NarrowCrossingScenariosCoverEveryKindOfPassage) {
  using Kind = Arena::ArenaExpectationKind;

  struct Passage {
    const char* id;
    bool narrows;
    float minimum_files;
  };

  const Passage passages[] = {
      {Arena::Scenarios::k_traversal_city_street_id, true, 5.0F},
      {Arena::Scenarios::k_traversal_city_alley_id, true, 2.0F},
      {Arena::Scenarios::k_traversal_wall_gate_id, true, 1.0F},
      {Arena::Scenarios::k_traversal_forest_path_id, true, 0.0F},
      {Arena::Scenarios::k_traversal_hill_gap_id, true, 0.0F},
      {Arena::Scenarios::k_traversal_rock_cluster_id, true, 0.0F},
      {Arena::Scenarios::k_traversal_ruins_field_id, true, 0.0F},
      {Arena::Scenarios::k_traversal_wide_street_id, false, 0.0F},
      {Arena::Scenarios::k_traversal_open_ground_id, false, 0.0F},
  };

  for (const auto& passage : passages) {
    const auto* scenario =
        Arena::Scenarios::find_definition(QString::fromLatin1(passage.id));
    ASSERT_NE(scenario, nullptr) << passage.id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << passage.id;

    const auto has = [&](Kind kind) {
      return std::any_of(scenario->expectations.begin(),
                         scenario->expectations.end(),
                         [kind](const auto& e) { return e.kind == kind; });
    };
    const auto threshold_of = [&](Kind kind) {
      const auto found = std::find_if(scenario->expectations.begin(),
                                      scenario->expectations.end(),
                                      [kind](const auto& e) { return e.kind == kind; });
      return found != scenario->expectations.end() ? found->threshold : -1.0F;
    };

    EXPECT_TRUE(has(Kind::NarrowLayoutModeSettles)) << passage.id;
    EXPECT_TRUE(has(Kind::GroupReachedDestination)) << passage.id;
    EXPECT_TRUE(has(Kind::SoldiersStayOnWalkableGround)) << passage.id;

    if (!passage.narrows) {
      EXPECT_TRUE(has(Kind::NarrowLayoutStaysWide)) << passage.id;
      EXPECT_FALSE(has(Kind::NarrowLayoutEngaged)) << passage.id;
      continue;
    }

    EXPECT_TRUE(has(Kind::NarrowLayoutEngaged)) << passage.id;
    EXPECT_TRUE(has(Kind::NarrowLayoutRestores)) << passage.id;
    EXPECT_FALSE(has(Kind::NarrowLayoutStaysWide)) << passage.id;
    if (passage.minimum_files > 0.0F) {

      EXPECT_FLOAT_EQ(threshold_of(Kind::NarrowLayoutKeepsFiles), passage.minimum_files)
          << passage.id;
    } else {

      EXPECT_FALSE(has(Kind::NarrowLayoutKeepsFiles))
          << passage.id
          << " authors an obstacle field, so a file floor would "
             "be pinned to one machine's scatter";
    }
  }

  const auto* gate = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_traversal_wall_gate_id));
  ASSERT_NE(gate, nullptr);
  for (const auto& passage : passages) {
    if (!passage.narrows || passage.minimum_files <= 0.0F) {
      continue;
    }
    EXPECT_TRUE(passage.minimum_files > 1.0F ||
                QString::fromLatin1(passage.id) == gate->id)
        << passage.id << " may not be allowed to fall to single file";
  }
}

TEST(ArenaScenariosTest, WallGroupsSitOnTheWallNetworkLattice) {

  constexpr int k_spacing = Game::Systems::WallNetworkService::k_segment_spacing;

  for (const auto& scenario : Arena::Scenarios::definitions()) {
    for (const auto& group : scenario.groups) {
      if (!group.spawn_type.has_value() ||
          !Game::Units::is_wall_network_spawn(*group.spawn_type)) {
        continue;
      }

      const auto context = [&](int index) {
        return (scenario.id + QStringLiteral("/") + group.name +
                QStringLiteral("[%1]").arg(index))
            .toStdString();
      };
      const float center = (static_cast<float>(group.count) - 1.0F) * 0.5F;

      for (int index = 0; index < group.count; ++index) {
        const QVector3D position =
            group.origin + (group.spacing * (static_cast<float>(index) - center));
        const int grid_x = static_cast<int>(std::lround(position.x()));
        const int grid_z = static_cast<int>(std::lround(position.z()));

        EXPECT_NEAR(position.x(), static_cast<float>(grid_x), 0.01F) << context(index);
        EXPECT_NEAR(position.z(), static_cast<float>(grid_z), 0.01F) << context(index);
        EXPECT_EQ(grid_x % k_spacing, 0) << context(index);
        EXPECT_EQ(grid_z % k_spacing, 0) << context(index);
      }

      if (group.count > 1) {
        const float step = group.spacing.length();
        EXPECT_NEAR(step, static_cast<float>(k_spacing), 0.01F)
            << context(0) << " members must land on neighbouring cells";
      }
    }
  }
}

TEST(ArenaScenariosTest, WallCornerShowcaseCoversEveryJoinShape) {
  using Game::Systems::WallNetworkService;

  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_wall_corner_showcase_id));
  ASSERT_NE(scenario, nullptr);

  std::map<int, WallNetworkService::OccupancySet> occupancy;
  std::map<int, std::vector<std::pair<int, int>>> cells;
  for (const auto& group : scenario->groups) {
    if (!group.spawn_type.has_value() ||
        *group.spawn_type != Game::Units::SpawnType::WallSegment) {
      continue;
    }
    const float center = (static_cast<float>(group.count) - 1.0F) * 0.5F;
    for (int index = 0; index < group.count; ++index) {
      const QVector3D position =
          group.origin + (group.spacing * (static_cast<float>(index) - center));
      const int grid_x = static_cast<int>(std::lround(position.x()));
      const int grid_z = static_cast<int>(std::lround(position.z()));
      EXPECT_TRUE(occupancy[group.owner_id]
                      .insert(WallNetworkService::encode_key(grid_x, grid_z))
                      .second)
          << "two segments share cell " << grid_x << "," << grid_z;
      cells[group.owner_id].emplace_back(grid_x, grid_z);
    }
  }
  ASSERT_FALSE(cells.empty());

  for (const auto& [owner_id, owner_cells] : cells) {
    std::set<std::string> shapes;
    for (const auto& [grid_x, grid_z] : owner_cells) {
      const auto mask = WallNetworkService::compute_connection_mask(
          occupancy[owner_id], grid_x, grid_z);
      shapes.insert(WallNetworkService::resolve_appearance(
                        Game::Systems::NationID::RomanRepublic, mask)
                        .renderer_id);
    }

    for (const auto* shape : {"wall_segment_isolated",
                              "wall_segment_end",
                              "wall_segment_straight",
                              "wall_segment_corner",
                              "wall_segment_tee",
                              "wall_segment_cross"}) {
      EXPECT_NE(std::find_if(shapes.begin(),
                             shapes.end(),
                             [shape](const std::string& id) {
                               return id.find(shape) != std::string::npos;
                             }),
                shapes.end())
          << "owner " << owner_id << " never produces " << shape;
    }
  }
}

TEST(ArenaScenariosTest, AlliedScenesFieldGallicAndIberianFootAndHorse) {
  using Game::Systems::NationID;
  using Game::Units::TroopType;
  for (auto const* id : {Arena::Scenarios::k_allied_identity_lineup_id,
                         Arena::Scenarios::k_cannae_allied_clash_id}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    std::set<std::pair<NationID, TroopType>> fielded;
    for (auto const& group : scenario->groups) {
      fielded.emplace(group.nation_id, group.troop_type);
    }
    for (auto const nation : {NationID::Gauls, NationID::Iberians}) {
      for (auto const troop : {TroopType::Swordsman, TroopType::MountedSwordsman}) {
        EXPECT_TRUE(fielded.contains({nation, troop}))
            << id << " misses " << Game::Systems::nation_id_to_string(nation) << " "
            << Game::Units::troop_typeToString(troop);
      }
    }
  }
}

TEST(ArenaScenariosTest, HistoricalCommanderScenesFieldAllTenCameos) {
  for (auto const* id : {Arena::Scenarios::k_historical_commander_lineup_id,
                         Arena::Scenarios::k_historical_commander_closeups_id}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << id;
    std::set<std::string> fielded;
    for (auto const& group : scenario->groups) {
      EXPECT_EQ(group.count, 1) << group.name.toStdString();
      EXPECT_TRUE(
          Game::Units::is_historical_commander_id(group.commander_id.toStdString()))
          << group.name.toStdString();
      fielded.insert(group.commander_id.toStdString());
    }
    std::set<std::string> roster;
    for (auto const& definition : Game::Units::historical_commander_definitions()) {
      roster.insert(definition.id);
    }
    EXPECT_EQ(fielded, roster) << id;
  }
}

TEST(ArenaScenariosTest, SkirmisherScenesFieldVelitesAndSlingers) {
  using Game::Systems::NationID;
  using Game::Units::TroopType;
  for (auto const* id : {Arena::Scenarios::k_skirmisher_lineup_id,
                         Arena::Scenarios::k_skirmisher_screen_id}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    std::set<std::pair<NationID, TroopType>> fielded;
    for (auto const& group : scenario->groups) {
      fielded.emplace(group.nation_id, group.troop_type);
    }
    EXPECT_TRUE(fielded.contains({NationID::RomanRepublic, TroopType::Velites})) << id;
    EXPECT_TRUE(fielded.contains({NationID::Carthage, TroopType::Slinger})) << id;
  }
}

TEST(ArenaScenariosTest, TheForestAmbushHidesOnlyTroopsThatMayEnterAWood) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_forest_ambush_id));
  ASSERT_NE(scenario, nullptr);
  ASSERT_FALSE(scenario->forests.empty());
  int in_the_wood = 0;
  for (auto const& group : scenario->groups) {
    bool inside = false;
    for (auto const& wood : scenario->forests) {
      inside = inside || std::hypot(group.origin.x() - wood.x,
                                    group.origin.z() - wood.z) < wood.radius;
    }
    if (!inside) {
      continue;
    }
    ++in_the_wood;
    EXPECT_TRUE(Game::Units::can_enter_forest(
        Game::Units::spawn_typeFromTroopType(group.troop_type)))
        << group.name.toStdString() << " waits in the wood but may not enter one";
  }
  EXPECT_GE(in_the_wood, 2) << "the ambush needs someone hiding in the trees";
}

TEST(ArenaScenariosTest, CannaeAlliesFightOnCarthagesTeam) {
  using Game::Systems::NationID;
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_cannae_allied_clash_id));
  ASSERT_NE(scenario, nullptr);

  std::map<int, int> team_of;
  for (auto const& entry : scenario->owner_teams) {
    team_of[entry.owner_id] = entry.team_id;
  }
  std::optional<int> carthage_team;
  std::optional<int> rome_team;
  std::set<int> allied_owners;
  for (auto const& group : scenario->groups) {
    ASSERT_TRUE(team_of.contains(group.owner_id)) << group.name.toStdString();
    switch (group.nation_id) {
    case NationID::Carthage:
      carthage_team = team_of[group.owner_id];
      break;
    case NationID::RomanRepublic:
      rome_team = team_of[group.owner_id];
      break;
    case NationID::Gauls:
    case NationID::Iberians:
      allied_owners.insert(group.owner_id);
      break;
    case NationID::IronSepulcher:
      ADD_FAILURE() << "unexpected undead group " << group.name.toStdString();
      break;
    }
  }
  ASSERT_TRUE(carthage_team.has_value());
  ASSERT_TRUE(rome_team.has_value());
  EXPECT_NE(*carthage_team, *rome_team);
  EXPECT_GE(allied_owners.size(), 2U) << "each ally should hold its own owner slot";
  for (int const owner : allied_owners) {
    EXPECT_EQ(team_of[owner], *carthage_team) << "owner " << owner;
  }
  EXPECT_FALSE(scenario->steps.empty());
}

TEST(ArenaScenariosTest, SignatureDuelsPairCommandersAcrossWeaponsAndLastLongEnough) {
  for (auto const* id : {Arena::Scenarios::k_commander_signature_spear_vs_sword_id,
                         Arena::Scenarios::k_commander_signature_sword_vs_bow_id,
                         Arena::Scenarios::k_commander_signature_bow_vs_spear_id}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    ASSERT_EQ(scenario->groups.size(), 2U) << id;

    auto const& roman = scenario->groups.front();
    auto const& carthaginian = scenario->groups.back();
    EXPECT_NE(roman.troop_type, carthaginian.troop_type) << id;
    EXPECT_NE(roman.owner_id, carthaginian.owner_id) << id;

    EXPECT_GE(scenario->duration_seconds, 20.0F) << id;
    EXPECT_GE(roman.health_override, 5000) << id;
    EXPECT_GE(carthaginian.health_override, 5000) << id;
  }
}

TEST(ArenaScenariosTest, ResourcePatchesAreUnvariedUnlessAScenarioAsksForIt) {

  const Arena::ArenaScenarioResourcePatch plain;
  EXPECT_FLOAT_EQ(plain.jitter, 0.0F);
  EXPECT_FLOAT_EQ(plain.yaw_spread, 0.0F);
  EXPECT_FLOAT_EQ(plain.scale_spread, 0.0F);
}

TEST(ArenaScenariosTest, GroundingCapturesCoverEveryKindOfGroundWithOneCast) {

  const std::vector<const char*> ids{Arena::Scenarios::k_grounding_flat_id,
                                     Arena::Scenarios::k_grounding_hill_id,
                                     Arena::Scenarios::k_grounding_ridge_id,
                                     Arena::Scenarios::k_grounding_riverbank_id,
                                     Arena::Scenarios::k_grounding_road_id,
                                     Arena::Scenarios::k_grounding_scatter_id};
  const auto* flat =
      Arena::Scenarios::find_definition(QString::fromLatin1(ids.front()));
  ASSERT_NE(flat, nullptr);
  for (const char* id : ids) {
    const auto* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    ASSERT_EQ(scenario->groups.size(), flat->groups.size()) << id;
    for (std::size_t i = 0; i < flat->groups.size(); ++i) {
      EXPECT_EQ(scenario->groups[i].name, flat->groups[i].name) << id;
      EXPECT_EQ(scenario->groups[i].origin, flat->groups[i].origin) << id;
    }
  }

  const auto has_terrain = [](const char* id) {
    const auto* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    return scenario != nullptr && (!scenario->terrain_features.empty() ||
                                   !scenario->elevation_patches.empty());
  };
  EXPECT_TRUE(flat->terrain_features.empty());
  EXPECT_TRUE(flat->suppress_terrain_features);
  EXPECT_TRUE(has_terrain(Arena::Scenarios::k_grounding_hill_id));
  EXPECT_TRUE(has_terrain(Arena::Scenarios::k_grounding_ridge_id));
  EXPECT_FALSE(Arena::Scenarios::find_definition(
                   QString::fromLatin1(Arena::Scenarios::k_grounding_riverbank_id))
                   ->rivers.empty());
  EXPECT_FALSE(Arena::Scenarios::find_definition(
                   QString::fromLatin1(Arena::Scenarios::k_grounding_road_id))
                   ->roads.empty());
  for (const char* id : ids) {
    EXPECT_FALSE(Arena::Scenarios::find_definition(QString::fromLatin1(id))
                     ->suppress_terrain_scatter)
        << id << ": the scatter pass also draws the world-prop trees and rocks";
  }
}
