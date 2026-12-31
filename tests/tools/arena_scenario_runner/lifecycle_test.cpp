#include <QFile>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QTemporaryDir>

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "game/core/component.h"
#include "game/core/component_economy.h"
#include "game/core/component_gameplay.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/commander_system.h"
#include "game/systems/default_content.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/projectile_system.h"
#include "game/systems/undead_awakening_system.h"
#include "game/units/spawn_type.h"
#include "tests/tools/arena_scenario_runner/runner_support.h"
#include "tools/arena/arena_scenarios.h"

namespace TestSupport::ArenaRunner {

TEST(ArenaScenarioRunnerTest, CancellationStopsCommandsAndValidationButKeepsTheWorld) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.steps.front().trigger.time_seconds = 0.5F;
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  runner.update(0.1F);
  runner.observe_rendered_frame(4.0);
  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto const frames = runner.report().rendered_frames;
  auto const events = runner.events().size();

  runner.cancel();
  auto const digest = runner.report().world_digest;
  world.try_get<Engine::Core::UnitComponent>(entity_id)->health -= 1;
  runner.update(2.0F);
  runner.observe_rendered_frame(1000.0);
  runner.cancel();

  EXPECT_TRUE(runner.finished());
  EXPECT_TRUE(runner.report().cancelled);
  EXPECT_FALSE(runner.report().passed());
  EXPECT_TRUE(runner.report().issues.empty());
  EXPECT_FLOAT_EQ(runner.elapsed_seconds(), 0.1F);
  EXPECT_EQ(runner.report().rendered_frames, frames);
  EXPECT_EQ(runner.events().size(), events);
  EXPECT_EQ(runner.report().world_digest, digest);
  ASSERT_NE(world.get_entity(entity_id), nullptr);
  EXPECT_EQ(world.try_get<Engine::Core::AttackTargetComponent>(entity_id), nullptr);

  QTemporaryDir artifacts;
  ASSERT_TRUE(artifacts.isValid());
  ASSERT_TRUE(runner.write_artifacts(artifacts.path()));
  QFile file(artifacts.filePath(QStringLiteral("report.json")));
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  auto const report = QJsonDocument::fromJson(file.readAll()).object();
  EXPECT_TRUE(report.value(QStringLiteral("cancelled")).toBool());
  EXPECT_FALSE(report.value(QStringLiteral("completed")).toBool());
  EXPECT_FALSE(report.value(QStringLiteral("passed")).toBool());
}

TEST(ArenaScenarioRunnerTest, CancellationPreservesAnAlreadyCompletedReport) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  runner.update(2.0F);
  ASSERT_TRUE(runner.finished());
  auto const summary = runner.report().summary();
  runner.cancel();
  EXPECT_FALSE(runner.report().cancelled);
  EXPECT_EQ(runner.report().summary(), summary);
}

TEST(ArenaScenarioRunnerTest, EventTriggerCanApplyScriptedEdgeCaseDamage) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  Arena::ArenaScenarioStep damage;
  damage.trigger.kind = Arena::ScenarioTriggerKind::GroupEnteredArea;
  damage.trigger.group = QStringLiteral("blue");
  damage.trigger.position = QVector3D(-2.0F, 0.0F, 0.0F);
  damage.trigger.distance = 2.0F;
  damage.command = Arena::ScenarioCommandKind::ApplyDamage;
  damage.group = QStringLiteral("blue");
  damage.value = 10;
  scenario.steps.push_back(damage);

  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  for (auto const entity_id : runner.group_entities(QStringLiteral("blue"))) {
    auto const* unit =
        world.get_entity(entity_id)->get_component<Engine::Core::UnitComponent>();
    ASSERT_NE(unit, nullptr);
    EXPECT_EQ(unit->health, 90);
  }
}

