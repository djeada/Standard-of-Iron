#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStringList>
#include <QTemporaryDir>

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "animation/clip_manifest.h"
#include "game/core/component.h"
#include "game/core/component_economy.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/weapon_trace.h"
#include "game/systems/commander_system.h"
#include "game/systems/default_content.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/projectile_system.h"
#include "game/systems/undead_awakening_system.h"
#include "game/units/spawn_type.h"
#include "render/creature/combat_animation_diagnostics.h"
#include "render/creature/humanoid/runtime/instance_state.h"
#include "tools/arena/arena_scenario.h"
#include "tools/arena/arena_scenarios.h"

namespace {

auto make_entity_host(Engine::Core::World& world) -> Arena::ArenaScenarioHost {
  Arena::ArenaScenarioHost host;
  host.spawn_unit = [&world](const Arena::ArenaScenarioGroup& group,
                             const QVector3D& position) {
    auto* entity = world.create_entity();
    entity->add_component<Engine::Core::TransformComponent>(
        position.x(), position.y(), position.z());
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    unit->owner_id = group.owner_id;
    unit->spawn_type = Game::Units::spawn_typeFromTroopType(group.troop_type);
    unit->health = group.health_override > 0 ? group.health_override : 100;
    unit->max_health = group.max_health_override > 0 ? group.max_health_override : 100;
    entity->add_component<Engine::Core::MovementComponent>();
    entity->add_component<Engine::Core::AttackComponent>();
    if (Game::Units::is_commander_troop(group.troop_type)) {
      entity->add_component<Engine::Core::CommanderComponent>();
    }
    return entity->get_id();
  };
  host.find_unit = [](Engine::Core::EntityID) -> Game::Units::Unit* {
    return nullptr;
  };
  host.set_camera = [](const auto&, const auto&) {
  };
  host.set_force_full_creature_lod = [](bool) {
  };
  return host;
}

auto minimal_definition() -> Arena::ArenaScenarioDefinition {
  Arena::ArenaScenarioDefinition scenario;
  scenario.id = QStringLiteral("runner_test");
  scenario.label = QStringLiteral("Runner Test");
  scenario.duration_seconds = 1.0F;
  scenario.groups = {{QStringLiteral("blue"),
                      Game::Units::TroopType::Swordsman,
                      Game::Systems::NationID::RomanRepublic,
                      1,
                      2,
                      1,
                      QVector3D(-2.0F, 0.0F, 0.0F),
                      QVector3D(1.0F, 0.0F, 0.0F)},
                     {QStringLiteral("red"),
                      Game::Units::TroopType::Spearman,
                      Game::Systems::NationID::Carthage,
                      2,
                      1,
                      1,
                      QVector3D(2.0F, 0.0F, 0.0F)}};
  Arena::ArenaScenarioStep attack;
  attack.trigger = {Arena::ScenarioTriggerKind::AtTime, 0.0F};
  attack.command = Arena::ScenarioCommandKind::Attack;
  attack.group = QStringLiteral("blue");
  attack.target_group = QStringLiteral("red");
  scenario.steps = {attack};
  scenario.expectations = {{Arena::ArenaExpectationKind::NoRootTeleport}};
  return scenario;
}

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

auto issue_codes(const Arena::ArenaScenarioReport& report) -> std::vector<QString> {
  std::vector<QString> codes;
  codes.reserve(report.issues.size());
  for (auto const& issue : report.issues) {
    codes.push_back(issue.code);
  }
  return codes;
}

auto contains_code(const Arena::ArenaScenarioReport& report,
                   const QString& code) -> bool {
  auto const codes = issue_codes(report);
  return std::find(codes.begin(), codes.end(), code) != codes.end();
}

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

TEST(ArenaScenarioRunnerTest, ABodyMayOnlyLieOverWhenItRollsOrClimbs) {
  using Animation::TraversalMove;
  for (auto const move : {TraversalMove::None,
                          TraversalMove::Leap,
                          TraversalMove::Tumble,
                          TraversalMove::Mantle}) {
    SCOPED_TRACE(static_cast<int>(move));
    Engine::Core::World world;
    auto scenario = minimal_definition();
    scenario.groups.resize(1);
    scenario.steps.clear();
    scenario.expectations = {
        {Arena::ArenaExpectationKind::NoUnexpectedFallPose, QStringLiteral("blue")}};
    Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
    ASSERT_TRUE(runner.start());

    auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
    auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
    diagnostics.set_enabled(true);
    diagnostics.begin_frame(1);
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.root_position = QVector3D(-2.0F, 0.0F, 0.0F);
    sample.root_up_y = 1.0F;
    sample.visual_state = Render::Profiling::SoldierVisualState::Idle;
    sample.animation_clip = Animation::humanoid_traversal_clip(move);
    diagnostics.record_soldier_sample(entity_id, sample);
    diagnostics.record_submitted_body_pose(entity_id, 0U, 0.1F, 0.55F);
    runner.observe_rendered_frame(4.0);

    auto const& issues = runner.report().issues;
    bool const has_fallen =
        std::any_of(issues.begin(), issues.end(), [](auto const& issue) {
          return issue.code == QStringLiteral("unexpected_fall_pose");
        });
    EXPECT_EQ(has_fallen, move == TraversalMove::None || move == TraversalMove::Leap);
    diagnostics.set_enabled(false);
  }
}

TEST(ArenaScenarioRunnerTest, IdleReviewRequiresAnInvertedHandstandSupportedAtTheSeat) {
  enum class Take {
    Correct,
    Upright,
    Detached,
    NoReturn
  };
  for (auto take : {Take::Correct, Take::Upright, Take::Detached, Take::NoReturn}) {
    SCOPED_TRACE(static_cast<int>(take));
    Engine::Core::World world;
    auto scenario = minimal_definition();
    scenario.groups.resize(1);
    auto& rider = scenario.groups.front();
    rider.count = 1;
    rider.troop_type = Game::Units::TroopType::HorseArcher;
    scenario.steps = {
        {.command = Arena::ScenarioCommandKind::ReviewAmbientIdle,
         .group = rider.name,
         .ambient_idle = Animation::HumanoidAmbientIdle::RidingHandstand}};
    scenario.expectations = {
        {Arena::ArenaExpectationKind::NoUnexpectedFallPose, rider.name}};
    Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
    ASSERT_TRUE(runner.start());
    auto const id = runner.group_entities(rider.name).front();
    world.ensure_render_snapshot();
    auto snapshot = world.acquire_render_snapshot();
    ASSERT_NE(snapshot, nullptr);
    auto* actor =
        snapshot->emplace<Render::Creature::HumanoidAnimationStateComponent>(id);
    ASSERT_NE(actor, nullptr);
    auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
    diagnostics.set_enabled(true);
    auto draw = [&](int frame, std::uint16_t clip, float up) {
      diagnostics.begin_frame(frame);
      Render::Profiling::SoldierAnimationDebugSample sample;
      sample.animation_clip = clip;
      sample.joint_sample_valid = true;
      sample.submitted_body_pose_valid = true;
      sample.submitted_body_up_y = up;
      sample.pelvis_world = {2.0F, 1.6F, 3.0F};
      sample.hand_l_world = {2.0F, 1.6F, take == Take::Detached ? 4.0F : 3.2F};
      diagnostics.record_soldier_sample(id, sample);
      runner.observe_rendered_frame(4.0);
    };
    draw(1, Animation::k_humanoid_riding_idle_bow_clip, 1.0F);
    EXPECT_EQ(actor->ambient_idle.stage, Animation::HumanoidAmbientStage::BlendIn);
    EXPECT_FLOAT_EQ(actor->ambient_idle.blend, 0.0F);
    EXPECT_FALSE(world.has<Render::Creature::HumanoidAnimationStateComponent>(id));
    draw(2,
         Animation::k_humanoid_riding_handstand_bow_clip,
         take == Take::Upright ? 1.0F : -1.0F);
    if (take != Take::NoReturn) {
      draw(3, Animation::k_humanoid_riding_idle_bow_clip, 1.0F);
    }
    diagnostics.set_enabled(false);
    runner.update(1.0F);
    EXPECT_EQ(runner.report().passed(), take == Take::Correct)
        << runner.report().summary().toStdString();
    if (take != Take::Correct) {
      ASSERT_FALSE(runner.report().issues.empty());
      EXPECT_EQ(runner.report().issues.front().code,
                take == Take::Detached ? QStringLiteral("handstand_missed_saddle")
                                       : QStringLiteral("idle_review_incomplete"));
    }
  }
}

TEST(ArenaScenarioRunnerTest, IdleReviewPrimesOnlyTheFirstSoldierInACompany) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  auto& group = scenario.groups.front();
  group.count = 1;
  group.individuals_per_unit = 3;
  scenario.steps = {{.command = Arena::ScenarioCommandKind::ReviewAmbientIdle,
                     .group = group.name,
                     .ambient_idle = Animation::HumanoidAmbientIdle::SitDown}};
  scenario.expectations.clear();
  EXPECT_TRUE(Arena::scenario_needs_animation_diagnostics(scenario));
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoUnexpectedFallPose, group.name}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  auto const id = runner.group_entities(group.name).front();
  world.ensure_render_snapshot();
  auto snapshot = world.acquire_render_snapshot();
  ASSERT_NE(snapshot, nullptr);
  auto* company =
      snapshot->emplace<Render::Humanoid::HumanoidInstanceStateComponent>(id);
  ASSERT_NE(company, nullptr);
  company->animation_states.resize(3);
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  for (int i : {1, 0, 2}) {
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = i;
    sample.animation_clip = Animation::k_humanoid_idle_clip;
    sample.joint_sample_valid = true;
    diagnostics.record_soldier_sample(id, sample);
  }
  runner.observe_rendered_frame(4.0);
  diagnostics.set_enabled(false);
  for (int i : {0, 1, 2}) {
    auto const& idle = company->animation_states[i].ambient_idle;
    EXPECT_EQ(idle.type,
              i == 0 ? Animation::HumanoidAmbientIdle::SitDown
                     : Animation::HumanoidAmbientIdle::None);
  }
}

