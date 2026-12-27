#include <QVector3D>

#include <gtest/gtest.h>
#include <set>
#include <utility>

#include "core/component_combat.h"
#include "core/component_commander.h"
#include "core/component_economy.h"
#include "core/component_presentation.h"
#include "core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/movement/order_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_registry.h"
#include "game/systems/settlement_life_system.h"
#include "game/units/spawn_type.h"

namespace {

using Engine::Core::SettlementErrand;
using Engine::Core::SettlementResidentComponent;

class SettlementLifeSystemTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    auto& owners = Game::Systems::OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player);
    owners.register_owner_with_id(2, Game::Systems::OwnerType::AI);
    owners.set_owner_team(1, 1);
    owners.set_owner_team(2, 2);

    Game::Map::MapDefinition map_def;
    map_def.grid.width = 96;
    map_def.grid.height = 96;
    map_def.grid.tile_size = 1.0F;
    Game::Map::TerrainService::instance().initialize(map_def);
    Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);
  }

  void TearDown() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }

  static auto add_home(Engine::Core::World& world,
                       int owner_id,
                       float x,
                       float z) -> Engine::Core::Entity* {
    auto* home = world.create_entity();
    auto* transform = home->add_component<Engine::Core::TransformComponent>();
    transform->position = {x, 0.0F, z};
    auto* unit = home->add_component<Engine::Core::UnitComponent>();
    unit->spawn_type = Game::Units::SpawnType::Home;
    unit->owner_id = owner_id;
    unit->health = 600;
    unit->max_health = 600;
    home->add_component<Engine::Core::BuildingComponent>();
    return home;
  }

  static auto add_villager(Engine::Core::World& world,
                           int owner_id,
                           float x,
                           float z) -> Engine::Core::Entity* {
    auto* villager = world.create_entity();
    auto* transform = villager->add_component<Engine::Core::TransformComponent>();
    transform->position = {x, 0.0F, z};
    auto* unit = villager->add_component<Engine::Core::UnitComponent>();
    unit->spawn_type = Game::Units::SpawnType::Civilian;
    unit->owner_id = owner_id;
    unit->health = 35;
    unit->max_health = 35;
    unit->speed = 2.3F;
    villager->add_component<Engine::Core::MovementComponent>();
    return villager;
  }

  static auto add_spearman(Engine::Core::World& world,
                           int owner_id,
                           float x,
                           float z) -> Engine::Core::Entity* {
    auto* soldier = world.create_entity();
    auto* transform = soldier->add_component<Engine::Core::TransformComponent>();
    transform->position = {x, 0.0F, z};
    auto* unit = soldier->add_component<Engine::Core::UnitComponent>();
    unit->spawn_type = Game::Units::SpawnType::Spearman;
    unit->owner_id = owner_id;
    unit->health = 100;
    unit->max_health = 100;
    soldier->add_component<Engine::Core::MovementComponent>();
    return soldier;
  }

  static void run_for(Game::Systems::SettlementLifeSystem& system,
                      Engine::Core::World& world,
                      float seconds) {
    constexpr float k_step = 0.1F;
    for (float elapsed = 0.0F; elapsed < seconds; elapsed += k_step) {
      system.update(&world, k_step);
    }
  }
};

TEST_F(SettlementLifeSystemTest, AnIdleVillagerBesideAHomeIsGivenALifeOfItsOwn) {
  Engine::Core::World world;
  add_home(world, 1, 0.0F, 0.0F);
  auto* villager = add_villager(world, 1, 4.0F, 0.0F);

  Game::Systems::SettlementLifeSystem system;
  run_for(system, world, 3.0F);

  const auto* resident = villager->get_component<SettlementResidentComponent>();
  ASSERT_NE(resident, nullptr);
  EXPECT_TRUE(resident->hearth_assigned);
  EXPECT_FLOAT_EQ(resident->hearth_x, 0.0F);
  EXPECT_FLOAT_EQ(resident->hearth_z, 0.0F);
}

TEST_F(SettlementLifeSystemTest, ALongVisitNeverProducesAnEmptyHandedHammerStroke) {
  Engine::Core::World world;
  auto* civilian = add_villager(world, 1, 0.0F, 0.0F);
  auto* resident = civilian->add_component<SettlementResidentComponent>();
  resident->errand = SettlementErrand::Working;
  resident->role = Engine::Core::SettlementErrandRole::Labour;
  resident->work_elapsed = 2.5F;
  auto const* pose = Engine::Core::publish_creature_presentation(civilian, &world);
  ASSERT_NE(pose, nullptr);
  EXPECT_FALSE(pose->is_constructing);

  auto* builder = add_villager(world, 1, 4.0F, 0.0F);
  builder->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Builder;
  auto* job = builder->add_component<Engine::Core::BuilderProductionComponent>();
  job->in_progress = true;
  job->work_animation_seconds = 2.5F;
  auto const* working = Engine::Core::publish_creature_presentation(builder, &world);
  ASSERT_NE(working, nullptr);
  EXPECT_TRUE(working->is_constructing);
}

