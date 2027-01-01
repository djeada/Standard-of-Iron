#include <QSet>
#include <QStringList>

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "game/core/component.h"
#include "game/core/component_gameplay.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/nation_registry.h"
#include "game/units/spawn_type.h"
#include "tests/tools/arena_scenario_runner/runner_support.h"
#include "tools/arena/arena_scenarios.h"

namespace TestSupport::ArenaRunner {

TEST(ArenaScenarioDefinitionTest, EntireLocalCatalogIsValidAndUniquelyAddressable) {
  QSet<QString> ids;
  ASSERT_GE(Arena::Scenarios::definitions().size(), 20U);
  for (auto const& scenario : Arena::Scenarios::definitions()) {
    {
      auto const problems = Arena::validate_scenario(scenario);
      std::string detail;
      for (auto const& problem : problems) {
        detail += " [" + problem.field.toStdString() + ": " +
                  problem.message.toStdString() + "]";
      }
      EXPECT_TRUE(problems.empty()) << scenario.id.toStdString() << detail;
    }
    EXPECT_FALSE(ids.contains(scenario.id)) << scenario.id.toStdString();
    ids.insert(scenario.id);
    EXPECT_EQ(Arena::Scenarios::find_definition(scenario.id), &scenario);
  }
}

TEST(ArenaScenarioDefinitionTest, CatalogIncludesRealBattlefieldRegressionCases) {
  for (auto const* id : {Arena::Scenarios::k_three_swords_vs_two_spears_id,
                         Arena::Scenarios::k_spear_walk_contact_id,
                         Arena::Scenarios::k_archer_stability_id,
                         Arena::Scenarios::k_archer_melee_lock_id,
                         Arena::Scenarios::k_flank_ambush_id,
                         Arena::Scenarios::k_reserve_release_id,
                         Arena::Scenarios::k_bot_skirmish_id}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    EXPECT_FALSE(scenario->steps.empty());
    EXPECT_FALSE(scenario->expectations.empty());
  }
}

TEST(ArenaScenarioDefinitionTest, RenderContinuityScenarioExercisesUltraPolicy) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_render_continuity_id));
  ASSERT_NE(scenario, nullptr);
  EXPECT_FALSE(scenario->force_full_creature_lod);
  EXPECT_EQ(scenario->graphics_quality, Render::GraphicsQuality::Ultra);
  EXPECT_TRUE(scenario->collect_animation_diagnostics);
  EXPECT_TRUE(scenario->suppress_ui_overlays);
  EXPECT_GE(scenario->groups.size(), 8U);

  EXPECT_NE(std::find_if(scenario->expectations.begin(),
                         scenario->expectations.end(),
                         [](auto const& expectation) {
                           return expectation.kind ==
                                  Arena::ArenaExpectationKind::NoFullscreenFlash;
                         }),
            scenario->expectations.end());
  for (auto const& group : scenario->groups) {
    EXPECT_NE(std::find_if(
                  scenario->expectations.begin(),
                  scenario->expectations.end(),
                  [&](auto const& expectation) {
                    return expectation.kind ==
                               Arena::ArenaExpectationKind::NoRenderVisibilityChurn &&
                           expectation.group == group.name;
                  }),
              scenario->expectations.end())
        << group.name.toStdString();
    EXPECT_NE(
        std::find_if(scenario->expectations.begin(),
                     scenario->expectations.end(),
                     [&](auto const& expectation) {
                       return expectation.kind ==
                                  Arena::ArenaExpectationKind::FullCreatureDetailOnly &&
                              expectation.group == group.name;
                     }),
        scenario->expectations.end())
        << group.name.toStdString();
  }
}

TEST(ArenaScenarioDefinitionTest, BattlefieldScenariosUseNationFormationProfiles) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_spear_walk_contact_id));
  ASSERT_NE(scenario, nullptr);
  ASSERT_EQ(scenario->groups.size(), 2U);
  EXPECT_EQ(scenario->groups[0].individuals_per_unit, 0);
  EXPECT_EQ(scenario->groups[1].individuals_per_unit, 0);
}

TEST(ArenaScenarioDefinitionTest, WaterShowcaseOwnsDistinctRiverAndLakeGeometry) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_water_showcase_id));
  ASSERT_NE(scenario, nullptr);
  ASSERT_EQ(scenario->rivers.size(), 1U);
  ASSERT_EQ(scenario->lakes.size(), 1U);
  EXPECT_GT(scenario->rivers.front().width, 0.0F);
  EXPECT_GT(scenario->lakes.front().width, scenario->lakes.front().depth);
}