TEST(ArenaScenarioRunnerTest, RenderProbeAllowsAuthoredEvadeRollToTurnBodyOver) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoUnexpectedFallPose, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.root_position = QVector3D(-2.0F, 0.0F, 0.0F);
  sample.root_up_y = -0.5F;
  sample.visual_state = Render::Profiling::SoldierVisualState::HitReaction;
  sample.is_hit_reacting = true;
  sample.hit_reaction_kind = Engine::Core::HitReactionKind::Evade;
  diagnostics.record_soldier_sample(entity_id, sample);
  diagnostics.record_submitted_body_pose(entity_id, 0U, -0.5F, 0.55F);
  runner.observe_rendered_frame(4.0);

  EXPECT_TRUE(runner.report().passed());
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsOverextendedAliveSoldierArm) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoLimbOverextension, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.root_position = QVector3D(-2.0F, 0.0F, 0.0F);
  sample.visual_state = Render::Profiling::SoldierVisualState::Attack;
  diagnostics.record_soldier_sample(entity_id, sample);
  diagnostics.record_submitted_body_pose(entity_id, 0U, 1.0F, 1.10F);
  runner.observe_rendered_frame(4.0);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code, QStringLiteral("limb_overextension"));
  diagnostics.set_enabled(false);
}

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

TEST(ArenaScenarioRunnerTest, HoldProbeDistinguishesKneelingAndStandingAttacks) {
  for (auto const clip :
       {std::optional<std::uint16_t>{},
        std::optional<std::uint16_t>{Animation::k_humanoid_attack_bow_clip},
        std::optional<std::uint16_t>{Animation::k_humanoid_hold_bow_attack_clip},
        std::optional<std::uint16_t>{Animation::k_humanoid_hold_spear_attack_clip}}) {
    SCOPED_TRACE(clip.value_or(0));
    Engine::Core::World world;
    auto scenario = minimal_definition();
    scenario.groups.resize(1);
    scenario.steps.clear();
    scenario.expectations = {
        {Arena::ArenaExpectationKind::HoldPoseMaintained, QStringLiteral("blue")}};
    Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
    ASSERT_TRUE(runner.start());
    auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
    auto* hold =
        world.get_entity(entity_id)->add_component<Engine::Core::HoldModeComponent>();
    hold->active = true;
    hold->kneel_entry_progress = 1.0F;

    auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
    diagnostics.set_enabled(true);
    diagnostics.begin_frame(1);
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.animation_state = Render::Creature::AnimationStateId::AttackRanged;
    sample.animation_clip = clip;
    sample.is_attacking = true;
    diagnostics.record_soldier_sample(entity_id, sample);
    runner.observe_rendered_frame(4.0);
    EXPECT_EQ(runner.report().passed(),
              clip.has_value() && Animation::is_humanoid_hold_attack_clip(*clip));
    diagnostics.set_enabled(false);
  }
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsAttackClipReplacingActiveHoldPose) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::HoldPoseMaintained, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto* entity = world.get_entity(entity_id);
  ASSERT_NE(entity, nullptr);
  auto* hold = entity->add_component<Engine::Core::HoldModeComponent>();
  ASSERT_NE(hold, nullptr);
  hold->active = true;
  hold->kneel_entry_progress = 1.0F;

  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.animation_state = Render::Creature::AnimationStateId::AttackSpear;
  sample.is_attacking = true;
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(4.0);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code, QStringLiteral("hold_pose_replaced"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsMissingIndicatorDuringMeleeLock) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {{Arena::ArenaExpectationKind::CombatIndicatorIsContinuous,
                            QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto* attack =
      world.get_entity(entity_id)->get_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = 99U;

  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  runner.observe_rendered_frame(0.5);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("missing_combat_indicator"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, HiddenIndicatorStillRequiresTheFightActivity) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {{Arena::ArenaExpectationKind::CombatIndicatorIsContinuous,
                            QStringLiteral("blue")}};
  auto host = make_entity_host(world);
  host.order_markers_visible_for_owner = [](int) {
    return false;
  };
  Arena::ArenaScenarioRunner runner(world, std::move(host), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto* entity = world.get_entity(entity_id);
  auto* attack = entity->get_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = 99U;
  auto* creature = entity->add_component<Engine::Core::CreaturePresentationComponent>();
  creature->snapshot_valid = true;
  creature->activity.kind = Game::Systems::ActivityKind::Attack;

  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  runner.observe_rendered_frame(0.5);
  EXPECT_TRUE(runner.report().passed());

  creature->activity.kind = Game::Systems::ActivityKind::Idle;
  diagnostics.begin_frame(2);
  runner.observe_rendered_frame(0.5);
  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("missing_combat_indicator"));
  diagnostics.set_enabled(false);
}

namespace {

auto formation_fight_issues(Engine::Core::FormationSoldierAction waiting_action,
                            bool combat_ready_stance,
                            std::uint32_t hit_frames = 0U,
                            Render::Profiling::SoldierAnimationDebugSample waiting = {})
    -> QStringList {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.duration_seconds = 5.0F;
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::AllLivingSoldiersFight, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  EXPECT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto* formation = world.get_entity(entity_id)
                        ->add_component<Engine::Core::FormationPresentationComponent>();
  formation->melee_ordered = true;
  formation->target_alive = true;
  for (std::uint16_t slot = 0; slot < 2U; ++slot) {
    Engine::Core::FormationSoldierPresentation soldier;
    soldier.slot_index = slot;
    soldier.alive = true;
    soldier.action = slot == 0U ? Engine::Core::FormationSoldierAction::MeleeEngaged
                                : waiting_action;
    formation->soldiers.push_back(soldier);
  }

  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  for (std::uint32_t frame = 1U; frame <= 8U; ++frame) {
    diagnostics.begin_frame(frame);
    Render::Profiling::SoldierAnimationDebugSample striker;
    striker.soldier_index = 0;
    striker.is_attacking = true;
    striker.animation_state = Render::Creature::AnimationStateId::AttackSword;
    diagnostics.record_soldier_sample(entity_id, striker);
    waiting.soldier_index = 1;
    waiting.is_hit_reacting = frame <= hit_frames;
    waiting.combat_ready_stance = combat_ready_stance && !waiting.is_hit_reacting;
    diagnostics.record_soldier_sample(entity_id, waiting);
    runner.observe_rendered_frame(1.0);
    runner.update(0.1F);
  }
  diagnostics.set_enabled(false);
  QStringList codes;
  for (auto const& issue : runner.report().issues) {
    codes << issue.code;
  }
  return codes;
}

} // namespace

TEST(ArenaScenarioRunnerTest, SoldiersWaitingOutOfReachMayStandInTheCombatReadyStance) {
  EXPECT_FALSE(
      formation_fight_issues(Engine::Core::FormationSoldierAction::MeleeReady, true)
          .contains(QStringLiteral("living_soldier_idle_in_fight")));
  EXPECT_FALSE(formation_fight_issues(
                   Engine::Core::FormationSoldierAction::MeleeReposition, true)
                   .contains(QStringLiteral("living_soldier_idle_in_fight")));
}

TEST(ArenaScenarioRunnerTest, AStrikerMayRecoverInTheReadyStanceAfterAHit) {
  EXPECT_FALSE(formation_fight_issues(
                   Engine::Core::FormationSoldierAction::MeleeEngaged, true, 2U)
                   .contains(QStringLiteral("living_soldier_idle_in_fight")));
  EXPECT_TRUE(formation_fight_issues(
                  Engine::Core::FormationSoldierAction::MeleeEngaged, false, 2U)
                  .contains(QStringLiteral("living_soldier_idle_in_fight")));
}

TEST(ArenaScenarioRunnerTest, MovingRanksMustActuallyShowTheStanceOnTheirArms) {
  using Action = Engine::Core::FormationSoldierAction;
  Render::Profiling::SoldierAnimationDebugSample step;
  step.locomotion_state = Render::Creature::MovementAnimationState::Walk;
  step.animation_state = Render::Creature::AnimationStateId::Walk;
  step.animation_clip = Animation::k_humanoid_walk_clip;
  auto const missed = [&](Action action) {
    return formation_fight_issues(action, false, 0U, step)
        .contains(QStringLiteral("living_soldier_idle_in_fight"));
  };
  EXPECT_TRUE(missed(Action::MeleeReady));
  step.upper_body_clip = Animation::k_humanoid_combat_ready_clip;
  step.upper_body_weight = 0.25F;
  EXPECT_TRUE(missed(Action::MeleeReady));
  step.upper_body_weight = 0.9F;
  EXPECT_FALSE(missed(Action::MeleeReady));
  EXPECT_TRUE(missed(Action::MeleeEngaged));
  EXPECT_TRUE(missed(Action::MeleeGuard));
  step.upper_body_clip = Animation::k_humanoid_hold_clip;
  EXPECT_FALSE(missed(Action::MeleeGuard));
}

TEST(ArenaScenarioRunnerTest, AnOrdinaryIdleOrAStrikerAtEaseStillFailsTheFight) {
  EXPECT_TRUE(
      formation_fight_issues(Engine::Core::FormationSoldierAction::MeleeReady, false)
          .contains(QStringLiteral("living_soldier_idle_in_fight")));
  EXPECT_TRUE(
      formation_fight_issues(Engine::Core::FormationSoldierAction::MeleeEngaged, true)
          .contains(QStringLiteral("living_soldier_idle_in_fight")));
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsVisibleSoldierBecomingCulled) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoRenderVisibilityChurn, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.sample_time = 0.0F;
  diagnostics.begin_frame(1);
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(1.0);
  ASSERT_TRUE(runner.report().passed());

  sample.sample_time = 1.0F / 60.0F;
  sample.cull_reason = Render::Profiling::SoldierCullReason::Distance;
  diagnostics.begin_frame(2);
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(1.0);

  ASSERT_FALSE(runner.report().passed());
  ASSERT_FALSE(runner.report().issues.empty());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("soldier_submission_disappeared"));
  EXPECT_TRUE(runner.report().issues.front().message.contains(
      QStringLiteral("distance"), Qt::CaseInsensitive));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeAllowsDeadSoldierLeavingFrustum) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoRenderVisibilityChurn, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.animation_state = Render::Creature::AnimationStateId::Dead;
  diagnostics.begin_frame(1);
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(1.0);

  sample.sample_time = 1.0F / 60.0F;
  sample.cull_reason = Render::Profiling::SoldierCullReason::Frustum;
  diagnostics.begin_frame(2);
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(1.0);

  EXPECT_TRUE(runner.report().passed()) << runner.report().summary().toStdString();
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsReducedCreatureLodOnUltra) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::FullCreatureDetailOnly, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.lod = static_cast<std::uint8_t>(Render::Creature::CreatureLOD::Minimal);
  diagnostics.record_soldier_sample(entity_id, sample);
  runner.observe_rendered_frame(1.0);

  ASSERT_FALSE(runner.report().passed());
  ASSERT_FALSE(runner.report().issues.empty());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("ultra_creature_lod_used"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, ExternalFrameProbeFailureIsReported) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  runner.report_external_issue(QStringLiteral("fullscreen_flash"),
                               QStringLiteral("synthetic flash"));

  ASSERT_FALSE(runner.report().passed());
  ASSERT_FALSE(runner.report().issues.empty());
  EXPECT_EQ(runner.report().issues.front().code, QStringLiteral("fullscreen_flash"));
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

