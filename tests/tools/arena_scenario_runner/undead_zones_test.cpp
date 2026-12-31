#include <QStringList>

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
#include "game/systems/default_content.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/undead_awakening_system.h"
#include "game/units/spawn_type.h"
#include "tests/tools/arena_scenario_runner/runner_support.h"
#include "tools/arena/arena_scenarios.h"

namespace TestSupport::ArenaRunner {

namespace {

constexpr int k_guardian_owner_id = 99;

auto undead_zone_definition() -> Arena::ArenaScenarioDefinition {
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.duration_seconds = 10.0F;

  Game::Map::UndeadZone zone;
  zone.id = QStringLiteral("crypt");
  zone.anchor_type = Game::Map::WorldProp::Type::MagicShrine;
  zone.radius = 6.0F;
  zone.owner_id = k_guardian_owner_id;
  zone.team_id = k_guardian_owner_id;
  zone.awaken_on = {QStringLiteral("unit_enters_radius")};
  Game::Map::UndeadWave wave;
  wave.trigger = QStringLiteral("initial");
  wave.units.push_back({Game::Units::SpawnType::SkeletonSwordsman, 2});
  zone.waves.push_back(wave);
  scenario.undead_zones = {zone};
  return scenario;
}

auto spawn_guardian(Engine::Core::World& world) -> Engine::Core::UnitComponent* {
  auto* entity = world.create_entity();
  entity->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit = entity->add_component<Engine::Core::UnitComponent>();
  unit->owner_id = k_guardian_owner_id;
  unit->spawn_type = Game::Units::SpawnType::SkeletonSwordsman;
  unit->health = 100;
  unit->max_health = 100;
  return unit;
}

class UndeadZoneWorld {
public:
  explicit UndeadZoneWorld(const Arena::ArenaScenarioDefinition& scenario) {
    auto& owners = Game::Systems::OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Player");
    owners.set_owner_team(1, 1);
    owners.set_local_player_id(1);

    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);
    nations.set_player_nation(1, Game::Systems::NationID::RomanRepublic);

    Game::Systems::BuildingCollisionRegistry::instance().clear();

    m_map.coordSystem = Game::Map::CoordSystem::World;
    m_map.grid.width = 64;
    m_map.grid.height = 64;
    m_map.grid.tile_size = 1.0F;
    m_map.undead_zones = scenario.undead_zones;
    Game::Map::TerrainService::instance().initialize(m_map);

    auto& session = Game::Session::SessionContext::active();
    m_world.add_system(std::make_unique<Game::Systems::UndeadAwakeningSystem>(
        Game::Systems::UndeadAwakeningSystem::Services{.terrain = session.terrain(),
                                                       .owners = session.owners(),
                                                       .nations = session.nations(),
                                                       .stats = session.stats(),
                                                       .economy = session.economy()}));
    undead().configure(m_map);
  }

  ~UndeadZoneWorld() {
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }

  UndeadZoneWorld(const UndeadZoneWorld&) = delete;
  UndeadZoneWorld(UndeadZoneWorld&&) = delete;
  auto operator=(const UndeadZoneWorld&) -> UndeadZoneWorld& = delete;
  auto operator=(UndeadZoneWorld&&) -> UndeadZoneWorld& = delete;

  [[nodiscard]] auto world() -> Engine::Core::World& { return m_world; }
  [[nodiscard]] auto undead() -> Game::Systems::UndeadAwakeningSystem& {
    return *m_world.get_system<Game::Systems::UndeadAwakeningSystem>();
  }

  void run(Arena::ArenaScenarioRunner& runner) {
    while (!runner.finished()) {
      m_world.update(0.1F);
      runner.update(0.1F);
    }
  }

private:
  Engine::Core::World m_world;
  Game::Map::MapDefinition m_map;
};

} // namespace

TEST(ArenaScenarioRunnerTest, UndeadZoneExpectationsRequireAZoneReference) {
  auto scenario = undead_zone_definition();
  scenario.expectations = {{Arena::ArenaExpectationKind::UndeadZoneAwakened}};
  EXPECT_FALSE(Arena::validate_scenario(scenario).empty());

  scenario.expectations.front().zone_id = QStringLiteral("not_a_zone");
  EXPECT_FALSE(Arena::validate_scenario(scenario).empty());

  scenario.expectations.front().zone_id = QStringLiteral("crypt");
  EXPECT_TRUE(Arena::validate_scenario(scenario).empty());
}

