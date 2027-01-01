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

TEST(ArenaScenariosTest, PathfindingShowcasesCarryExecutableTerrainContracts) {
  auto const* bridge = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_path_bridge_crossing_id));
  ASSERT_NE(bridge, nullptr);
  EXPECT_FALSE(bridge->rivers.empty());
  EXPECT_FALSE(bridge->bridges.empty());
  EXPECT_NE(std::find_if(bridge->expectations.begin(),
                         bridge->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                  Arena::ArenaExpectationKind::BridgeTraversalObserved;
                         }),
            bridge->expectations.end());
  EXPECT_NE(std::find_if(bridge->expectations.begin(),
                         bridge->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                  Arena::ArenaExpectationKind::BridgeCenterlineAligned;
                         }),
            bridge->expectations.end());

  auto const* hill = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_path_uphill_advance_id));
  ASSERT_NE(hill, nullptr);
  EXPECT_FALSE(hill->elevation_patches.empty());
  EXPECT_NE(std::find_if(hill->expectations.begin(),
                         hill->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                  Arena::ArenaExpectationKind::ElevationGainObserved;
                         }),
            hill->expectations.end());

  auto const* breach = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_path_wall_breach_id));
  ASSERT_NE(breach, nullptr);
  EXPECT_NE(std::find_if(breach->expectations.begin(),
                         breach->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                  Arena::ArenaExpectationKind::GroupDestroyed;
                         }),
            breach->expectations.end());
}

namespace {

auto has_expectation(const Arena::ArenaScenarioDefinition& scenario,
                     Arena::ArenaExpectationKind kind,
                     const QString& group = {},
                     const QString& target_group = {}) -> bool {
  return std::any_of(
      scenario.expectations.begin(),
      scenario.expectations.end(),
      [&](auto const& item) {
        return item.kind == kind && (group.isEmpty() || item.group == group) &&
               (target_group.isEmpty() || item.target_group == target_group);
      });
}

} // namespace

TEST(ArenaScenariosTest, FormationScenariosCoverBothLayers) {
  const QString unit_layout_ids[] = {QStringLiteral("unit_layout_role_lineup"),
                                     QStringLiteral("unit_layout_faction_comparison"),
                                     QStringLiteral("unit_layout_size_range"),
                                     QStringLiteral("unit_layout_move_and_rotate"),
                                     QStringLiteral("unit_layout_casualty_reflow"),
                                     QStringLiteral("unit_layout_slope_adaptation"),
                                     QStringLiteral("unit_layout_defensive_transition"),
                                     QStringLiteral("unit_layout_testudo_lock"),
                                     QStringLiteral("unit_layout_shield_wall_lock"),
                                     QStringLiteral("unit_layout_disruption_recovery"),
                                     QStringLiteral("unit_layout_large_army_cost")};
  const QString army_formation_ids[] = {
      QStringLiteral("army_formation_rome_default"),
      QStringLiteral("army_formation_carthage_default"),
      QStringLiteral("army_formation_rome_vs_carthage"),
      QStringLiteral("army_formation_sepulcher_shrine_defence"),
      QStringLiteral("army_formation_mixed_contingents"),
      QStringLiteral("army_formation_narrow_gate"),
      QStringLiteral("army_formation_around_buildings"),
      QStringLiteral("army_formation_member_losses"),
      QStringLiteral("army_formation_maintain_advance"),
      QStringLiteral("army_formation_siege_escort")};

  for (const auto& id : unit_layout_ids) {
    auto const* scenario = Arena::Scenarios::find_definition(id);
    ASSERT_NE(scenario, nullptr) << id.toStdString();
    EXPECT_FALSE(scenario->groups.empty()) << id.toStdString();
    EXPECT_FALSE(scenario->expectations.empty()) << id.toStdString();
  }
  for (const auto& id : army_formation_ids) {
    auto const* scenario = Arena::Scenarios::find_definition(id);
    ASSERT_NE(scenario, nullptr) << id.toStdString();
    EXPECT_FALSE(scenario->groups.empty()) << id.toStdString();
    EXPECT_FALSE(scenario->expectations.empty()) << id.toStdString();
  }
}