TEST(ArenaScenarioRunnerTest, WritesStructuredReportAndRenderedTraceLocally) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  runner.observe_rendered_frame(5.0);

  QTemporaryDir const directory;
  ASSERT_TRUE(directory.isValid());
  QString error;
  ASSERT_TRUE(runner.write_artifacts(directory.path(), &error)) << error.toStdString();
  EXPECT_TRUE(QFile::exists(directory.filePath(QStringLiteral("report.json"))));
  EXPECT_TRUE(QFile::exists(directory.filePath(QStringLiteral("trace.jsonl"))));
}

TEST(ArenaScenarioRunnerTest, WildlifeTracePreservesTheCommittedContactPhase) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  auto* animal = world.create_entity();
  animal->add_component<Engine::Core::TransformComponent>();
  animal->add_component<Engine::Core::UnitComponent>();
  auto* wildlife = animal->add_component<Engine::Core::WildlifeComponent>();
  wildlife->species = Game::Wildlife::Species::Wolf;
  wildlife->bite_timer =
      Engine::Core::WildlifeComponent::k_bite_animation_seconds * 0.75F;
  wildlife->bite_target_id = 42;
  wildlife->bite_impact_pending = true;
  runner.observe_rendered_frame(5.0);
  QTemporaryDir const directory;
  ASSERT_TRUE(directory.isValid());
  QString error;
  ASSERT_TRUE(runner.write_artifacts(directory.path(), &error)) << error.toStdString();
  QFile trace(directory.filePath(QStringLiteral("trace.jsonl")));
  ASSERT_TRUE(trace.open(QIODevice::ReadOnly));
  auto const animals =
      QJsonDocument::fromJson(trace.readLine()).object().value("animals").toArray();
  ASSERT_EQ(animals.size(), 1);
  auto const sample = animals.first().toObject();
  EXPECT_NEAR(sample.value("bite_phase").toDouble(), 0.25, 1e-5);
  EXPECT_EQ(sample.value("bite_target_id").toInt(), 42);
  EXPECT_TRUE(sample.value("impact_pending").toBool());
}