TEST(ArenaScenarioRunnerTest, UndeadZoneAwakensOnlyAfterTheDormantWindow) {
  Engine::Core::World world;
  auto scenario = undead_zone_definition();
  Arena::ArenaExpectation dormant;
  dormant.kind = Arena::ArenaExpectationKind::UndeadZoneDormantBefore;
  dormant.zone_id = QStringLiteral("crypt");
  dormant.end_seconds = 3.0F;
  Arena::ArenaExpectation awakened;
  awakened.kind = Arena::ArenaExpectationKind::UndeadZoneAwakened;
  awakened.zone_id = QStringLiteral("crypt");
  awakened.threshold = 2.0F;
  scenario.expectations = {dormant, awakened};

  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  for (int step = 0; step < 40; ++step) {
    runner.update(0.1F);
  }
  spawn_guardian(world);
  spawn_guardian(world);
  while (!runner.finished()) {
    runner.update(0.1F);
  }

  EXPECT_TRUE(runner.report().passed()) << runner.report().summary().toStdString();
}

TEST(ArenaScenarioRunnerTest, UndeadZoneThatSpawnsInsideTheDormantWindowFails) {
  Engine::Core::World world;
  auto scenario = undead_zone_definition();
  Arena::ArenaExpectation dormant;
  dormant.kind = Arena::ArenaExpectationKind::UndeadZoneDormantBefore;
  dormant.zone_id = QStringLiteral("crypt");
  dormant.end_seconds = 3.0F;
  scenario.expectations = {dormant};

  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  spawn_guardian(world);
  while (!runner.finished()) {
    runner.update(0.1F);
  }

  EXPECT_FALSE(runner.report().passed());
  EXPECT_TRUE(
      contains_code(runner.report(), QStringLiteral("undead_zone_woke_too_early")));
}

TEST(ArenaScenarioRunnerTest, UndeadZoneThatNeverSpawnsFailsTheAwakeningContract) {
  Engine::Core::World world;
  auto scenario = undead_zone_definition();
  Arena::ArenaExpectation awakened;
  awakened.kind = Arena::ArenaExpectationKind::UndeadZoneAwakened;
  awakened.zone_id = QStringLiteral("crypt");
  scenario.expectations = {awakened};

  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  while (!runner.finished()) {
    runner.update(0.1F);
  }

  EXPECT_FALSE(runner.report().passed());
  EXPECT_TRUE(
      contains_code(runner.report(), QStringLiteral("undead_zone_never_awakened")));
}

TEST(ArenaScenarioRunnerTest, UndeadZoneIsClearedOnlyWhenEveryGuardianIsDead) {
  Engine::Core::World world;
  auto scenario = undead_zone_definition();
  Arena::ArenaExpectation cleared;
  cleared.kind = Arena::ArenaExpectationKind::UndeadZoneCleared;
  cleared.zone_id = QStringLiteral("crypt");
  scenario.expectations = {cleared};

  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  auto* first = spawn_guardian(world);
  auto* second = spawn_guardian(world);
  runner.update(0.1F);

  first->health = 0;
  for (int step = 0; step < 40; ++step) {
    runner.update(0.1F);
  }
  ASSERT_FALSE(runner.finished());

  second->health = 0;
  while (!runner.finished()) {
    runner.update(0.1F);
  }

  EXPECT_TRUE(runner.report().passed()) << runner.report().summary().toStdString();
}

TEST(ArenaScenarioRunnerTest, UndeadZoneWithSurvivingGuardiansIsNotCleared) {
  Engine::Core::World world;
  auto scenario = undead_zone_definition();
  Arena::ArenaExpectation cleared;
  cleared.kind = Arena::ArenaExpectationKind::UndeadZoneCleared;
  cleared.zone_id = QStringLiteral("crypt");
  scenario.expectations = {cleared};

  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  spawn_guardian(world);
  while (!runner.finished()) {
    runner.update(0.1F);
  }

  EXPECT_FALSE(runner.report().passed());
  EXPECT_TRUE(
      contains_code(runner.report(), QStringLiteral("undead_zone_not_cleared")));
}