TEST(ArenaScenariosTest, FormationTerrainScenariosCarryExecutableContracts) {
  auto const* crossing = Arena::Scenarios::find_definition(
      QStringLiteral("army_formation_bridge_crossing"));
  ASSERT_NE(crossing, nullptr);
  EXPECT_FALSE(crossing->rivers.empty());
  EXPECT_FALSE(crossing->bridges.empty());
  EXPECT_TRUE(has_expectation(*crossing,
                              Arena::ArenaExpectationKind::BridgeTraversalObserved,
                              QStringLiteral("vanguard")));
  EXPECT_TRUE(has_expectation(*crossing,
                              Arena::ArenaExpectationKind::GroupReachedDestination,
                              QStringLiteral("vanguard")));

  auto const* hill = Arena::Scenarios::find_definition(
      QStringLiteral("army_formation_hill_deployment"));
  ASSERT_NE(hill, nullptr);
  EXPECT_FALSE(hill->elevation_patches.empty());
  EXPECT_TRUE(has_expectation(*hill,
                              Arena::ArenaExpectationKind::ElevationGainObserved,
                              QStringLiteral("climbers")));

  auto const* course = Arena::Scenarios::find_definition(
      QStringLiteral("army_formation_obstacle_course"));
  ASSERT_NE(course, nullptr);
  EXPECT_FALSE(course->rivers.empty());
  EXPECT_FALSE(course->bridges.empty());
  EXPECT_FALSE(course->elevation_patches.empty());
  EXPECT_TRUE(
      std::any_of(course->groups.begin(), course->groups.end(), [](auto const& group) {
        return group.spawn_type == Game::Units::SpawnType::WallSegment;
      }));
  EXPECT_TRUE(
      std::any_of(course->groups.begin(), course->groups.end(), [](auto const& group) {
        return group.spawn_type == Game::Units::SpawnType::Barracks;
      }));
}

TEST(ArenaScenariosTest, ArmyFormationScenariosIssueFormationMoves) {
  for (const auto& option : Arena::Scenarios::options()) {
    if (!option.id.startsWith(QStringLiteral("army_formation_"))) {
      continue;
    }
    auto const* scenario = Arena::Scenarios::find_definition(option.id);
    ASSERT_NE(scenario, nullptr) << option.id.toStdString();
    EXPECT_TRUE(std::any_of(scenario->steps.begin(),
                            scenario->steps.end(),
                            [](auto const& step) {
                              return step.command ==
                                         Arena::ScenarioCommandKind::FormationMove ||
                                     step.command ==
                                         Arena::ScenarioCommandKind::FormArmy;
                            }))
        << option.id.toStdString() << " never issues a formation order";
  }
}

TEST(ArenaScenariosTest, DefensiveLayoutScenariosUseOneLogicalUnit) {
  struct Case {
    QString id;
    Game::Systems::NationID nation;
  };
  const Case cases[] = {
      {QStringLiteral("unit_layout_testudo_lock"),
       Game::Systems::NationID::RomanRepublic},
      {QStringLiteral("unit_layout_shield_wall_lock"),
       Game::Systems::NationID::Carthage},
  };

  for (auto const& entry : cases) {
    auto const* scenario = Arena::Scenarios::find_definition(entry.id);
    ASSERT_NE(scenario, nullptr) << entry.id.toStdString();
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << entry.id.toStdString();

    auto const cohort = std::find_if(
        scenario->groups.begin(), scenario->groups.end(), [](auto const& group) {
          return group.name == QStringLiteral("cohort");
        });
    ASSERT_NE(cohort, scenario->groups.end()) << entry.id.toStdString();
    EXPECT_EQ(cohort->nation_id, entry.nation) << entry.id.toStdString();
    EXPECT_EQ(cohort->troop_type, Game::Units::TroopType::Swordsman)
        << entry.id.toStdString();
    EXPECT_EQ(cohort->count, 1)
        << entry.id.toStdString()
        << " must demonstrate an internal soldier layout, not an army formation";

    auto const engage = std::find_if(
        scenario->steps.begin(), scenario->steps.end(), [](auto const& step) {
          return step.command == Arena::ScenarioCommandKind::Guard && step.enabled;
        });
    ASSERT_NE(engage, scenario->steps.end())
        << entry.id.toStdString() << " never enters Defense Mode";
    EXPECT_TRUE(engage->target_group.isEmpty())
        << entry.id.toStdString()
        << " must not move the logical unit into an inter-unit slot";

    EXPECT_TRUE(std::any_of(scenario->steps.begin(),
                            scenario->steps.end(),
                            [](auto const& step) {
                              return step.command ==
                                         Arena::ScenarioCommandKind::Guard &&
                                     !step.enabled;
                            }))
        << entry.id.toStdString() << " never leaves Defense Mode again";
  }
}

TEST(ArenaScenariosTest, FlamingSiegeScenarioSeparatesFireFromMeleeDamage) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_structure_flaming_siege_id));
  ASSERT_NE(scenario, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*scenario).empty());

  using Kind = Arena::ArenaExpectationKind;
  EXPECT_TRUE(has_expectation(*scenario,
                              Kind::FlamingProjectileObserved,
                              QStringLiteral("fire_catapult"),
                              QStringLiteral("burning_home")));
  EXPECT_TRUE(has_expectation(
      *scenario, Kind::StructureFireObserved, QStringLiteral("burning_home")));
  EXPECT_TRUE(has_expectation(
      *scenario, Kind::NoStructureFireObserved, QStringLiteral("chipped_wall")));
}