TEST(ArenaScenarioRunnerTest, FrameBudgetReportsMeasuredPercentilesAndFps) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaExpectation budget;
  budget.kind = Arena::ArenaExpectationKind::FrameBudget;
  budget.threshold = 9.99F;
  scenario.expectations = {budget};
  scenario.duration_seconds = 3.0F;
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  runner.update(Arena::k_arena_prewarm_seconds + 0.05F);
  for (double const frame_ms : {4.0, 5.0, 6.0, 7.0, 8.0}) {
    Arena::ArenaRenderedFrameTimings timings;
    timings.total_ms = frame_ms;
    timings.visible_soldiers = 24U;
    timings.draw_calls = 12U;
    timings.gpu_color_ms = 1.0;
    runner.observe_rendered_frame(timings);
  }
  runner.update(3.0F);

  auto const& report = runner.report();
  ASSERT_TRUE(report.passed()) << report.summary().toStdString();
  EXPECT_EQ(report.frame_time_samples, 5U);
  EXPECT_DOUBLE_EQ(report.frame_budget_ms, 9.99F);
  EXPECT_DOUBLE_EQ(report.frame_time_p50_ms, 6.0);
  EXPECT_DOUBLE_EQ(report.frame_time_p95_ms, 8.0);
  EXPECT_DOUBLE_EQ(report.frame_time_max_ms, 8.0);
  EXPECT_EQ(report.peak_visible_soldiers, 24U);
  EXPECT_EQ(report.peak_draw_commands, 12U);
  EXPECT_TRUE(report.summary().contains(QStringLiteral("125.0 FPS")));
  EXPECT_TRUE(report.summary().contains(QStringLiteral("peak rigged 0 commands/0 "
                                                       "instanced instances")));
}

