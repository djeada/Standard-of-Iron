#include <gtest/gtest.h>
#include <memory>

#include "game/core/component_commander.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/mission_stage_tracker.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/cursed_gold_vein_system.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/undead_awakening_system.h"

namespace {

constexpr int k_local_owner = 1;
constexpr int k_enemy_owner = 2;

class MissionStageTrackerTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_session = std::make_unique<Game::Session::SessionContext>();
    auto& owners = m_session->owners();
    owners.register_owner_with_id(
        k_local_owner, Game::Systems::OwnerType::Player, "Player");
    owners.register_owner_with_id(k_enemy_owner, Game::Systems::OwnerType::AI, "Rome");
    owners.set_owner_team(k_local_owner, 0);
    owners.set_owner_team(k_enemy_owner, 1);
  }

  void TearDown() override { m_session.reset(); }

  [[nodiscard]] auto session() -> Game::Session::SessionContext& { return *m_session; }
  [[nodiscard]] auto world() -> Engine::Core::World& { return m_session->world(); }

  std::unique_ptr<Game::Session::SessionContext> m_session;

  static auto spawn_unit(Engine::Core::World& world,
                         int owner_id,
                         Game::Units::SpawnType type,
                         float x,
                         float z) -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    unit->owner_id = owner_id;
    unit->spawn_type = type;
    unit->health = 100;
    entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    return entity;
  }

  auto spawn_camp(Game::Systems::NationID nation,
                  float x,
                  float z) -> Engine::Core::Entity* {
    auto* camp =
        spawn_unit(world(), k_enemy_owner, Game::Units::SpawnType::Barracks, x, z);
    camp->get_component<Engine::Core::UnitComponent>()->nation_id = nation;
    camp->add_component<Engine::Core::BuildingComponent>()->original_nation_id = nation;
    return camp;
  }

  static void hand_over(Engine::Core::Entity* camp) {
    camp->get_component<Engine::Core::UnitComponent>()->owner_id = k_local_owner;
  }

  static auto identity_to_world() -> Game::Mission::MissionPositionToWorld {
    return [](const Game::Mission::Position& position) {
      return QVector3D(position.x, 0.0F, position.z);
    };
  }
};

TEST_F(MissionStageTrackerTest, ActiveStageIsTheFirstIncompleteOne) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage reach;
  reach.id = QStringLiteral("reach");
  reach.type = QStringLiteral("reach_position");
  reach.target = Game::Mission::Position{100.0F, 100.0F};
  reach.target_radius = 5.0F;

  Game::Mission::MissionStage capture;
  capture.id = QStringLiteral("capture");
  capture.type = QStringLiteral("capture_structures");
  capture.structure_types = {QStringLiteral("barracks")};
  capture.required_count = 2;

  mission.stages = {reach, capture};

  auto& world = this->world();
  spawn_unit(world, k_local_owner, Game::Units::SpawnType::Spearman, 0.0F, 0.0F);

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});

  ASSERT_EQ(tracker.stages().size(), 2U);
  EXPECT_EQ(tracker.active_index(), 0);
  EXPECT_FALSE(tracker.stages()[0].complete);

  const auto target = tracker.active_target();
  ASSERT_TRUE(target.has_value());
  EXPECT_FLOAT_EQ(target->x(), 100.0F);
  EXPECT_FLOAT_EQ(target->z(), 100.0F);
}

TEST_F(MissionStageTrackerTest, ReachingTheTargetAdvancesToTheNextStage) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage reach;
  reach.id = QStringLiteral("reach");
  reach.type = QStringLiteral("reach_position");
  reach.target = Game::Mission::Position{100.0F, 100.0F};
  reach.target_radius = 5.0F;

  Game::Mission::MissionStage capture;
  capture.id = QStringLiteral("capture");
  capture.type = QStringLiteral("capture_structures");
  capture.structure_types = {QStringLiteral("barracks")};
  capture.required_count = 1;

  mission.stages = {reach, capture};

  auto& world = this->world();
  auto* scout =
      spawn_unit(world, k_local_owner, Game::Units::SpawnType::Spearman, 0.0F, 0.0F);

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});
  ASSERT_EQ(tracker.active_index(), 0);

  auto* transform = scout->get_component<Engine::Core::TransformComponent>();
  transform->position.x = 102.0F;
  transform->position.z = 99.0F;

  EXPECT_TRUE(tracker.update(session(), {}));
  EXPECT_TRUE(tracker.stages()[0].complete);
  EXPECT_EQ(tracker.active_index(), 1);
}