TEST(ArenaScenariosTest, MeleeDestructionScenarioDemandsAFlamelessCollapse) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_structure_melee_destruction_id));
  ASSERT_NE(scenario, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*scenario).empty());

  using Kind = Arena::ArenaExpectationKind;
  EXPECT_TRUE(
      has_expectation(*scenario, Kind::GroupDestroyed, QStringLiteral("doomed_wall")));
  EXPECT_TRUE(has_expectation(
      *scenario, Kind::NoStructureFireObserved, QStringLiteral("doomed_wall")));
  EXPECT_FALSE(has_expectation(*scenario, Kind::StructureFireObserved));
}

TEST(ArenaScenariosTest, StructureLifecycleScenariosCoverEveryStateOfAStructure) {
  using Kind = Arena::ArenaExpectationKind;
  namespace S = Arena::Scenarios;

  auto const* stages =
      S::find_definition(QString::fromLatin1(S::k_structure_damage_stages_id));
  ASSERT_NE(stages, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*stages).empty());
  for (auto const& group : stages->groups) {
    EXPECT_TRUE(has_expectation(*stages, Kind::StructureCollapseObserved, group.name))
        << group.name.toStdString() << " must be seen coming down, not vanishing";
    EXPECT_TRUE(has_expectation(*stages, Kind::GroupDestroyed, group.name));
  }

  auto const* repair =
      S::find_definition(QString::fromLatin1(S::k_structure_repair_id));
  ASSERT_NE(repair, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*repair).empty());
  EXPECT_TRUE(
      has_expectation(*repair, Kind::StructureRepairObserved, QStringLiteral("home")));

  auto const* dismantle =
      S::find_definition(QString::fromLatin1(S::k_structure_dismantle_id));
  ASSERT_NE(dismantle, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*dismantle).empty());
  EXPECT_TRUE(has_expectation(
      *dismantle, Kind::StructureDismantleObserved, QStringLiteral("home")));
  EXPECT_FALSE(has_expectation(*dismantle, Kind::StructureCollapseObserved))
      << "a dismantled building is taken apart, not knocked down";

  auto const* construction =
      S::find_definition(QString::fromLatin1(S::k_structure_construction_id));
  ASSERT_NE(construction, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*construction).empty());
  EXPECT_TRUE(has_expectation(*construction, Kind::OwnerCompletesConstruction));
}

TEST(ArenaScenariosTest, RetargetScenarioChecksBothAmmunitionTypes) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_catapult_ammunition_retarget_id));
  ASSERT_NE(scenario, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*scenario).empty());

  using Kind = Arena::ArenaExpectationKind;
  EXPECT_TRUE(has_expectation(*scenario,
                              Kind::FlamingProjectileObserved,
                              QStringLiteral("swing_catapult"),
                              QStringLiteral("swing_barracks")));
  EXPECT_TRUE(has_expectation(*scenario,
                              Kind::NoFlamingProjectileObserved,
                              QStringLiteral("swing_catapult"),
                              QStringLiteral("swing_infantry")));

  auto const retarget = std::find_if(
      scenario->steps.begin(), scenario->steps.end(), [](auto const& step) {
        return step.target_group == QStringLiteral("swing_infantry") &&
               step.command == Arena::ScenarioCommandKind::Attack;
      });
  ASSERT_NE(retarget, scenario->steps.end());
  EXPECT_GT(retarget->trigger.time_seconds, 0.0F);
}

TEST(ArenaScenariosTest, FormationPromoScenariosDriveTheArmyFormationLayer) {
  using Intent = Game::Formation::ArmyFormationIntent;
  for (auto const* id :
       {"promo_rome_iron_line", "promo_carthage_crescent", "promo_rome_hill_drill"}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << id;

    EXPECT_GT(scenario->arena_floor_half_extent, 30.0F)
        << id << " manoeuvres an army and needs more than a duelling floor";

    std::set<QString> group_names;
    int soldiers = 0;
    for (auto const& group : scenario->groups) {
      group_names.insert(group.name);
      soldiers += group.count * std::max(1, group.individuals_per_unit);
    }
    EXPECT_GE(soldiers, 300) << id << " does not field an army";

    std::set<Intent> intents;
    for (auto const& step : scenario->steps) {
      if (step.command != Arena::ScenarioCommandKind::FormArmy) {
        continue;
      }
      intents.insert(step.formation.intent);
      EXPECT_FALSE(step.formation.groups.isEmpty())
          << id << " step " << step.name.toStdString() << " forms nobody";
      for (auto const& member : step.formation.groups) {
        EXPECT_TRUE(group_names.contains(member))
            << id << " forms unknown group " << member.toStdString();
      }
    }
    EXPECT_GE(intents.size(), 3U)
        << id << " shows too little of the formation vocabulary";
  }
}