TEST_F(SettlementLifeSystemTest, NeighboursFaceEachOtherWhenTheyStopTogether) {
  Engine::Core::World world;
  auto* first = add_villager(world, 1, -1.0F, 0.0F);
  auto* second = add_villager(world, 1, 1.0F, 0.0F);
  for (auto* person : {first, second}) {
    auto* resident = person->add_component<SettlementResidentComponent>();
    resident->rng_state = 1U;
    resident->hearth_assigned = true;
    resident->errand = SettlementErrand::WalkingTo;
    resident->errand_x =
        person->get_component<Engine::Core::TransformComponent>()->position.x;
    resident->focus_z = 8.0F;
  }
  Game::Systems::SettlementLifeSystem system;
  system.update(&world, 0.1F);
  EXPECT_NEAR(first->get_component<Engine::Core::TransformComponent>()->desired_yaw,
              90.0F,
              0.01F);
  EXPECT_NEAR(second->get_component<Engine::Core::TransformComponent>()->desired_yaw,
              -90.0F,
              0.01F);
}

TEST_F(SettlementLifeSystemTest, AGroupSettingOutTogetherChoosesSeparateStops) {
  Engine::Core::World world;
  for (int i = 0; i < 10; ++i) {
    auto* person = add_villager(world, 1, 0.0F, 0.0F);
    auto* resident = person->add_component<SettlementResidentComponent>();
    resident->hearth_assigned = true;
    // Exercise contention even if the saved random states are identical.
    resident->rng_state = 42U;
  }
  Game::Systems::SettlementLifeSystem system;
  system.update(&world, 0.1F);
  std::set<std::pair<float, float>> stops;
  for (auto [id, resident] : world.view<const SettlementResidentComponent>()) {
    (void)id;
    if (resident.errand == SettlementErrand::WalkingTo) {
      EXPECT_TRUE(stops.emplace(resident.errand_x, resident.errand_z).second);
    } else {
      EXPECT_EQ(resident.errand, SettlementErrand::Working);
      EXPECT_FALSE(resident.is_labouring());
    }
  }
  EXPECT_GT(stops.size(), 1U);
}

TEST_F(SettlementLifeSystemTest, TenNewResidentsStaggerTheirFirstErrand) {
  Engine::Core::World world;
  for (int i = 0; i < 10; ++i) {
    auto* person = add_villager(world, 1, static_cast<float>(i), 0.0F);
    auto* resident = person->add_component<SettlementResidentComponent>();
    resident->hearth_assigned = true;
  }
  Game::Systems::SettlementLifeSystem system;
  system.update(&world, 0.1F);
  std::set<int> departures;
  for (auto [id, resident] : world.view<const SettlementResidentComponent>()) {
    (void)id;
    departures.insert(static_cast<int>(resident.think_cooldown * 2.0F));
  }
  EXPECT_GE(departures.size(), 5U);
}

TEST_F(SettlementLifeSystemTest, AVillagerInOpenCountryIsLeftAlone) {
  Engine::Core::World world;
  auto* villager = add_villager(world, 1, 60.0F, 60.0F);

  Game::Systems::SettlementLifeSystem system;
  run_for(system, world, 3.0F);

  EXPECT_EQ(villager->get_component<SettlementResidentComponent>(), nullptr);
}

TEST_F(SettlementLifeSystemTest, AVillagerTheCommanderIsUsingIsNotAdopted) {
  Engine::Core::World world;
  add_home(world, 1, 0.0F, 0.0F);
  auto* villager = add_villager(world, 1, 4.0F, 0.0F);
  villager->add_component<Engine::Core::PlayerOrderIntentComponent>();

  Game::Systems::SettlementLifeSystem system;
  run_for(system, world, 3.0F);

  EXPECT_EQ(villager->get_component<SettlementResidentComponent>(), nullptr);
}

TEST_F(SettlementLifeSystemTest, AVillagerThePlayerMovesStopsBeingAResident) {
  Engine::Core::World world;
  add_home(world, 1, 0.0F, 0.0F);
  auto* villager = add_villager(world, 1, 4.0F, 0.0F);

  Game::Systems::SettlementLifeSystem system;
  run_for(system, world, 3.0F);
  ASSERT_NE(villager->get_component<SettlementResidentComponent>(), nullptr);

  Game::Systems::OrderService::prepare_for_move(
      villager, Game::Systems::MoveOrderKind::PlayerMove, false);
  villager->remove_component<Engine::Core::PlayerOrderIntentComponent>();
  run_for(system, world, 5.0F);

  const auto* resident = villager->get_component<SettlementResidentComponent>();
  ASSERT_NE(resident, nullptr);
  EXPECT_TRUE(resident->released);
  EXPECT_EQ(resident->errand, SettlementErrand::Settling);
}

