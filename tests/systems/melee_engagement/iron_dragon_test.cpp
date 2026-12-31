#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "core/event_manager.h"
#include "game/core/nav_profile.h"
#include "game/systems/combat_system/attack_chase.h"
#include "game/systems/combat_system/attack_processor.h"
#include "game/systems/combat_system/combat_action_processor.h"
#include "game/systems/combat_system/combat_hit_resolver.h"
#include "game/systems/combat_system/combat_utils.h"
#include "game/systems/combat_system/iron_dragon_breath.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/projectile_system.h"
#include "game/systems/runtime_system_registry.h"
#include "tests/systems/melee_engagement/fixture.h"
#include "units/iron_dragon_geometry.h"

namespace TestSupport::Melee {

TEST_F(MeleeEngagementTest, IronDragonReleasesFireFromItsJawsAndBurnsEnemyRanks) {
  using namespace Game::Systems;
  namespace Dragon = Game::Units::IronDragonGeometry;
  Engine::Core::World world;
  world.add_system(std::make_unique<ProjectileSystem>());
  auto* dragon = spawn(world,
                       Game::Units::SpawnType::IronDragon,
                       1,
                       {0.0F, 0.0F, 0.0F},
                       NationID::IronSepulcher);
  ASSERT_NE(dragon, nullptr);
  EXPECT_TRUE(world.has<Engine::Core::UndeadComponent>(dragon->get_id()));
  auto const* attack = world.try_get<AttackComponent>(dragon->get_id());
  ASSERT_NE(attack, nullptr);
  EXPECT_FALSE(attack->can_melee);
  auto const soldier = [&](float x, int owner) {
    auto* entity = world.create_entity();
    world.emplace<TransformComponent>(entity->get_id(), x, 0.0F, 6.0F);
    auto* unit = world.emplace<UnitComponent>(entity->get_id(), 200, 200, 1.0F, 12.0F);
    unit->owner_id = owner;
    unit->render_individuals_per_unit_override = 1;
    return entity;
  };
  auto* front = soldier(0.0F, 2);
  auto* flank = soldier(1.5F, 2);
  auto* ally = soldier(-1.0F, 1);
  auto const query = Combat::build_combat_query_context(&world);
  Combat::process_attacks(&world, query, 0.05F);
  auto* projectiles = world.get_system<ProjectileSystem>();
  ASSERT_NE(projectiles, nullptr);
  EXPECT_TRUE(projectiles->projectiles().empty());
  auto const* action =
      world.try_get<Engine::Core::RpgCommanderActionComponent>(dragon->get_id());
  ASSERT_NE(action, nullptr);
  float const windup = action->action_duration * Dragon::k_breath_release;
  EXPECT_GT(windup, 1.F);
  Combat::process_authored_combat_action(&world, *dragon, windup - .01F);
  EXPECT_TRUE(projectiles->projectiles().empty());
  Combat::process_authored_combat_action(&world, *dragon, .02F);
  ASSERT_EQ(projectiles->projectiles().size(), 1U);
  auto const& shot = projectiles->projectiles().front();
  EXPECT_EQ(shot->get_kind(), ProjectileKind::Fireball);
  EXPECT_EQ(shot->get_target_id(), front->get_id());
  auto const* breath =
      world.try_get<Engine::Core::SpecialAttackComponent>(dragon->get_id());
  ASSERT_NE(breath, nullptr);
  EXPECT_FLOAT_EQ(shot->get_scale(), breath->splash_radius);
  EXPECT_FLOAT_EQ(shot->get_start().y(), Dragon::k_mouth_height);
  EXPECT_FLOAT_EQ(shot->get_start().z(), Dragon::k_mouth_forward);
  EXPECT_EQ(world.try_get<UnitComponent>(front->get_id())->health, 200);
  projectiles->update(&world, 1.0F);
  EXPECT_LT(world.try_get<UnitComponent>(front->get_id())->health, 200);
  EXPECT_LT(world.try_get<UnitComponent>(flank->get_id())->health, 200);
  EXPECT_TRUE(world.has<Engine::Core::BurningStatusComponent>(flank->get_id()));
  EXPECT_EQ(world.try_get<UnitComponent>(ally->get_id())->health, 200);
  EXPECT_FALSE(world.has<Engine::Core::BurningStatusComponent>(ally->get_id()));
  EXPECT_EQ(world.entities_with<Engine::Core::FirePatchComponent>().size(), 1U);
}

TEST_F(MeleeEngagementTest, ScatteringLeavesTheDragonBurningEmptyGround) {
  using namespace Game::Systems;
  using namespace Engine::Core;
  World world;
  world.add_system(std::make_unique<ProjectileSystem>());
  auto* dragon = spawn(
      world, Game::Units::SpawnType::IronDragon, 2, {0, 0, 0}, NationID::IronSepulcher);
  ASSERT_NE(dragon, nullptr);
  auto const enemy = world.create_entity()->get_id();
  world.emplace<TransformComponent>(enemy, 0.F, 0.F, 6.F);
  auto* unit = world.emplace<UnitComponent>(enemy, 200, 200, 1.F, 12.F);
  unit->owner_id = 1;
  unit->render_individuals_per_unit_override = 1;
  auto const query = Combat::build_combat_query_context(&world);
  Combat::process_attacks(&world, query, .05F);
  auto const* fire = world.try_get<SpecialAttackComponent>(dragon->get_id());
  ASSERT_NE(fire, nullptr);
  ASSERT_TRUE(fire->breath_target);
  EXPECT_EQ(*fire->breath_target, QVector3D(0, 0, 6));

  // Escape both the marked ground and the dragon's range during the wind-up.
  world.try_get<TransformComponent>(enemy)->position.x = 8.F;
  Combat::process_attacks(&world, query, .3F);
  Combat::process_authored_combat_action(&world, *dragon, 1.15F);
  auto* projectiles = world.get_system<ProjectileSystem>();
  ASSERT_NE(projectiles, nullptr);
  ASSERT_EQ(projectiles->projectiles().size(), 1U);
  auto const& shot = projectiles->projectiles().front();
  EXPECT_FLOAT_EQ(shot->get_end().x(), 0.F);
  EXPECT_FLOAT_EQ(shot->get_end().z(), 6.F);
  projectiles->update(&world, 1.F);
  EXPECT_EQ(world.try_get<UnitComponent>(enemy)->health, 200);
  EXPECT_FALSE(world.has<BurningStatusComponent>(enemy));
  EXPECT_EQ(world.entities_with<FirePatchComponent>().size(), 1U);
}

TEST_F(MeleeEngagementTest, DragonChoosesVisibleGroupsButRespectsExplicitOrders) {
  using namespace Game::Systems;
  using namespace Engine::Core;
  World world;
  auto make_unit = [&](int owner, float x, float z) {
    auto* entity = world.create_entity();
    world.emplace<TransformComponent>(entity->get_id(), x, 0.F, z);
    auto* unit = world.emplace<UnitComponent>(entity->get_id(), 200, 200, 1.F, 12.F);
    unit->owner_id = owner;
    unit->render_individuals_per_unit_override = 1;
    return entity;
  };
  auto* dragon = make_unit(1, 0.F, 0.F);
  auto const id = dragon->get_id();
  world.try_get<UnitComponent>(id)->spawn_type = Game::Units::SpawnType::IronDragon;
  world.emplace<SpecialAttackComponent>(id)->splash_radius = 2.8F;
  world.emplace<AttackComponent>(id, 7.5F, 60, 2.8F);
  auto* scout = make_unit(2, 0.F, 1.F);
  make_unit(1, 0.F, 1.2F);
  auto* hidden = make_unit(2, 0.F, 1.5F);
  world.emplace<ForestCoverComponent>(hidden->get_id())->concealed = true;
  auto* centre = make_unit(2, 0.F, 6.F);
  make_unit(2, 1.5F, 6.F);
  auto const query = Combat::build_combat_query_context(&world);
  EXPECT_EQ(Combat::dragon_breath_target(query, *dragon, *scout, 7.5F), centre);

  auto* order = world.emplace<AttackTargetComponent>(id);
  order->target_id = scout->get_id();
  order->is_player_command = true;
  EXPECT_EQ(Combat::dragon_breath_target(query, *dragon, *scout, 7.5F), scout);
}

TEST_F(MeleeEngagementTest, DragonBanksOnceAfterReleaseAndNeverWhileHolding) {
  using namespace Game::Systems;
  using namespace Engine::Core;
  World world;
  auto* dragon = world.create_entity();
  auto const id = dragon->get_id();
  auto* unit = world.emplace<UnitComponent>(id, 1100, 1100, 4.5F, 18.F);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::IronDragon;
  world.emplace<AIControlledComponent>(id);
  world.emplace<AttackComponent>(id, 7.5F, 60, 2.8F);
  world.emplace<TransformComponent>(id, 0.F, 0.F, 0.F);
  world.emplace<SpecialAttackComponent>(id);
  auto* target = world.create_entity();
  auto const foe = target->get_id();
  auto* enemy = world.emplace<UnitComponent>(foe, 200, 200, 1.F, 12.F);
  enemy->owner_id = 2;
  enemy->render_individuals_per_unit_override = 1;
  world.emplace<TransformComponent>(foe, 0.F, 0.F, 6.F);
  world.emplace<AttackTargetComponent>(id)->target_id = foe;
  auto* action = world.emplace<RpgCommanderActionComponent>(id);
  action->active_target_id = foe;
  action->action_running = true;
  Combat::commit_dragon_breath(world, *dragon, *target);
  std::vector<CommandService::MoveIntent> intents;
  EXPECT_TRUE(Combat::continue_dragon_pass(world, *dragon, false, intents));
  EXPECT_TRUE(intents.empty());
  action->action_running = false;
  action->action_completed = true;
  action->last_hit_target_id = foe;
  EXPECT_TRUE(Combat::continue_dragon_pass(world, *dragon, false, intents));
  EXPECT_TRUE(Combat::continue_dragon_pass(world, *dragon, false, intents));
  ASSERT_EQ(intents.size(), 1U);
  EXPECT_GT(std::abs(intents.front().target.x()), 2.F);
  EXPECT_LT((intents.front().target - QVector3D(0, 0, 6)).length(), 7.5F);
  EXPECT_FALSE(Combat::continue_dragon_pass(world, *dragon, true, intents));

  action->action_running = true;
  Combat::commit_dragon_breath(world, *dragon, *target);
  action->action_running = false;
  world.emplace<HoldModeComponent>(id)->active = true;
  EXPECT_FALSE(Combat::continue_dragon_pass(world, *dragon, false, intents));
  EXPECT_EQ(intents.size(), 1U);
}

TEST(IronDragonPassTest, FirePatchHonoursTheMarkedRadiusAndExcludesFlyers) {
  using namespace Engine::Core;
  World world;
  auto* embers = world.create_entity();
  auto const id = embers->get_id();
  world.emplace<TransformComponent>(id, 0.F, 0.F, 0.F);
  auto* fire = world.emplace<FirePatchComponent>(id);
  fire->centre_only = true;
  fire->radius = 2.1F;
  fire->attacker_owner_id = 1;
  auto* target = world.create_entity();
  auto* unit = world.emplace<UnitComponent>(target->get_id(), 200, 200, 1.F, 12.F);
  unit->owner_id = 2;
  auto* at = world.emplace<TransformComponent>(target->get_id(), 2.11F, 0.F, 0.F);
  auto const burns = [&] {
    return Game::Systems::Combat::apply_fire_patch_contact_effect(
        &world, *embers, *target);
  };
  EXPECT_FALSE(burns());
  at->position.x = 2.09F;
  unit->spawn_type = Game::Units::SpawnType::IronDragon;
  EXPECT_FALSE(burns());
  unit->spawn_type = Game::Units::SpawnType::Archer;
  EXPECT_TRUE(burns());
  EXPECT_TRUE(world.has<BurningStatusComponent>(target->get_id()));
}

TEST(IronDragonPassTest, MissileAimFollowsTheAttackClockAndReturnsToCruise) {
  namespace Dragon = Game::Units::IronDragonGeometry;
  using Game::Systems::Combat::missile_target_height;
  Engine::Core::StandaloneEntity dragon(1);
  auto* unit = dragon->add_component<UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::IronDragon;
  auto height = [&] {
    return missile_target_height(&dragon.entity(), .85F);
  };
  EXPECT_FLOAT_EQ(height(), Dragon::k_flight_height);
  auto* action = dragon->add_component<Engine::Core::RpgCommanderActionComponent>();
  action->action_running = true;
  action->normalized_action_time = Dragon::k_breath_release;
  EXPECT_FLOAT_EQ(height(), Dragon::flight_height(Dragon::k_breath_release));
  EXPECT_LT(height(), Dragon::k_flight_height - 2.F);
  action->action_running = false;
  EXPECT_FLOAT_EQ(height(), Dragon::k_flight_height);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  EXPECT_FLOAT_EQ(height(), .85F);
}

TEST_F(MeleeEngagementTest, IronDragonEscapesMeleeButArchersCanShootItDown) {
  using namespace Game::Systems;
  using Game::Units::SpawnType;
  Engine::Core::World world;
  world.add_system(std::make_unique<ProjectileSystem>());
  auto* dragon =
      spawn(world, SpawnType::IronDragon, 2, {0, 0, 0}, NationID::IronSepulcher);
  auto* sword =
      spawn(world, SpawnType::Swordsman, 1, {0, 0, 0.1F}, NationID::RomanRepublic);
  auto* archer =
      spawn(world, SpawnType::Archer, 1, {0, 0, -5}, NationID::RomanRepublic);
  ASSERT_NE(dragon, nullptr);
  ASSERT_NE(sword, nullptr);
  ASSERT_NE(archer, nullptr);
  order_attack(*sword, *dragon);
  order_attack(*archer, *dragon);
  auto* bow = world.try_get<AttackComponent>(archer->get_id());
  ASSERT_NE(bow, nullptr);
  bow->time_since_last = bow->cooldown;
  auto const query = Combat::build_combat_query_context(&world);
  Combat::process_attacks(&world, query, 0.05F);
  EXPECT_FALSE(world.try_get<AttackComponent>(sword->get_id())->in_melee_lock);
  EXPECT_FALSE(world.has<Engine::Core::AttackTargetComponent>(sword->get_id()));
  EXPECT_FALSE(Combat::is_in_range(sword, dragon, 1.5F));
  EXPECT_TRUE(Combat::is_ranged_mode(world.try_get<AttackComponent>(dragon->get_id())));

  Combat::process_authored_combat_action(&world, *archer, 0.5F);
  auto* projectiles = world.get_system<ProjectileSystem>();
  ASSERT_NE(projectiles, nullptr);
  ASSERT_FALSE(projectiles->projectiles().empty());
  for (auto const& arrow : projectiles->projectiles()) {
    EXPECT_EQ(arrow->get_target_id(), dragon->get_id());
    EXPECT_GT(arrow->get_end().y(), 2.0F);
  }
  auto const* health = world.try_get<UnitComponent>(dragon->get_id());
  int const before = health->health;
  projectiles->update(&world, 1.0F);
  EXPECT_LT(health->health, before);
}

} // namespace TestSupport::Melee