TEST_F(MissionStageTrackerTest, AMarkerIsBehindThePlayerWhoHoldsAPlaceFurtherOn) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage crossing;
  crossing.id = QStringLiteral("crossing");
  crossing.type = QStringLiteral("reach_position");
  crossing.target = Game::Mission::Position{100.0F, 100.0F};
  crossing.target_radius = 5.0F;

  Game::Mission::MissionStage fort = crossing;
  fort.id = QStringLiteral("fort");
  fort.target = Game::Mission::Position{200.0F, 20.0F};

  Game::Mission::MissionStage town = crossing;
  town.id = QStringLiteral("town");
  town.target = Game::Mission::Position{300.0F, 200.0F};

  mission.stages = {crossing, fort, town};
  spawn_unit(world(), k_local_owner, Game::Units::SpawnType::Spearman, 200.0F, 20.0F);

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});

  EXPECT_TRUE(tracker.stages()[0].complete);
  EXPECT_TRUE(tracker.stages()[1].complete);
  EXPECT_FALSE(tracker.stages()[2].complete);
  EXPECT_EQ(tracker.active_index(), 2);
}

TEST_F(MissionStageTrackerTest, CaptureProgressCountsStructuresTakenFromTheEnemy) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage capture;
  capture.id = QStringLiteral("capture");
  capture.type = QStringLiteral("capture_structures");
  capture.structure_types = {QStringLiteral("barracks")};
  capture.required_count = 2;
  mission.stages = {capture};

  auto& world = this->world();

  auto& nations = session().nations();
  const Game::Systems::NationID local_nation = nations.default_nation_id();

  auto* home =
      spawn_unit(world, k_local_owner, Game::Units::SpawnType::Barracks, 10.0F, 10.0F);
  auto* home_building = home->add_component<Engine::Core::BuildingComponent>();
  home_building->original_nation_id = local_nation;

  auto* taken =
      spawn_unit(world, k_local_owner, Game::Units::SpawnType::Barracks, 40.0F, 40.0F);
  auto* taken_building = taken->add_component<Engine::Core::BuildingComponent>();
  taken_building->original_nation_id = local_nation == Game::Systems::NationID::Carthage
                                           ? Game::Systems::NationID::RomanRepublic
                                           : Game::Systems::NationID::Carthage;

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});

  ASSERT_EQ(tracker.stages().size(), 1U);
  EXPECT_EQ(tracker.stages()[0].progress, 1);
  EXPECT_EQ(tracker.stages()[0].required, 2);
  EXPECT_FALSE(tracker.stages()[0].complete);
}

TEST_F(MissionStageTrackerTest, EliminateCommandersSizesItselfFromTheOpposition) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage kill;
  kill.id = QStringLiteral("kill");
  kill.type = QStringLiteral("eliminate_commanders");
  mission.stages = {kill};

  auto& world = this->world();
  auto* first = spawn_unit(
      world, k_enemy_owner, Game::Units::SpawnType::RomanFieldCommander, 5.0F, 5.0F);
  first->add_component<Engine::Core::CommanderComponent>();
  auto* second = spawn_unit(
      world, k_enemy_owner, Game::Units::SpawnType::RomanFieldCommander, 8.0F, 5.0F);
  second->add_component<Engine::Core::CommanderComponent>();

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});

  EXPECT_EQ(tracker.stages()[0].required, 2);
  EXPECT_EQ(tracker.stages()[0].progress, 0);

  world.destroy_entity(second->get_id());
  world.update(0.0F);

  EXPECT_TRUE(tracker.update(session(), {}));
  EXPECT_EQ(tracker.stages()[0].progress, 1);
  EXPECT_FALSE(tracker.stages()[0].complete);
}

TEST_F(MissionStageTrackerTest, AStageMayAskForOneCommanderOfSeveral) {
  Game::Mission::MissionStage ambush;
  ambush.id = QStringLiteral("ambush");
  ambush.type = QStringLiteral("eliminate_commanders");
  ambush.required_count = 1;

  Game::Mission::MissionStage kill;
  kill.id = QStringLiteral("kill");
  kill.type = QStringLiteral("eliminate_commanders");

  Game::Mission::MissionDefinition mission;
  mission.stages = {ambush, kill};

  auto& world = this->world();
  auto* consul = spawn_unit(
      world, k_enemy_owner, Game::Units::SpawnType::RomanFieldCommander, 5.0F, 5.0F);
  consul->add_component<Engine::Core::CommanderComponent>();
  auto* tribune = spawn_unit(
      world, k_enemy_owner, Game::Units::SpawnType::RomanFieldCommander, 8.0F, 5.0F);
  tribune->add_component<Engine::Core::CommanderComponent>();

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});

  world.destroy_entity(consul->get_id());
  world.update(0.0F);
  tracker.update(session(), {});

  EXPECT_TRUE(tracker.stages()[0].complete);
  EXPECT_FALSE(tracker.stages()[1].complete);
  EXPECT_EQ(tracker.active_index(), 1);
}