TEST_F(SettlementLifeSystemTest, AVillagerThePlayerMovedIsNeverReadopted) {
  Engine::Core::World world;
  add_home(world, 1, 0.0F, 0.0F);
  auto* villager = add_villager(world, 1, 4.0F, 0.0F);

  Game::Systems::OrderService::prepare_for_move(
      villager, Game::Systems::MoveOrderKind::PlayerMove, false);
  villager->remove_component<Engine::Core::PlayerOrderIntentComponent>();

  Game::Systems::SettlementLifeSystem system;
  run_for(system, world, 6.0F);

  const auto* resident = villager->get_component<SettlementResidentComponent>();
  ASSERT_NE(resident, nullptr);
  EXPECT_TRUE(resident->released);
}

TEST_F(SettlementLifeSystemTest, ResidentsRunFromAnArmedEnemy) {
  Engine::Core::World world;
  add_home(world, 1, 0.0F, 0.0F);
  auto* villager = add_villager(world, 1, 4.0F, 0.0F);

  Game::Systems::SettlementLifeSystem system;
  run_for(system, world, 3.0F);
  ASSERT_NE(villager->get_component<SettlementResidentComponent>(), nullptr);

  add_spearman(world, 2, 9.0F, 0.0F);
  run_for(system, world, 1.0F);

  const auto* resident = villager->get_component<SettlementResidentComponent>();
  ASSERT_NE(resident, nullptr);
  EXPECT_EQ(resident->errand, SettlementErrand::Fleeing);

  EXPECT_LT(resident->errand_x, 4.0F);
}

TEST_F(SettlementLifeSystemTest, AFriendlyGarrisonIsNotAThreat) {
  Engine::Core::World world;
  add_home(world, 1, 0.0F, 0.0F);
  auto* villager = add_villager(world, 1, 4.0F, 0.0F);
  add_spearman(world, 1, 6.0F, 0.0F);

  Game::Systems::SettlementLifeSystem system;
  run_for(system, world, 4.0F);

  const auto* resident = villager->get_component<SettlementResidentComponent>();
  ASSERT_NE(resident, nullptr);
  EXPECT_NE(resident->errand, SettlementErrand::Fleeing);
}

TEST_F(SettlementLifeSystemTest, ASwordSwungBesideThemSendsResidentsRunning) {
  Engine::Core::World world;
  add_home(world, 1, 0.0F, 0.0F);
  auto* villager = add_villager(world, 1, 6.0F, 0.0F);

  Game::Systems::SettlementLifeSystem system;
  run_for(system, world, 3.0F);
  auto const* resident = villager->get_component<SettlementResidentComponent>();
  ASSERT_NE(resident, nullptr);

  auto const& place =
      villager->get_component<Engine::Core::TransformComponent>()->position;
  auto* general = add_spearman(world, 1, place.x + 2.0F, place.z);
  general->add_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
  auto* action = general->add_component<Engine::Core::RpgCommanderActionComponent>();
  run_for(system, world, 1.0F);
  EXPECT_NE(resident->errand, SettlementErrand::Fleeing)
      << "a general who keeps his sword still frightens nobody";

  action->action_running = true;
  run_for(system, world, 0.4F);
  EXPECT_EQ(resident->errand, SettlementErrand::Fleeing);

  action->action_running = false;
  run_for(system, world, 1.0F);
  EXPECT_EQ(resident->errand, SettlementErrand::Fleeing)
      << "nobody strolls back the moment the blade stops";
  run_for(system, world, 6.0F);
  EXPECT_NE(resident->errand, SettlementErrand::Fleeing);
}

TEST_F(SettlementLifeSystemTest, AVillagerAlreadyInAFightIsLeftToTheCombatSystem) {
  Engine::Core::World world;
  add_home(world, 1, 0.0F, 0.0F);
  auto* villager = add_villager(world, 1, 4.0F, 0.0F);

  Game::Systems::SettlementLifeSystem system;
  run_for(system, world, 3.0F);

  auto* raider = add_spearman(world, 2, 8.0F, 0.0F);
  auto* target = villager->add_component<Engine::Core::AttackTargetComponent>();
  target->target_id = raider->get_id();

  run_for(system, world, 1.0F);

  ASSERT_NE(villager->get_component<Engine::Core::AttackTargetComponent>(), nullptr);
  const auto* resident = villager->get_component<SettlementResidentComponent>();
  ASSERT_NE(resident, nullptr);
  EXPECT_EQ(resident->errand, SettlementErrand::Settling);
  EXPECT_FALSE(resident->is_labouring());
}

} // namespace