TEST(ArenaScenarioRunnerTest, CommanderAuraScenarioObservesActivationRadiusAndExpiry) {
  Engine::Core::World world;
  world.add_system(std::make_unique<Game::Systems::CommanderSystem>());
  auto const* catalog_scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_commander_aura_pulse_id));
  ASSERT_NE(catalog_scenario, nullptr);
  auto scenario = *catalog_scenario;
  scenario.expectations.erase(
      std::remove_if(scenario.expectations.begin(),
                     scenario.expectations.end(),
                     [](auto const& expectation) {
                       return expectation.kind ==
                                  Arena::ArenaExpectationKind::GroupIsRendered ||
                              expectation.kind ==
                                  Arena::ArenaExpectationKind::FrameBudget;
                     }),
      scenario.expectations.end());

  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  for (int tick = 0; tick < 60 && !runner.finished(); ++tick) {
    world.update(0.1F);
    runner.update(0.1F);
  }
  ASSERT_TRUE(runner.finished());
  EXPECT_TRUE(runner.report().passed()) << runner.report().summary().toStdString();
}

TEST(ArenaScenarioRunnerTest, ReloadRemovesArrowsInFlightAndOnTheGround) {
  Engine::Core::World world;
  world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* shots = world.get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(shots, nullptr);
  auto shoot = [&] {
    shots->spawn_arrow({0.0F, 1.0F, 0.0F}, {0.0F, 0.0F, 2.0F}, {}, 40.0F);
  };
  shoot();
  shots->update(&world, 0.2F);
  shoot();
  shots->publish_render_views(&world);
  ASSERT_FALSE(shots->projectiles().empty());
  ASSERT_FALSE(shots->impacts().empty());
  ASSERT_FALSE(world.render_effects_frame().spent_projectiles.empty());

  Arena::destroy_remaining_gameplay_entities(world);
  EXPECT_TRUE(shots->projectiles().empty());
  EXPECT_TRUE(shots->impacts().empty());
  EXPECT_TRUE(shots->spent_projectiles().empty());
  EXPECT_TRUE(world.render_effects_frame().spent_projectiles.empty());
  EXPECT_TRUE(world.render_effects_frame().projectile_impacts.empty());
  EXPECT_TRUE(world.render_effects_frame().projectiles.empty());
}

TEST(ArenaScenarioRunnerTest, ReloadKeepsTheSameFormationSeedAfterCasualties) {
  Engine::Core::World world;
  auto spawn = [&] {
    auto* unit = world.create_entity();
    unit->add_component<Engine::Core::UnitComponent>()->owner_id = 1;
    return unit;
  };
  auto* first = spawn();
  const auto id = first->get_id();
  const auto seed = Game::Systems::FormationCombat::formation_seed(*first);
  spawn();
  world.destroy_entity(id);
  EXPECT_EQ(Arena::destroy_remaining_gameplay_entities(world), 1U);

  auto* next = spawn();
  EXPECT_FALSE(world.is_alive(id));
  EXPECT_EQ(Game::Systems::FormationCombat::formation_seed(*next), seed);
}

TEST(ArenaScenarioRunnerTest, ReloadSweepsEntitiesTheGameCreatedOnItsOwn) {

  Engine::Core::World world;
  auto* raised_home = world.create_entity();
  auto* home_unit = raised_home->add_component<Engine::Core::UnitComponent>();
  home_unit->spawn_type = Game::Units::SpawnType::Home;
  raised_home->add_component<Engine::Core::BuildingComponent>();
  auto* wall_site = world.create_entity();
  wall_site->add_component<Engine::Core::WallConstructionSiteComponent>();
  auto* embers = world.create_entity();
  embers->add_component<Engine::Core::FirePatchComponent>();
  auto* scenery = world.create_entity();
  const Engine::Core::EntityID raised_id = raised_home->get_id();
  const Engine::Core::EntityID site_id = wall_site->get_id();
  const Engine::Core::EntityID embers_id = embers->get_id();
  const Engine::Core::EntityID scenery_id = scenery->get_id();

  EXPECT_EQ(Arena::destroy_remaining_gameplay_entities(world), 3U);

  EXPECT_EQ(world.get_entity(raised_id), nullptr);
  EXPECT_EQ(world.get_entity(site_id), nullptr);
  EXPECT_EQ(world.get_entity(embers_id), nullptr);
  EXPECT_NE(world.get_entity(scenery_id), nullptr)
      << "reloading a scenario should preserve persistent scenery";
  EXPECT_EQ(Arena::destroy_remaining_gameplay_entities(world), 0U);
}

} // namespace TestSupport::ArenaRunner