TEST_F(MissionStageTrackerTest, CompletedStagesDoNotReopen) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage reach;
  reach.id = QStringLiteral("reach");
  reach.type = QStringLiteral("reach_position");
  reach.target = Game::Mission::Position{50.0F, 50.0F};
  reach.target_radius = 4.0F;

  Game::Mission::MissionStage kill;
  kill.id = QStringLiteral("kill");
  kill.type = QStringLiteral("eliminate_commanders");

  mission.stages = {reach, kill};

  auto& world = this->world();
  auto* scout =
      spawn_unit(world, k_local_owner, Game::Units::SpawnType::Spearman, 50.0F, 50.0F);

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});
  ASSERT_TRUE(tracker.stages()[0].complete);
  ASSERT_EQ(tracker.active_index(), 1);

  auto* transform = scout->get_component<Engine::Core::TransformComponent>();
  transform->position.x = 0.0F;
  transform->position.z = 0.0F;
  tracker.update(session(), {});

  EXPECT_TRUE(tracker.stages()[0].complete);
  EXPECT_EQ(tracker.active_index(), 1);
}

TEST_F(MissionStageTrackerTest, SurviveWavesReadsTheClearedPhaseCount) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage survive;
  survive.id = QStringLiteral("survive");
  survive.type = QStringLiteral("survive_waves");
  survive.wave_count = 3;
  mission.stages = {survive};

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {.elapsed_seconds = 0.0F, .cleared_wave_count = 2});

  EXPECT_EQ(tracker.stages()[0].progress, 2);
  EXPECT_EQ(tracker.stages()[0].required, 3);
  EXPECT_FALSE(tracker.stages()[0].complete);

  tracker.update(session(), {.elapsed_seconds = 0.0F, .cleared_wave_count = 3});
  EXPECT_TRUE(tracker.stages()[0].complete);
  EXPECT_EQ(tracker.active_index(), -1);
  EXPECT_FALSE(tracker.active_target().has_value());
}

TEST_F(MissionStageTrackerTest, TheRisingsOfTheDeadCountOnceTheyAreBroken) {
  Game::Session::ScopedSession const active(session());
  Game::Map::MapDefinition map;
  map.grid = {.width = 32, .height = 32, .tile_size = 1.0F};
  Game::Map::UndeadZone ruins;
  ruins.id = QStringLiteral("ruins");
  ruins.x = 16.0F;
  ruins.z = 16.0F;
  ruins.owner_id = 99;
  ruins.awaken_on = {QStringLiteral("mission_start")};
  ruins.waves = {{.trigger = QStringLiteral("initial"),
                  .units = {{Game::Units::SpawnType::SkeletonSwordsman, 2}}}};
  map.undead_zones = {ruins};
  session().terrain().initialize(map);
  world().add_system(std::make_unique<Game::Systems::UndeadAwakeningSystem>(
      Game::Systems::UndeadAwakeningSystem::Services{.terrain = session().terrain(),
                                                     .owners = session().owners(),
                                                     .nations = session().nations(),
                                                     .stats = session().stats(),
                                                     .economy = session().economy()}));
  auto* the_dead = world().get_system<Game::Systems::UndeadAwakeningSystem>();
  the_dead->configure(map);

  Game::Mission::MissionStage rest;
  rest.id = QStringLiteral("rest");
  rest.type = QStringLiteral("survive_undead_wave");
  rest.zone_id = ruins.id;
  Game::Mission::MissionDefinition mission;
  mission.stages = {rest};
  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());

  the_dead->update(&world(), 0.1F);
  tracker.update(session(), {});
  EXPECT_FALSE(tracker.stages()[0].complete);

  for (auto [id, unit] : world().view<Engine::Core::UnitComponent>()) {
    unit.health = 0;
  }
  the_dead->update(&world(), 0.1F);
  tracker.update(session(), {});
  EXPECT_TRUE(tracker.stages()[0].complete);
}