TEST(ArenaScenarioRunnerTest, PrewarmFramesAreReportedButNotBudgeted) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.duration_seconds = 3.0F;
  Arena::ArenaExpectation budget;
  budget.kind = Arena::ArenaExpectationKind::FrameBudget;
  budget.threshold = 9.99F;
  scenario.expectations = {budget};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  {

    Arena::ArenaRenderedFrameTimings startup;
    startup.total_ms = 480.0;
    startup.visible_soldiers = 24U;
    startup.draw_calls = 12U;
    startup.gpu_color_ms = 1.0;
    runner.observe_rendered_frame(startup);
  }

  runner.update(Arena::k_arena_prewarm_seconds + 0.05F);
  for (int frame = 0; frame < 5; ++frame) {
    Arena::ArenaRenderedFrameTimings timings;
    timings.total_ms = 6.0;
    timings.visible_soldiers = 24U;
    timings.draw_calls = 12U;
    timings.gpu_color_ms = 1.0;
    runner.observe_rendered_frame(timings);
  }
  runner.update(3.0F);

  auto const& report = runner.report();
  EXPECT_TRUE(report.passed()) << report.summary().toStdString();
  EXPECT_EQ(report.frame_time_samples, 5U);
  EXPECT_DOUBLE_EQ(report.frame_time_max_ms, 6.0);
  EXPECT_EQ(report.prewarm_frames, 1U);
  EXPECT_DOUBLE_EQ(report.prewarm_max_ms, 480.0);
  EXPECT_EQ(report.gpu_timed_frames, 5U);
}

TEST(ArenaScenarioRunnerTest, AFrameBudgetWithoutGpuTimingIsReportedAsMissing) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.duration_seconds = 3.0F;
  Arena::ArenaExpectation budget;
  budget.kind = Arena::ArenaExpectationKind::FrameBudget;
  budget.threshold = 9.99F;
  scenario.expectations = {budget};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  runner.update(Arena::k_arena_prewarm_seconds + 0.05F);
  for (int frame = 0; frame < 5; ++frame) {
    Arena::ArenaRenderedFrameTimings timings;
    timings.total_ms = 6.0;
    timings.visible_soldiers = 24U;
    timings.draw_calls = 12U;
    runner.observe_rendered_frame(timings);
  }
  runner.update(3.0F);

  auto const& report = runner.report();
  EXPECT_EQ(report.gpu_timed_frames, 0U);
  auto const& issues = report.issues;
  EXPECT_TRUE(std::any_of(issues.begin(), issues.end(), [](auto const& issue) {
    return issue.code == QStringLiteral("performance_gpu_timing_missing");
  }));
}

TEST(ArenaScenarioRunnerTest, FrameBudgetRejectsAnEmptyTroopRender) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  Arena::ArenaExpectation budget;
  budget.kind = Arena::ArenaExpectationKind::FrameBudget;
  budget.threshold = 9.99F;
  scenario.expectations = {budget};
  scenario.duration_seconds = 3.0F;
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  runner.update(Arena::k_arena_prewarm_seconds + 0.05F);
  runner.observe_rendered_frame(1.0);
  runner.update(3.0F);

  EXPECT_TRUE(contains_code(runner.report(),
                            QStringLiteral("performance_scene_rendered_no_creatures")));
}

TEST(CombatAnimationDiagnosticsTest, NormalAttackCadenceIsNotPoseChurn) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  constexpr std::uint32_t entity_id = 900001U;

  auto record = [&](float time,
                    bool attacking,
                    Render::Creature::MovementAnimationState locomotion) {
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.sample_time = time;
    sample.is_attacking = attacking;
    sample.locomotion_state = locomotion;
    diagnostics.record_soldier_sample(entity_id, sample);
  };
  record(0.0F, false, Render::Creature::MovementAnimationState::Idle);
  record(0.10F, false, Render::Creature::MovementAnimationState::Walk);
  record(0.30F, true, Render::Creature::MovementAnimationState::Idle);
  record(0.55F, false, Render::Creature::MovementAnimationState::Idle);
  record(0.80F, true, Render::Creature::MovementAnimationState::Idle);
  record(1.10F, false, Render::Creature::MovementAnimationState::Idle);

  auto const* unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  ASSERT_FALSE(unit->soldiers.empty());
  EXPECT_GE(unit->soldiers.back().transitions_last_second, 5U);
  EXPECT_FALSE(unit->soldiers.back().churn_flagged);
  diagnostics.set_enabled(false);
}

TEST(CombatAnimationDiagnosticsTest, RenderedGuardIsDistinguishedFromOrdinaryIdle) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(1);
  constexpr std::uint32_t entity_id = 900005U;
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.animation_state = Render::Creature::AnimationStateId::Hold;
  diagnostics.record_soldier_sample(entity_id, sample);
  auto const* unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  ASSERT_FALSE(unit->soldiers.empty());
  EXPECT_EQ(unit->soldiers.back().visual_state,
            Render::Profiling::SoldierVisualState::Hold);

  sample.sample_time = 0.1F;
  sample.animation_state = Render::Creature::AnimationStateId::Idle;
  diagnostics.record_soldier_sample(entity_id, sample);
  EXPECT_EQ(diagnostics.find_unit(entity_id)->soldiers.back().visual_state,
            Render::Profiling::SoldierVisualState::Idle);
  diagnostics.set_enabled(false);
}

TEST(CombatAnimationDiagnosticsTest, RapidStateReversalsArePoseChurn) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(2);
  constexpr std::uint32_t entity_id = 900002U;

  for (int index = 0; index < 6; ++index) {
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.sample_time = static_cast<float>(index) * 0.05F;
    sample.is_attacking = (index % 2) != 0;
    diagnostics.record_soldier_sample(entity_id, sample);
  }

  auto const* unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  ASSERT_FALSE(unit->soldiers.empty());
  EXPECT_TRUE(unit->soldiers.back().churn_flagged);

  Render::Profiling::SoldierAnimationDebugSample dying;
  dying.soldier_index = 0;
  dying.sample_time = 0.30F;
  dying.animation_state = Render::Creature::AnimationStateId::Die;
  diagnostics.record_soldier_sample(entity_id, dying);
  unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  EXPECT_FALSE(unit->soldiers.back().churn_flagged);
  diagnostics.set_enabled(false);
}