TEST(ArenaScenarioRunnerTest, ZoneShrineStandsWithoutAnAuthoredProp) {
  auto scenario = undead_zone_definition();
  Arena::ArenaExpectation stands;
  stands.kind = Arena::ArenaExpectationKind::UndeadZoneShrineStands;
  stands.zone_id = QStringLiteral("crypt");
  scenario.expectations = {stands};

  UndeadZoneWorld fixture(scenario);
  Arena::ArenaScenarioRunner runner(
      fixture.world(), make_entity_host(fixture.world()), scenario);
  ASSERT_TRUE(runner.start());
  fixture.run(runner);

  EXPECT_TRUE(runner.report().passed()) << runner.report().summary().toStdString();
  EXPECT_NE(fixture.undead().anchor_entity(QStringLiteral("crypt")), 0U);
}

TEST(ArenaScenarioRunnerTest, RazingTheZoneShrineSatisfiesTheDestructionContract) {
  auto scenario = undead_zone_definition();
  Arena::ArenaExpectation destroyed;
  destroyed.kind = Arena::ArenaExpectationKind::UndeadZoneShrineDestroyed;
  destroyed.zone_id = QStringLiteral("crypt");
  scenario.expectations = {destroyed};

  Arena::ArenaScenarioStep raze;
  raze.trigger = {Arena::ScenarioTriggerKind::AtTime, 2.0F};
  raze.command = Arena::ScenarioCommandKind::ApplyDamage;
  raze.zone_id = QStringLiteral("crypt");
  raze.value = 100000;
  scenario.steps = {raze};
  ASSERT_TRUE(Arena::validate_scenario(scenario).empty());

  UndeadZoneWorld fixture(scenario);
  Arena::ArenaScenarioRunner runner(
      fixture.world(), make_entity_host(fixture.world()), scenario);
  ASSERT_TRUE(runner.start());
  fixture.run(runner);

  EXPECT_TRUE(runner.report().passed()) << runner.report().summary().toStdString();
}

TEST(ArenaScenarioRunnerTest, AShrineThatStandsFailsTheDestructionContract) {
  auto scenario = undead_zone_definition();
  Arena::ArenaExpectation destroyed;
  destroyed.kind = Arena::ArenaExpectationKind::UndeadZoneShrineDestroyed;
  destroyed.zone_id = QStringLiteral("crypt");
  scenario.expectations = {destroyed};

  UndeadZoneWorld fixture(scenario);
  Arena::ArenaScenarioRunner runner(
      fixture.world(), make_entity_host(fixture.world()), scenario);
  ASSERT_TRUE(runner.start());
  fixture.run(runner);

  EXPECT_FALSE(runner.report().passed());
  EXPECT_TRUE(
      contains_code(runner.report(), QStringLiteral("undead_zone_shrine_survived")));
}

TEST(ArenaScenarioRunnerTest, ReloadingZoneStateKeepsTheShrineItAlreadyPlanted) {
  auto scenario = undead_zone_definition();
  Arena::ArenaExpectation stands;
  stands.kind = Arena::ArenaExpectationKind::UndeadZoneShrineStands;
  stands.zone_id = QStringLiteral("crypt");
  scenario.expectations = {stands};

  Arena::ArenaScenarioStep reload;
  reload.trigger = {Arena::ScenarioTriggerKind::AtTime, 2.0F};
  reload.command = Arena::ScenarioCommandKind::ReloadUndeadZoneState;
  scenario.steps = {reload};
  ASSERT_TRUE(Arena::validate_scenario(scenario).empty());

  UndeadZoneWorld fixture(scenario);
  Arena::ArenaScenarioRunner runner(
      fixture.world(), make_entity_host(fixture.world()), scenario);
  ASSERT_TRUE(runner.start());
  fixture.world().update(0.1F);
  runner.update(0.1F);
  const Engine::Core::EntityID shrine_before =
      fixture.undead().anchor_entity(QStringLiteral("crypt"));
  ASSERT_NE(shrine_before, 0U);

  fixture.run(runner);

  EXPECT_EQ(fixture.undead().anchor_entity(QStringLiteral("crypt")), shrine_before);
  EXPECT_TRUE(runner.report().passed()) << runner.report().summary().toStdString();
}

TEST(ArenaScenarioRunnerTest, StepsRejectAnUnknownUndeadZoneReference) {
  auto scenario = undead_zone_definition();
  Arena::ArenaScenarioStep raze;
  raze.trigger = {Arena::ScenarioTriggerKind::AtTime, 1.0F};
  raze.command = Arena::ScenarioCommandKind::ApplyDamage;
  raze.zone_id = QStringLiteral("not_a_zone");
  raze.value = 10;
  scenario.steps = {raze};

  EXPECT_FALSE(Arena::validate_scenario(scenario).empty());
}

} // namespace TestSupport::ArenaRunner