TEST_F(MissionStageTrackerTest, RestoreKeepsFinishedStepsFinishedAfterALoad) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage reach;
  reach.id = QStringLiteral("reach");
  reach.type = QStringLiteral("reach_position");
  reach.target = Game::Mission::Position{50.0F, 50.0F};
  reach.target_radius = 4.0F;

  Game::Mission::MissionStage kill;
  kill.id = QStringLiteral("kill");
  kill.type = QStringLiteral("eliminate_commanders");

  mission.stages = {reach, kill};

  auto& world = this->world();
  auto* scout =
      spawn_unit(world, k_local_owner, Game::Units::SpawnType::Spearman, 50.0F, 50.0F);

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});
  ASSERT_TRUE(tracker.stages()[0].complete);

  const QJsonObject state = tracker.serialize();

  scout->get_component<Engine::Core::TransformComponent>()->position.x = 0.0F;
  scout->get_component<Engine::Core::TransformComponent>()->position.z = 0.0F;

  Game::Mission::MissionStageTracker reloaded;
  reloaded.configure(mission, k_local_owner, identity_to_world());
  reloaded.update(session(), {});
  ASSERT_FALSE(reloaded.stages()[0].complete);

  reloaded.restore(state);
  EXPECT_TRUE(reloaded.stages()[0].complete);
  EXPECT_EQ(reloaded.active_index(), 1);

  reloaded.update(session(), {});
  EXPECT_TRUE(reloaded.stages()[0].complete);
  EXPECT_EQ(reloaded.active_index(), 1);
}

TEST_F(MissionStageTrackerTest, ALoadedGameRemembersTheCommandersAlreadyKilled) {
  Game::Mission::MissionStage kill;
  kill.id = QStringLiteral("kill");
  kill.type = QStringLiteral("eliminate_commanders");
  Game::Mission::MissionDefinition mission;
  mission.stages = {kill};

  std::vector<Engine::Core::Entity*> commanders;
  for (const float x : {5.0F, 8.0F, 11.0F}) {
    commanders.push_back(spawn_unit(
        world(), k_enemy_owner, Game::Units::SpawnType::RomanFieldCommander, x, 5.0F));
    commanders.back()->add_component<Engine::Core::CommanderComponent>();
  }
  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});
  commanders.front()->get_component<Engine::Core::UnitComponent>()->health = 0;
  tracker.update(session(), {});

  Game::Mission::MissionStageTracker reloaded;
  reloaded.configure(mission, k_local_owner, identity_to_world());
  reloaded.update(session(), {});
  reloaded.restore(tracker.serialize());
  reloaded.update(session(), {});

  EXPECT_EQ(reloaded.stages()[0].progress, 1);
  EXPECT_EQ(reloaded.stages()[0].required, 3);
}

TEST_F(MissionStageTrackerTest, ReportsWhoHoldsTheSettlementAtACaptureTarget) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage capture;
  capture.id = QStringLiteral("take_village");
  capture.type = QStringLiteral("capture_structures");
  capture.structure_types = {QStringLiteral("barracks")};
  capture.target = Game::Mission::Position{200.0F, 200.0F};
  mission.stages = {capture};

  auto* village = spawn_camp(Game::Systems::NationID::Carthage, 204.0F, 197.0F);

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});

  ASSERT_EQ(tracker.stages().size(), 1U);
  EXPECT_TRUE(tracker.stages()[0].target_structure_present)
      << "a capture target standing on a village must report that village";
  EXPECT_FALSE(tracker.stages()[0].target_structure_is_local);

  village->get_component<Engine::Core::UnitComponent>()->owner_id = k_local_owner;
  EXPECT_TRUE(tracker.update(session(), {}));
  EXPECT_TRUE(tracker.stages()[0].target_structure_present);
  EXPECT_TRUE(tracker.stages()[0].target_structure_is_local)
      << "taking the village must show on the stage that pins it";
}

TEST_F(MissionStageTrackerTest, CampsMayFallInAnyOrder) {
  const auto take = [](const char* id, float x) {
    Game::Mission::MissionStage stage;
    stage.id = QString::fromLatin1(id);
    stage.type = QStringLiteral("capture_structures");
    stage.structure_types = {QStringLiteral("barracks")};
    stage.target = Game::Mission::Position{x, 0.0F};
    return stage;
  };
  Game::Mission::MissionDefinition mission;
  mission.stages = {take("near", 100.0F), take("far", 300.0F)};
  spawn_camp(Game::Systems::NationID::Carthage, 100.0F, 0.0F);
  auto* far_camp = spawn_camp(Game::Systems::NationID::Carthage, 300.0F, 0.0F);
  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());

  hand_over(far_camp);
  tracker.update(session(), {});

  EXPECT_FALSE(tracker.stages()[0].complete) << "the near camp still stands";
  EXPECT_EQ(tracker.active_index(), 0);
  EXPECT_TRUE(tracker.stages()[1].complete);
}