TEST(CombatAnimationDiagnosticsTest,
     SameTimestampRenderPassesDoNotManufacturePoseChurn) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(3);
  constexpr std::uint32_t entity_id = 900004U;

  auto record = [&](float time, bool attacking) {
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.sample_time = time;
    sample.is_attacking = attacking;
    sample.locomotion_state = Render::Creature::MovementAnimationState::Walk;
    diagnostics.record_soldier_sample(entity_id, sample);
  };

  record(0.0F, false);
  record(0.20F, false);
  for (int pass = 0; pass < 8; ++pass) {
    record(0.20F, (pass % 2) == 0);
  }
  record(0.21F, false);

  auto const* unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  ASSERT_FALSE(unit->soldiers.empty());
  EXPECT_EQ(unit->soldiers.back().transitions_last_second, 0U);
  EXPECT_FALSE(unit->soldiers.back().churn_flagged);
  diagnostics.set_enabled(false);
}

TEST(CombatAnimationDiagnosticsTest, AuthoredHitInterruptsAreTracedButNotPoseChurn) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  diagnostics.begin_frame(3);
  constexpr std::uint32_t entity_id = 900003U;

  for (int index = 0; index < 8; ++index) {
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.sample_time = static_cast<float>(index) * 0.08F;
    sample.is_attacking = (index % 2) == 0;
    sample.is_hit_reacting = (index % 2) != 0;
    diagnostics.record_soldier_sample(entity_id, sample);
  }

  auto const* unit = diagnostics.find_unit(entity_id);
  ASSERT_NE(unit, nullptr);
  ASSERT_FALSE(unit->soldiers.empty());
  EXPECT_EQ(unit->soldiers.back().visual_state,
            Render::Profiling::SoldierVisualState::HitReaction);
  EXPECT_FALSE(unit->soldiers.back().churn_flagged);
  diagnostics.set_enabled(false);
}

