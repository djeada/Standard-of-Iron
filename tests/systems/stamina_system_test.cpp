#include <gtest/gtest.h>

#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/world.h"
#include "systems/stamina_system.h"
#include "tests/support/movement_test_access.h"
#include "units/spawn_type.h"

using namespace Engine::Core;
using namespace Game::Systems;

class StaminaSystemTest : public ::testing::Test {
protected:
  void SetUp() override { world = std::make_unique<World>(); }

  void TearDown() override { world.reset(); }

  std::unique_ptr<World> world;
  StaminaSystem stamina_system;
};

TEST_F(StaminaSystemTest, StaminaDepletesWhileRunning) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit_comp->spawn_type = Game::Units::SpawnType::Archer;

  auto* movement = unit->add_component<MovementComponent>();
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 1.0F);

  auto* stamina = unit->add_component<StaminaComponent>();
  stamina->stamina = 100.0F;
  stamina->max_stamina = 100.0F;
  stamina->depletion_rate = 20.0F;
  stamina->run_requested = true;

  stamina_system.update(world.get(), 1.0F);

  EXPECT_TRUE(stamina->is_running);
  EXPECT_FLOAT_EQ(stamina->stamina, 80.0F);
}

TEST_F(StaminaSystemTest, ALedCommanderRunsFreelyUntilAnEnemyIsNear) {
  auto const stand = [&](int owner, Game::Units::SpawnType type, float z) {
    auto* unit = world->create_entity();
    unit->add_component<TransformComponent>(0.0F, 0.0F, z);
    auto* body = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
    body->owner_id = owner;
    body->spawn_type = type;
    return unit;
  };
  auto* commander = stand(1, Game::Units::SpawnType::RomanLegionOrganizer, 0.0F);
  commander->add_component<CommanderComponent>()->fpv_controlled = true;
  MovementTestAccess::set_vz(*commander->add_component<MovementComponent>(), 5.0F);
  auto* stamina = commander->add_component<StaminaComponent>();
  stamina->stamina = 50.0F;
  stamina->max_stamina = 100.0F;
  stamina->depletion_rate = 20.0F;
  stamina->regen_rate = 10.0F;
  stamina->run_requested = true;
  auto* enemy = stand(2, Game::Units::SpawnType::Archer, 40.0F);

  stamina_system.update(world.get(), 1.0F);
  EXPECT_TRUE(stamina->is_running);
  EXPECT_FLOAT_EQ(stamina->stamina, 60.0F)
      << "nobody to fight: he gets his breath back";

  enemy->get_component<TransformComponent>()->position.z = 12.0F;
  world->spatial_index().invalidate();
  stamina_system.update(world.get(), 1.0F);
  EXPECT_TRUE(stamina->is_running);
  EXPECT_FLOAT_EQ(stamina->stamina, 40.0F)
      << "with an enemy near a sprint has its price";
}

TEST_F(StaminaSystemTest, StaminaRegeneratesWhenNotRunning) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit_comp->spawn_type = Game::Units::SpawnType::Archer;

  auto* movement = unit->add_component<MovementComponent>();
  MovementTestAccess::set_vx(*movement, 0.0F);
  MovementTestAccess::set_vz(*movement, 0.0F);

  auto* stamina = unit->add_component<StaminaComponent>();
  stamina->stamina = 50.0F;
  stamina->max_stamina = 100.0F;
  stamina->regen_rate = 10.0F;
  stamina->run_requested = false;

  stamina_system.update(world.get(), 1.0F);

  EXPECT_FALSE(stamina->is_running);
  EXPECT_FLOAT_EQ(stamina->stamina, 60.0F);
}

TEST_F(StaminaSystemTest, StaminaDoesNotExceedMax) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit_comp->spawn_type = Game::Units::SpawnType::Archer;

  auto* movement = unit->add_component<MovementComponent>();
  MovementTestAccess::set_vx(*movement, 0.0F);
  MovementTestAccess::set_vz(*movement, 0.0F);

  auto* stamina = unit->add_component<StaminaComponent>();
  stamina->stamina = 95.0F;
  stamina->max_stamina = 100.0F;
  stamina->regen_rate = 20.0F;
  stamina->run_requested = false;

  stamina_system.update(world.get(), 1.0F);

  EXPECT_FLOAT_EQ(stamina->stamina, 100.0F);
}

TEST_F(StaminaSystemTest, RunningStopsWhenStaminaDepleted) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit_comp->spawn_type = Game::Units::SpawnType::Archer;

  auto* movement = unit->add_component<MovementComponent>();
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 1.0F);

  auto* stamina = unit->add_component<StaminaComponent>();
  stamina->stamina = 5.0F;
  stamina->max_stamina = 100.0F;
  stamina->depletion_rate = 20.0F;
  stamina->run_requested = true;
  stamina->is_running = true;

  stamina_system.update(world.get(), 1.0F);

  EXPECT_FALSE(stamina->is_running);
  EXPECT_FLOAT_EQ(stamina->stamina, 0.0F);
}