TEST_F(MissionStageTrackerTest, APurifiedShrineIsNotACapturedCamp) {
  Game::Mission::MissionStage capture;
  capture.id = QStringLiteral("capture");
  capture.type = QStringLiteral("capture_structures");
  capture.structure_types = {QStringLiteral("barracks")};
  Game::Mission::MissionDefinition mission;
  mission.stages = {capture};
  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());

  hand_over(spawn_camp(Game::Systems::NationID::IronSepulcher, 5.0F, 5.0F));
  tracker.update(session(), {});

  EXPECT_FALSE(tracker.stages()[0].complete);
}

TEST_F(MissionStageTrackerTest, IgnoresStructuresFarFromTheCaptureTarget) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage capture;
  capture.id = QStringLiteral("take_village");
  capture.type = QStringLiteral("capture_structures");
  capture.structure_types = {QStringLiteral("barracks")};
  capture.target = Game::Mission::Position{200.0F, 200.0F};
  mission.stages = {capture};

  auto& world = this->world();
  auto* distant = spawn_unit(
      world, k_enemy_owner, Game::Units::SpawnType::Barracks, 400.0F, 400.0F);
  distant->add_component<Engine::Core::BuildingComponent>();

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});

  EXPECT_FALSE(tracker.stages()[0].target_structure_present)
      << "a camp on the far side of the map is not the settlement this stage names";
}

TEST_F(MissionStageTrackerTest, StagesWithoutATargetReportNoSettlement) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage capture;
  capture.id = QStringLiteral("capture_any");
  capture.type = QStringLiteral("capture_structures");
  capture.structure_types = {QStringLiteral("barracks")};
  mission.stages = {capture};

  auto& world = this->world();
  auto* village =
      spawn_unit(world, k_enemy_owner, Game::Units::SpawnType::Barracks, 5.0F, 5.0F);
  village->add_component<Engine::Core::BuildingComponent>();

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});

  EXPECT_FALSE(tracker.stages()[0].target_structure_present);
}

} // namespace

TEST_F(MissionStageTrackerTest, ACapturedGoldVeinIsNotACapturedBarracks) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::MissionStage capture;
  capture.id = QStringLiteral("capture");
  capture.type = QStringLiteral("capture_structures");
  capture.structure_types = {QStringLiteral("barracks")};
  capture.required_count = 1;
  mission.stages = {capture};

  Game::Session::ScopedSession const active(session());
  auto& world = this->world();

  Game::Map::MapDefinition map_definition;
  map_definition.grid.width = 40;
  map_definition.grid.height = 40;
  map_definition.grid.tile_size = 1.0F;
  Game::Map::WorldProp vein;
  vein.type = Game::Map::WorldProp::Type::CursedGoldVein;
  vein.x = 20.0F;
  vein.z = 20.0F;
  map_definition.world_props.push_back(vein);
  session().terrain().initialize(map_definition);

  auto owned_veins = std::make_unique<Game::Systems::CursedGoldVeinSystem>(
      Game::Systems::CursedGoldVeinSystem::Services{.terrain = session().terrain(),
                                                    .owners = session().owners(),
                                                    .economy = session().economy()});
  auto* veins = owned_veins.get();
  world.add_system(std::move(owned_veins));
  veins->configure(map_definition);
  veins->update(&world, 0.1F);

  auto* anchor = world.get_entity(veins->anchor_entity(0));
  ASSERT_NE(anchor, nullptr);
  anchor->get_component<Engine::Core::UnitComponent>()->owner_id = k_local_owner;
  auto* building = anchor->get_component<Engine::Core::BuildingComponent>();
  if (building == nullptr) {
    building = anchor->add_component<Engine::Core::BuildingComponent>();
  }
  building->original_nation_id = Game::Systems::NationID::IronSepulcher;
  EXPECT_TRUE(Game::Systems::is_gold_vein_anchor(world, anchor->get_id()));

  Game::Mission::MissionStageTracker tracker;
  tracker.configure(mission, k_local_owner, identity_to_world());
  tracker.update(session(), {});

  ASSERT_EQ(tracker.stages().size(), 1U);
  EXPECT_EQ(tracker.stages()[0].progress, 0);
  EXPECT_FALSE(tracker.stages()[0].complete);
}