namespace {

auto joint_pose(const QVector3D& foot_l,
                const QVector3D& foot_r,
                const QVector3D& hand_l,
                const QVector3D& hand_r,
                float pelvis_yaw) -> Render::Profiling::SubmittedBodyPose {
  Render::Profiling::SubmittedBodyPose pose;
  pose.body_up_y = 1.0F;
  pose.max_arm_reach = 0.4F;
  pose.foot_l_world = foot_l;
  pose.foot_r_world = foot_r;
  pose.hand_l_world = hand_l;
  pose.hand_r_world = hand_r;
  pose.pelvis_yaw_degrees = pelvis_yaw;
  pose.joints_valid = true;
  return pose;
}

void submit_joint_frame(Arena::ArenaScenarioRunner& runner,
                        Engine::Core::EntityID entity_id,
                        std::uint64_t frame,
                        double at_seconds,
                        const Render::Profiling::SubmittedBodyPose& pose,
                        Render::Profiling::SoldierVisualState state) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.begin_frame(frame);
  Render::Profiling::SoldierAnimationDebugSample sample;
  sample.soldier_index = 0;
  sample.root_position = QVector3D(-2.0F, 0.0F, 0.0F);
  sample.visual_state = state;
  diagnostics.record_soldier_sample(entity_id, sample);
  diagnostics.record_submitted_body_pose(entity_id, 0U, pose);
  runner.observe_rendered_frame(at_seconds);
}

} // namespace

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsAPlantedFootThatSlides) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoPlantedFootSliding, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  submit_joint_frame(runner,
                     entity_id,
                     1,
                     4.0,
                     joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                QVector3D(-1.9F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Idle);
  submit_joint_frame(runner,
                     entity_id,
                     2,
                     4.02,
                     joint_pose(QVector3D(-1.7F, 0.02F, 0.0F),
                                QVector3D(-1.5F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Idle);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code, QStringLiteral("planted_foot_slide"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeAcceptsAFootLiftedOffTheGround) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoPlantedFootSliding, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  submit_joint_frame(runner,
                     entity_id,
                     1,
                     4.0,
                     joint_pose(QVector3D(-2.1F, 0.55F, 0.0F),
                                QVector3D(-1.9F, 0.55F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Idle);
  submit_joint_frame(runner,
                     entity_id,
                     2,
                     4.02,
                     joint_pose(QVector3D(-1.5F, 0.55F, 0.0F),
                                QVector3D(-1.3F, 0.55F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Idle);

  EXPECT_TRUE(runner.report().passed());
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsAWeaponHandThatTeleports) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoWeaponTeleport, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  submit_joint_frame(runner,
                     entity_id,
                     1,
                     4.0,
                     joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                QVector3D(-1.9F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Attack);
  submit_joint_frame(runner,
                     entity_id,
                     2,
                     4.02,
                     joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                QVector3D(-1.9F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 2.6F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Attack);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("weapon_hand_teleport"));
  diagnostics.set_enabled(false);
}

// A body in the middle of a blow, and where the hand that throws it has to be
// drawn for the picture to agree with the blow.
struct BlowInFlight {
  Engine::Core::EntityID fighter{0};
  QVector3D drawn_hand;
};

auto throw_a_blow(Engine::Core::World& world,
                  Engine::Core::EntityID fighter_id) -> BlowInFlight {
  namespace Actions = Game::Systems::CombatActions;
  auto* fighter = world.get_entity(fighter_id);
  auto* action = fighter->get_component<Engine::Core::RpgCommanderActionComponent>();
  if (action == nullptr) {
    action = fighter->add_component<Engine::Core::RpgCommanderActionComponent>();
  }
  auto const& slash = *Actions::find_combat_action_definition(
      Actions::CombatActionId::RpgSwordSlashLeft);
  float const live =
      0.5F * (Actions::action_event_normalized_time(
                  slash, Actions::CombatActionEventType::WeaponTraceStart, 0.35F) +
              Actions::action_event_normalized_time(
                  slash, Actions::CombatActionEventType::WeaponTraceEnd, 0.60F));
  action->combat_action_id = static_cast<std::uint8_t>(slash.id);
  action->action_running = true;
  action->previous_normalized_action_time = live;
  action->normalized_action_time = live;

  auto const* transform = fighter->get_component<Engine::Core::TransformComponent>();
  QVector3D const body(
      transform->position.x, transform->position.y, transform->position.z);
  // submit_joint_frame draws the body's root here.
  QVector3D const drawn_root(-2.0F, 0.0F, 0.0F);
  return {.fighter = fighter_id,
          .drawn_hand =
              drawn_root + (Actions::weapon_being_swung(*fighter).current_grip - body)};
}

void draw_the_blow(Arena::ArenaScenarioRunner& runner,
                   const BlowInFlight& blow,
                   const QVector3D& hand_off_by) {
  for (std::uint64_t frame = 1; frame <= 8; ++frame) {
    submit_joint_frame(runner,
                       blow.fighter,
                       frame,
                       4.0 + 0.02 * static_cast<double>(frame),
                       joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                  QVector3D(-1.9F, 0.02F, 0.0F),
                                  QVector3D(-2.0F, 1.0F, 0.2F),
                                  blow.drawn_hand + hand_off_by,
                                  0.0F),
                       Render::Profiling::SoldierVisualState::Attack);
  }
}

TEST(ArenaScenarioRunnerTest, RenderProbeAcceptsABlowStruckWhereItIsDrawn) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::WeaponIsWhereItIsDrawn, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  auto const blow =
      throw_a_blow(world, runner.group_entities(QStringLiteral("blue")).front());
  draw_the_blow(runner, blow, QVector3D(0.05F, 0.0F, 0.0F));

  EXPECT_TRUE(runner.report().passed());
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsABlowStruckAwayFromTheDrawnHand) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::WeaponIsWhereItIsDrawn, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  auto const blow =
      throw_a_blow(world, runner.group_entities(QStringLiteral("blue")).front());
  draw_the_blow(runner, blow, QVector3D(0.0F, 0.0F, 0.5F));

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code,
            QStringLiteral("weapon_not_where_it_is_drawn"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsAPelvisThatSnapsRound) {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {
      {Arena::ArenaExpectationKind::NoPelvisSnap, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  ASSERT_TRUE(runner.start());

  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);

  submit_joint_frame(runner,
                     entity_id,
                     1,
                     4.0,
                     joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                QVector3D(-1.9F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                0.0F),
                     Render::Profiling::SoldierVisualState::Idle);
  submit_joint_frame(runner,
                     entity_id,
                     2,
                     4.02,
                     joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                QVector3D(-1.9F, 0.02F, 0.0F),
                                QVector3D(-2.0F, 1.0F, 0.2F),
                                QVector3D(-2.0F, 1.0F, -0.2F),
                                140.0F),
                     Render::Profiling::SoldierVisualState::Idle);

  ASSERT_FALSE(runner.report().passed());
  EXPECT_EQ(runner.report().issues.front().code, QStringLiteral("pelvis_snap"));
  diagnostics.set_enabled(false);
}

namespace {

struct ContinuityFrame {
  double at_seconds{0.0};
  float cycle_phase{0.0F};
  float locomotion_presence{0.0F};
  bool attacking{false};
  float attack_phase{0.0F};
  QVector3D hand_r{-2.0F, 1.0F, -0.2F};
};

void submit_continuity_frames(Arena::ArenaScenarioRunner& runner,
                              Engine::Core::EntityID entity_id,
                              const std::vector<ContinuityFrame>& frames) {
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  std::uint64_t frame_index = 1U;
  for (auto const& frame : frames) {
    diagnostics.begin_frame(frame_index++);
    Render::Profiling::SoldierAnimationDebugSample sample;
    sample.soldier_index = 0;
    sample.sample_time = static_cast<float>(frame.at_seconds);
    sample.root_position = QVector3D(-2.0F, 0.0F, 0.0F);
    sample.cycle_phase = frame.cycle_phase;
    sample.locomotion_presence = frame.locomotion_presence;
    sample.is_attacking = frame.attacking;
    sample.attack_phase = frame.attack_phase;
    diagnostics.record_soldier_sample(entity_id, sample);
    diagnostics.record_submitted_body_pose(entity_id,
                                           0U,
                                           joint_pose(QVector3D(-2.1F, 0.02F, 0.0F),
                                                      QVector3D(-1.9F, 0.02F, 0.0F),
                                                      QVector3D(-2.0F, 1.0F, 0.2F),
                                                      frame.hand_r,
                                                      0.0F));
    runner.observe_rendered_frame(frame.at_seconds);
  }
}

auto continuity_runner(Engine::Core::World& world, Arena::ArenaExpectationKind kind)
    -> std::unique_ptr<Arena::ArenaScenarioRunner> {
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.expectations = {{kind, QStringLiteral("blue")}};
  auto runner = std::make_unique<Arena::ArenaScenarioRunner>(
      world, make_entity_host(world), scenario);
  return runner;
}

auto first_issue_code(const Arena::ArenaScenarioRunner& runner) -> QString {
  return runner.report().issues.empty() ? QString{}
                                        : runner.report().issues.front().code;
}

} // namespace

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsAStrideThatRestartsWhileWalking) {
  Engine::Core::World world;
  auto runner =
      continuity_runner(world, Arena::ArenaExpectationKind::NoLocomotionRestart);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(
      *runner,
      runner->group_entities(QStringLiteral("blue")).front(),
      {{.at_seconds = 4.0, .cycle_phase = 0.40F, .locomotion_presence = 1.0F},
       {.at_seconds = 4.0167, .cycle_phase = 0.43F, .locomotion_presence = 1.0F},
       {.at_seconds = 4.0333, .cycle_phase = 0.02F, .locomotion_presence = 1.0F}});
  ASSERT_FALSE(runner->report().passed());
  EXPECT_EQ(first_issue_code(*runner), QStringLiteral("locomotion_phase_restart"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeAcceptsAStrideThatWrapsAndPlaysBackwards) {
  Engine::Core::World world;
  auto runner =
      continuity_runner(world, Arena::ArenaExpectationKind::NoLocomotionRestart);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(
      *runner,
      runner->group_entities(QStringLiteral("blue")).front(),
      {{.at_seconds = 4.0, .cycle_phase = 0.98F, .locomotion_presence = 1.0F},
       {.at_seconds = 4.0167, .cycle_phase = 0.01F, .locomotion_presence = 1.0F},
       {.at_seconds = 4.0333, .cycle_phase = 0.98F, .locomotion_presence = 1.0F}});
  EXPECT_TRUE(runner->report().passed()) << first_issue_code(*runner).toStdString();
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsASwingRestartedBeforeItLands) {
  Engine::Core::World world;
  auto runner = continuity_runner(world, Arena::ArenaExpectationKind::NoAttackRestart);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(
      *runner,
      runner->group_entities(QStringLiteral("blue")).front(),
      {{.at_seconds = 4.0, .attacking = true, .attack_phase = 0.20F},
       {.at_seconds = 4.0167, .attacking = true, .attack_phase = 0.25F},
       {.at_seconds = 4.0333, .attacking = true, .attack_phase = 0.02F}});
  ASSERT_FALSE(runner->report().passed());
  EXPECT_EQ(first_issue_code(*runner), QStringLiteral("attack_presentation_restart"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeAcceptsTheNextSwingAfterAFinishedOne) {
  Engine::Core::World world;
  auto runner = continuity_runner(world, Arena::ArenaExpectationKind::NoAttackRestart);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(
      *runner,
      runner->group_entities(QStringLiteral("blue")).front(),
      {{.at_seconds = 4.0, .attacking = true, .attack_phase = 0.90F},
       {.at_seconds = 4.0167, .attacking = true, .attack_phase = 0.97F},
       {.at_seconds = 4.0333, .attacking = true, .attack_phase = 0.02F}});
  EXPECT_TRUE(runner->report().passed()) << first_issue_code(*runner).toStdString();
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeRejectsABodyThatSnapsBetweenPoses) {
  Engine::Core::World world;
  auto runner = continuity_runner(world, Arena::ArenaExpectationKind::NoBodyPoseSnap);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(*runner,
                           runner->group_entities(QStringLiteral("blue")).front(),
                           {{.at_seconds = 4.0, .hand_r = {-2.0F, 1.0F, -0.2F}},
                            {.at_seconds = 4.0167, .hand_r = {-2.0F, 1.0F, -0.21F}},
                            {.at_seconds = 4.0333, .hand_r = {-2.0F, 0.5F, 0.3F}}});
  ASSERT_FALSE(runner->report().passed());
  EXPECT_EQ(first_issue_code(*runner), QStringLiteral("body_pose_snap"));
  diagnostics.set_enabled(false);
}

TEST(ArenaScenarioRunnerTest, RenderProbeAcceptsAFastButContinuousSwing) {
  Engine::Core::World world;
  auto runner = continuity_runner(world, Arena::ArenaExpectationKind::NoBodyPoseSnap);
  ASSERT_TRUE(runner->start());
  auto& diagnostics = Render::Profiling::CombatAnimationDiagnostics::instance();
  diagnostics.set_enabled(true);
  submit_continuity_frames(*runner,
                           runner->group_entities(QStringLiteral("blue")).front(),
                           {{.at_seconds = 4.0, .hand_r = {-2.0F, 1.40F, 0.0F}},
                            {.at_seconds = 4.0167, .hand_r = {-2.0F, 1.30F, 0.05F}},
                            {.at_seconds = 4.0333, .hand_r = {-2.0F, 1.10F, 0.15F}},
                            {.at_seconds = 4.05, .hand_r = {-2.0F, 0.80F, 0.30F}},
                            {.at_seconds = 4.0667, .hand_r = {-2.0F, 0.75F, 0.32F}}});
  EXPECT_TRUE(runner->report().passed()) << first_issue_code(*runner).toStdString();
  diagnostics.set_enabled(false);
}

namespace {

struct MotionFrame {
  float x{0.0F};
  float z{0.0F};
  float yaw{0.0F};
};

auto motion_issues(const std::vector<MotionFrame>& frames) -> QStringList {
  Engine::Core::World world;
  auto scenario = minimal_definition();
  scenario.groups.resize(1);
  scenario.steps.clear();
  scenario.duration_seconds = 10.0F;
  scenario.expectations = {
      {Arena::ArenaExpectationKind::EntityMotionIsSmooth, QStringLiteral("blue")}};
  Arena::ArenaScenarioRunner runner(world, make_entity_host(world), scenario);
  EXPECT_TRUE(runner.start());
  auto const entity_id = runner.group_entities(QStringLiteral("blue")).front();
  auto* transform =
      world.get_entity(entity_id)->get_component<Engine::Core::TransformComponent>();
  for (int settle = 0; settle < 15; ++settle) {
    runner.update(1.0F / 60.0F);
  }
  for (auto const& frame : frames) {
    transform->position.x = frame.x;
    transform->position.z = frame.z;
    transform->rotation.y = frame.yaw;
    runner.update(1.0F / 60.0F);
    runner.observe_rendered_frame(16.0);
  }
  QStringList codes;
  for (auto const& issue : runner.report().issues) {
    codes.push_back(issue.code);
  }
  return codes;
}

} // namespace

TEST(ArenaScenarioRunnerTest, MotionProbeRejectsAnEntityThatTeleports) {
  auto const codes =
      motion_issues({{0.0F, 0.0F, 0.0F}, {0.0F, 0.02F, 0.0F}, {3.0F, 0.0F, 0.0F}});
  EXPECT_TRUE(codes.contains(QStringLiteral("entity_teleport")))
      << codes.join(',').toStdString();
}

TEST(ArenaScenarioRunnerTest, MotionProbeRejectsAFacingThatSnapsAndSwingsBack) {
  auto const snap = motion_issues({{0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 120.0F}});
  EXPECT_TRUE(snap.contains(QStringLiteral("facing_snap")))
      << snap.join(',').toStdString();

  std::vector<MotionFrame> jitter;
  for (int frame = 0; frame < 20; ++frame) {
    jitter.push_back({0.0F, 0.0F, frame % 2 == 0 ? 0.0F : 8.0F});
  }
  auto const swinging = motion_issues(jitter);
  EXPECT_TRUE(swinging.contains(QStringLiteral("facing_jitter")))
      << swinging.join(',').toStdString();
}

TEST(ArenaScenarioRunnerTest, MotionProbeRejectsABodyThatShuttlesBackAndForth) {
  std::vector<MotionFrame> shuttle;
  for (int frame = 0; frame < 20; ++frame) {
    shuttle.push_back({frame % 2 == 0 ? 0.0F : 0.06F, 0.0F, 0.0F});
  }
  auto const codes = motion_issues(shuttle);
  EXPECT_TRUE(codes.contains(QStringLiteral("position_jitter")))
      << codes.join(',').toStdString();
}

TEST(ArenaScenarioRunnerTest, MotionProbeAcceptsASteadyWalkAndAMeasuredTurn) {
  std::vector<MotionFrame> walk;
  for (int frame = 0; frame < 60; ++frame) {
    walk.push_back(
        {0.0F, 0.025F * static_cast<float>(frame), 3.0F * static_cast<float>(frame)});
  }
  auto const codes = motion_issues(walk);
  EXPECT_TRUE(codes.isEmpty()) << codes.join(',').toStdString();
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