TEST_F(StaminaSystemTest, ExhaustedRunnerStillRegeneratesWhileRunIsHeld) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit_comp->spawn_type = Game::Units::SpawnType::Archer;

  auto* movement = unit->add_component<MovementComponent>();
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 1.0F);

  auto* stamina = unit->add_component<StaminaComponent>();
  stamina->stamina = 0.0F;
  stamina->max_stamina = 100.0F;
  stamina->regen_rate = 10.0F;
  stamina->depletion_rate = 20.0F;

  stamina->run_requested = true;
  stamina->is_running = false;

  stamina_system.update(world.get(), 1.0F);

  EXPECT_FALSE(stamina->is_running);
  EXPECT_FLOAT_EQ(stamina->stamina, 10.0F);

  stamina_system.update(world.get(), 0.1F);
  EXPECT_TRUE(stamina->is_running);
  EXPECT_FLOAT_EQ(stamina->stamina, 8.0F);
}

TEST_F(StaminaSystemTest, ARunnerOutOfBreathWalksUntilHisSecondWind) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit_comp->spawn_type = Game::Units::SpawnType::Archer;
  auto* movement = unit->add_component<MovementComponent>();
  MovementTestAccess::set_vx(*movement, 1.0F);

  auto* stamina = unit->add_component<StaminaComponent>();
  stamina->initialize_from_stats(100.0F, 10.0F, 20.0F);
  stamina->stamina = 5.0F;
  stamina->is_running = true;
  stamina->run_requested = true;

  constexpr float k_dt = 0.05F;
  int changes_of_gait = 0;
  bool was_running = true;
  bool saw_winded = false;
  for (int tick = 0; tick < 400; ++tick) {
    stamina_system.update(world.get(), k_dt);
    saw_winded = saw_winded || stamina->winded;
    changes_of_gait += stamina->is_running != was_running ? 1 : 0;
    if (stamina->is_running && !was_running) {
      EXPECT_GE(stamina->stamina,
                (100.0F * StaminaComponent::k_second_breath_share) - 2.0F)
          << "he broke into a run again before he had his breath back";
    }
    was_running = stamina->is_running;
  }
  EXPECT_TRUE(saw_winded);
  EXPECT_LE(changes_of_gait, 9)
      << "holding run on empty lungs made him start and stop over and over";
}

TEST_F(StaminaSystemTest, CatapultsCannotRun) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit_comp->spawn_type = Game::Units::SpawnType::Catapult;

  auto* movement = unit->add_component<MovementComponent>();
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 1.0F);

  auto* stamina = unit->add_component<StaminaComponent>();
  stamina->stamina = 100.0F;
  stamina->max_stamina = 100.0F;
  stamina->run_requested = true;

  stamina_system.update(world.get(), 1.0F);

  EXPECT_FALSE(stamina->is_running);
  EXPECT_FALSE(stamina->run_requested);
}

TEST_F(StaminaSystemTest, BallistasCannotRun) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit_comp->spawn_type = Game::Units::SpawnType::Ballista;

  auto* movement = unit->add_component<MovementComponent>();
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 1.0F);

  auto* stamina = unit->add_component<StaminaComponent>();
  stamina->stamina = 100.0F;
  stamina->max_stamina = 100.0F;
  stamina->run_requested = true;

  stamina_system.update(world.get(), 1.0F);

  EXPECT_FALSE(stamina->is_running);
  EXPECT_FALSE(stamina->run_requested);
}

TEST_F(StaminaSystemTest, InfantryCanRun) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit_comp->spawn_type = Game::Units::SpawnType::Swordsman;

  auto* movement = unit->add_component<MovementComponent>();
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 1.0F);

  auto* stamina = unit->add_component<StaminaComponent>();
  stamina->stamina = 100.0F;
  stamina->max_stamina = 100.0F;
  stamina->run_requested = true;

  stamina_system.update(world.get(), 1.0F);

  EXPECT_TRUE(stamina->is_running);
}

TEST_F(StaminaSystemTest, CavalryCanRun) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit_comp->spawn_type = Game::Units::SpawnType::MountedSwordsman;

  auto* movement = unit->add_component<MovementComponent>();
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 1.0F);

  auto* stamina = unit->add_component<StaminaComponent>();
  stamina->stamina = 100.0F;
  stamina->max_stamina = 100.0F;
  stamina->run_requested = true;

  stamina_system.update(world.get(), 1.0F);

  EXPECT_TRUE(stamina->is_running);
}

TEST_F(StaminaSystemTest, NoRunningWhenStationary) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit_comp->spawn_type = Game::Units::SpawnType::Archer;

  auto* movement = unit->add_component<MovementComponent>();
  MovementTestAccess::set_vx(*movement, 0.0F);
  MovementTestAccess::set_vz(*movement, 0.0F);

  auto* stamina = unit->add_component<StaminaComponent>();
  stamina->stamina = 100.0F;
  stamina->max_stamina = 100.0F;
  stamina->run_requested = true;

  stamina_system.update(world.get(), 1.0F);

  EXPECT_FALSE(stamina->is_running);
  EXPECT_FLOAT_EQ(stamina->stamina, 100.0F);
}