TEST(ArenaScenarioDefinitionTest, SettlementScenariosOwnHistoricalBuildingProfiles) {
  auto const* roman = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_roman_marching_camp_id));
  auto const* carthage = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_carthage_trade_town_id));
  ASSERT_NE(roman, nullptr);
  ASSERT_NE(carthage, nullptr);

  auto verify = [](auto const& scenario, Game::Systems::NationID nation) {
    int building_groups = 0;
    for (auto const& group : scenario.groups) {
      if (!group.spawn_type.has_value() ||
          !Game::Units::is_building_spawn(*group.spawn_type)) {
        continue;
      }
      ++building_groups;
      EXPECT_EQ(group.nation_id, nation);
    }
    EXPECT_GE(building_groups, 5);
  };
  verify(*roman, Game::Systems::NationID::RomanRepublic);
  verify(*carthage, Game::Systems::NationID::Carthage);
}

TEST(ArenaScenarioDefinitionTest, FortificationShowcasesContainWallsTowersAndGateRuns) {
  auto verify = [](const char* id, Game::Systems::NationID nation) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr);

    int wall_groups = 0;
    int wall_segments = 0;
    int tower_groups = 0;
    for (auto const& group : scenario->groups) {
      if (!group.spawn_type.has_value()) {
        continue;
      }
      EXPECT_EQ(group.nation_id, nation);
      if (*group.spawn_type == Game::Units::SpawnType::WallSegment) {
        ++wall_groups;
        wall_segments += group.count;
      } else if (*group.spawn_type == Game::Units::SpawnType::DefenseTower) {
        ++tower_groups;
      }
    }

    EXPECT_GE(wall_groups, 5);
    EXPECT_GE(wall_segments, 30);
    EXPECT_GE(tower_groups, 6);
    EXPECT_TRUE(scenario->suppress_ui_overlays);
  };

  verify(Arena::Scenarios::k_roman_fortification_showcase_id,
         Game::Systems::NationID::RomanRepublic);
  verify(Arena::Scenarios::k_carthage_fortification_showcase_id,
         Game::Systems::NationID::Carthage);
}

TEST(ArenaScenarioDefinitionTest, RejectsDuplicateAndUnknownGroupReferences) {
  auto scenario = minimal_definition();
  scenario.groups[1].name = scenario.groups[0].name;
  scenario.steps[0].target_group = QStringLiteral("missing");
  auto const errors = Arena::validate_scenario(scenario);
  EXPECT_GE(errors.size(), 2U);
}

TEST(ArenaScenarioRunnerTest, SpawnsNamedGroupsAndUsesProductionAttackCommandShape) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  ASSERT_EQ(runner.group_entities(QStringLiteral("blue")).size(), 2U);
  ASSERT_EQ(runner.group_entities(QStringLiteral("red")).size(), 1U);

  auto const target_id = runner.group_entities(QStringLiteral("red")).front();
  for (auto const attacker_id : runner.group_entities(QStringLiteral("blue"))) {
    auto* entity = world.get_entity(attacker_id);
    auto const* target = entity->get_component<Engine::Core::AttackTargetComponent>();
    ASSERT_NE(target, nullptr);
    EXPECT_EQ(target->target_id, target_id);
  }
}

TEST(ArenaScenarioRunnerTest, PromotionPreservesMeasuredMeleeDamage) {
  for (int const damage : {0, 10}) {
    Engine::Core::World world;
    auto scenario = minimal_definition();
    scenario.expectations = {
        {Arena::ArenaExpectationKind::GroupHealthReduced, QStringLiteral("blue")}};
    scenario.expectations.front().threshold = 10.0F;
    Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
    ASSERT_TRUE(runner.start());
    auto const id = runner.group_entities(QStringLiteral("blue")).front();
    auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    ASSERT_NE(unit, nullptr);
    unit->max_health = 115;
    unit->health = damage == 0 ? 115 : 104;
    while (!runner.finished()) {
      runner.update(0.1F);
    }
    EXPECT_EQ(runner.report().passed(), damage > 0)
        << runner.report().summary().toStdString();
  }
}

} // namespace TestSupport::ArenaRunner
