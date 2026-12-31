#include <algorithm>
#include <cstdint>
#include <gtest/gtest.h>

#include "core/component.h"
#include "core/ownership_constants.h"
#include "core/world.h"
#include "systems/building_collision_registry.h"
#include "systems/combat_system/attack_processor.h"
#include "systems/combat_system/auto_engagement.h"
#include "systems/combat_system/combat_utils.h"
#include "systems/combat_system/target_rules.h"
#include "systems/owner_registry.h"
#include "tests/support/movement_test_access.h"
#include "tests/systems/combat_mode/fixture.h"
#include "units/spawn_type.h"
#include "wildlife/wildlife_species.h"

namespace Tests::CombatMode {

using namespace Engine::Core;
using namespace Game::Systems;

TEST_F(CombatModeTest, NearestEnemyPrefersClosestValidUnit) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;

  auto* building = world->create_entity();
  building->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* building_unit = building->add_component<UnitComponent>(500, 500, 0.0F, 12.0F);
  building_unit->owner_id = 2;
  building->add_component<BuildingComponent>();

  auto* pending_enemy = world->create_entity();
  pending_enemy->add_component<TransformComponent>(1.5F, 0.0F, 0.0F);
  auto* pending_unit =
      pending_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  pending_unit->owner_id = 2;
  pending_enemy->add_component<PendingRemovalComponent>();

  auto* nearest_enemy = world->create_entity();
  nearest_enemy->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* nearest_unit =
      nearest_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  nearest_unit->owner_id = 2;

  auto* far_enemy = world->create_entity();
  far_enemy->add_component<TransformComponent>(4.0F, 0.0F, 0.0F);
  auto* far_unit = far_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  far_unit->owner_id = 2;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  auto* target =
      Game::Systems::Combat::find_nearest_enemy(attacker, query_context, 10.0F);

  ASSERT_NE(target, nullptr);
  EXPECT_EQ(target->get_id(), nearest_enemy->get_id());
}

TEST_F(CombatModeTest, NearestEnemyIgnoresAlliesDeadAndRemovedUnits) {
  auto& owners = OwnerRegistry::instance();
  owners.register_owner_with_id(1, OwnerType::Player, "Player");
  owners.register_owner_with_id(2, OwnerType::AI, "Ally");
  owners.register_owner_with_id(3, OwnerType::AI, "Enemy");
  owners.set_owner_team(1, 1);
  owners.set_owner_team(2, 1);
  owners.set_owner_team(3, 2);

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;

  auto* ally = world->create_entity();
  ally->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* ally_unit = ally->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  ally_unit->owner_id = 2;

  auto* dead_enemy = world->create_entity();
  dead_enemy->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* dead_unit = dead_enemy->add_component<UnitComponent>(0, 100, 1.0F, 12.0F);
  dead_unit->owner_id = 3;

  auto* removed_enemy = world->create_entity();
  removed_enemy->add_component<TransformComponent>(3.0F, 0.0F, 0.0F);
  auto* removed_unit =
      removed_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  removed_unit->owner_id = 3;
  removed_enemy->add_component<PendingRemovalComponent>();

  auto* valid_enemy = world->create_entity();
  valid_enemy->add_component<TransformComponent>(4.0F, 0.0F, 0.0F);
  auto* valid_unit = valid_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  valid_unit->owner_id = 3;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  auto* target =
      Game::Systems::Combat::find_nearest_enemy(attacker, query_context, 10.0F);

  ASSERT_NE(target, nullptr);
  EXPECT_EQ(target->get_id(), valid_enemy->get_id());
}

TEST_F(CombatModeTest, CombatQueryContextSkipsRemovedAndDeadSpatialEntries) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;

  auto* removed_enemy = world->create_entity();
  removed_enemy->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* removed_unit =
      removed_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  removed_unit->owner_id = 2;
  removed_enemy->add_component<PendingRemovalComponent>();

  auto* dead_enemy = world->create_entity();
  dead_enemy->add_component<TransformComponent>(1.5F, 0.0F, 0.0F);
  auto* dead_unit = dead_enemy->add_component<UnitComponent>(0, 100, 1.0F, 12.0F);
  dead_unit->owner_id = 2;

  auto* building = world->create_entity();
  building->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* building_unit = building->add_component<UnitComponent>(500, 500, 0.0F, 12.0F);
  building_unit->owner_id = 2;
  building->add_component<BuildingComponent>();

  auto* valid_enemy = world->create_entity();
  valid_enemy->add_component<TransformComponent>(2.5F, 0.0F, 0.0F);
  auto* valid_unit = valid_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  valid_unit->owner_id = 2;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());

  EXPECT_EQ(query_context.find_entity(removed_enemy->get_id()), nullptr);
  EXPECT_EQ(query_context.find_entity(dead_enemy->get_id()), nullptr);
  EXPECT_EQ(query_context.find_entity(valid_enemy->get_id()), valid_enemy);
  EXPECT_TRUE(query_context.hostile(1, 2));
  EXPECT_FALSE(query_context.hostile(2, 2));
  EXPECT_FALSE(std::any_of(query_context.units.begin(),
                           query_context.units.end(),
                           [removed_enemy, dead_enemy](Entity* entity) {
                             return entity == removed_enemy || entity == dead_enemy;
                           }));

  std::uint64_t scan_iterations = 0;
  auto* target = Game::Systems::Combat::find_nearest_enemy(
      attacker, query_context, 10.0F, &scan_iterations);

  ASSERT_NE(target, nullptr);
  EXPECT_EQ(target->get_id(), valid_enemy->get_id());
  EXPECT_EQ(scan_iterations, 2U);
}

TEST_F(CombatModeTest, EnemyValidityHelperAllowsBuildingsOnlyWhenRequested) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;

  auto* building = world->create_entity();
  building->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* building_unit = building->add_component<UnitComponent>(500, 500, 0.0F, 12.0F);
  building_unit->owner_id = 2;
  building->add_component<BuildingComponent>();

  EXPECT_FALSE(Game::Systems::Combat::may_attack(
      attacker_unit,
      building,
      {.intent = Game::Systems::Combat::EngagementIntent::Ordered,
       .allow_buildings = false}));
  EXPECT_TRUE(Game::Systems::Combat::may_attack(
      attacker_unit,
      building,
      {.intent = Game::Systems::Combat::EngagementIntent::Ordered,
       .allow_buildings = true}));
}

TEST_F(CombatModeTest, OnlyHostileWildlifeIsAcquiredWithoutAnOrder) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;

  auto* sheep = world->create_entity();
  sheep->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* sheep_unit = sheep->add_component<UnitComponent>(28, 28, 1.5F, 0.0F);
  sheep_unit->owner_id = Game::Core::NEUTRAL_OWNER_ID;
  sheep->add_component<WildlifeComponent>()->species = Game::Wildlife::Species::Sheep;

  auto* wolf = world->create_entity();
  wolf->add_component<TransformComponent>(4.0F, 0.0F, 0.0F);
  auto* wolf_unit = wolf->add_component<UnitComponent>(55, 55, 3.1F, 14.0F);
  wolf_unit->owner_id = Game::Core::NEUTRAL_OWNER_ID;
  auto* wolf_state = wolf->add_component<WildlifeComponent>();
  wolf_state->species = Game::Wildlife::Species::Wolf;

  EXPECT_TRUE(Game::Systems::Combat::may_attack(
      attacker_unit,
      sheep,
      {.intent = Game::Systems::Combat::EngagementIntent::Ordered,
       .allow_buildings = false}));
  EXPECT_TRUE(Game::Systems::Combat::may_attack(
      attacker_unit,
      wolf,
      {.intent = Game::Systems::Combat::EngagementIntent::Ordered,
       .allow_buildings = false}));
  EXPECT_FALSE(Game::Systems::Combat::may_attack(
      attacker_unit,
      sheep,
      {.intent = Game::Systems::Combat::EngagementIntent::AutoAcquired,
       .allow_buildings = false}));
  EXPECT_FALSE(Game::Systems::Combat::may_attack(
      attacker_unit,
      wolf,
      {.intent = Game::Systems::Combat::EngagementIntent::AutoAcquired,
       .allow_buildings = false}));

  {
    auto const query_context =
        Game::Systems::Combat::build_combat_query_context(world.get());
    EXPECT_EQ(Game::Systems::Combat::find_nearest_enemy(attacker, query_context, 10.0F),
              nullptr);
  }

  wolf_state->hostile_timer = 5.0F;
  EXPECT_TRUE(Game::Systems::Combat::may_attack(
      attacker_unit,
      wolf,
      {.intent = Game::Systems::Combat::EngagementIntent::AutoAcquired,
       .allow_buildings = false}));

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  auto* target =
      Game::Systems::Combat::find_nearest_enemy(attacker, query_context, 10.0F);

  ASSERT_NE(target, nullptr);
  EXPECT_EQ(target->get_id(), wolf->get_id());
}

TEST_F(CombatModeTest, AutoEngagementUsesNearestEnemyInsideGuardRadius) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Spearman;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  auto* guard_mode = attacker->add_component<GuardModeComponent>();
  guard_mode->active = true;
  guard_mode->guard_position_x = 0.0F;
  guard_mode->guard_position_z = 0.0F;
  guard_mode->guard_radius = 3.0F;

  auto* inside_enemy = world->create_entity();
  inside_enemy->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* inside_unit = inside_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  inside_unit->owner_id = 2;

  auto* outside_enemy = world->create_entity();
  outside_enemy->add_component<TransformComponent>(5.0F, 0.0F, 0.0F);
  auto* outside_unit =
      outside_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  outside_unit->owner_id = 2;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::AutoEngagement auto_engagement;
  auto_engagement.process(world.get(), query_context, 0.016F);

  auto* attack_target = attacker->get_component<AttackTargetComponent>();
  ASSERT_NE(attack_target, nullptr);
  EXPECT_EQ(attack_target->target_id, inside_enemy->get_id());
  EXPECT_TRUE(attack_target->should_chase)
      << "guard melee must close the distance inside its guard radius";
}

TEST_F(CombatModeTest, AutoEngagementKeepsGuardRangedUnitsFromChasing) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Archer;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = false;
  attack->can_ranged = true;
  attack->range = 8.0F;
  attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  auto* guard_mode = attacker->add_component<GuardModeComponent>();
  guard_mode->active = true;
  guard_mode->guard_radius = 6.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(4.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::AutoEngagement auto_engagement;
  auto_engagement.process(world.get(), query_context, 0.016F);

  auto* attack_target = attacker->get_component<AttackTargetComponent>();
  ASSERT_NE(attack_target, nullptr);
  EXPECT_EQ(attack_target->target_id, enemy->get_id());
  EXPECT_FALSE(attack_target->should_chase);
}

TEST_F(CombatModeTest, AutoEngagementIgnoresCloserBuildingAndTargetsEnemyUnit) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Spearman;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;

  auto* building = world->create_entity();
  building->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* building_unit = building->add_component<UnitComponent>(500, 500, 0.0F, 12.0F);
  building_unit->owner_id = 2;
  building->add_component<BuildingComponent>();

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(4.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::AutoEngagement auto_engagement;
  auto_engagement.process(world.get(), query_context, 0.016F);

  auto* attack_target = attacker->get_component<AttackTargetComponent>();
  ASSERT_NE(attack_target, nullptr);
  EXPECT_EQ(attack_target->target_id, enemy->get_id());
  EXPECT_TRUE(attack_target->should_chase);
}

TEST_F(CombatModeTest, ACommanderFightsWhatIsOnTopOfHim) {
  auto* commander = world->create_entity();
  commander->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* commander_unit = commander->add_component<UnitComponent>(300, 300, 1.0F, 14.0F);
  commander_unit->owner_id = 1;
  commander_unit->spawn_type = Game::Units::SpawnType::RomanFieldCommander;
  commander->add_component<CommanderComponent>();
  auto* attack = commander->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->range = 1.6F;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->current_mode = AttackComponent::CombatMode::Melee;

  auto* wolf = world->create_entity();
  wolf->add_component<TransformComponent>(3.0F, 0.0F, 0.0F);
  auto* wolf_unit = wolf->add_component<UnitComponent>(40, 40, 1.0F, 8.0F);
  wolf_unit->owner_id = Game::Core::NEUTRAL_OWNER_ID;
  wolf_unit->spawn_type = Game::Units::SpawnType::Wolf;
  auto* wildlife = wolf->add_component<WildlifeComponent>();
  wildlife->species = Game::Wildlife::Species::Wolf;
  wildlife->hostile_timer = 30.0F;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::AutoEngagement auto_engagement;
  auto_engagement.process(world.get(), query_context, 0.016F);

  auto* attack_target = commander->get_component<AttackTargetComponent>();
  ASSERT_NE(attack_target, nullptr) << "the lord watched the wolves work";
  EXPECT_EQ(attack_target->target_id, wolf->get_id());
  EXPECT_TRUE(attack_target->should_chase);
}

TEST_F(CombatModeTest, ACommanderIsNotWalkedOffByADistantEnemy) {
  auto* commander = world->create_entity();
  commander->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* commander_unit = commander->add_component<UnitComponent>(300, 300, 1.0F, 20.0F);
  commander_unit->owner_id = 1;
  commander_unit->spawn_type = Game::Units::SpawnType::RomanFieldCommander;
  commander->add_component<CommanderComponent>();
  auto* attack = commander->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->range = 1.6F;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->current_mode = AttackComponent::CombatMode::Melee;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(15.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  enemy_unit->spawn_type = Game::Units::SpawnType::Swordsman;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::AutoEngagement auto_engagement;
  auto_engagement.process(world.get(), query_context, 0.016F);

  EXPECT_EQ(commander->get_component<AttackTargetComponent>(), nullptr)
      << "an enemy at the edge of sight marched the lord off his rally point";
}

TEST_F(CombatModeTest, SupportAndWorkersNeverStartAFight) {
  struct Bystander {
    Game::Units::SpawnType spawn_type;
    const char* complaint;
  };

  for (auto const& bystander :
       {Bystander{Game::Units::SpawnType::Healer, "a healer went hunting"},
        Bystander{Game::Units::SpawnType::Builder, "a builder dropped its hammer"},
        Bystander{Game::Units::SpawnType::Civilian, "a civilian charged"}}) {
    World scratch;
    auto* bystander_entity = scratch.create_entity();
    bystander_entity->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
    auto* unit = bystander_entity->add_component<UnitComponent>(60, 60, 1.0F, 12.0F);
    unit->owner_id = 1;
    unit->spawn_type = bystander.spawn_type;
    auto* attack = bystander_entity->add_component<AttackComponent>();
    attack->can_melee = true;
    attack->range = 2.0F;
    attack->preferred_mode = AttackComponent::CombatMode::Melee;
    attack->current_mode = AttackComponent::CombatMode::Melee;

    auto* enemy = scratch.create_entity();
    enemy->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
    auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
    enemy_unit->owner_id = 2;
    enemy_unit->spawn_type = Game::Units::SpawnType::Swordsman;

    auto const query_context =
        Game::Systems::Combat::build_combat_query_context(&scratch);
    Game::Systems::Combat::AutoEngagement auto_engagement;
    auto_engagement.process(&scratch, query_context, 0.016F);

    EXPECT_EQ(bystander_entity->get_component<AttackTargetComponent>(), nullptr)
        << bystander.complaint;
  }
}

TEST_F(CombatModeTest, AutoEngagementSkipsAWalledOffEnemyForAReachableOne) {
  auto* attacker = world->create_entity();
  // Clear of the cells the barracks blocks, so only the straight line to the
  // enemy behind it is shut.
  attacker->add_component<TransformComponent>(-0.6F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Spearman;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->range = 1.5F;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->current_mode = AttackComponent::CombatMode::Melee;

  auto& collision = Game::Systems::BuildingCollisionRegistry::instance();
  collision.clear();
  auto* wall = world->create_entity();
  wall->add_component<TransformComponent>(4.0F, 0.0F, 0.0F);
  auto* wall_unit = wall->add_component<UnitComponent>(500, 500, 0.0F, 0.0F);
  wall_unit->owner_id = 2;
  wall_unit->spawn_type = Game::Units::SpawnType::Barracks;
  wall->add_component<BuildingComponent>();
  collision.register_building(wall->get_id(), "barracks", 4.0F, 0.0F, 2);

  auto* behind_the_wall = world->create_entity();
  behind_the_wall->add_component<TransformComponent>(8.0F, 0.0F, 0.0F);
  auto* behind_unit =
      behind_the_wall->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  behind_unit->owner_id = 2;
  behind_unit->spawn_type = Game::Units::SpawnType::Swordsman;

  auto* in_the_open = world->create_entity();
  in_the_open->add_component<TransformComponent>(-9.6F, 0.0F, 0.0F);
  auto* open_unit = in_the_open->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  open_unit->owner_id = 2;
  open_unit->spawn_type = Game::Units::SpawnType::Swordsman;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::AutoEngagement auto_engagement;
  auto_engagement.process(world.get(), query_context, 0.016F);

  auto* attack_target = attacker->get_component<AttackTargetComponent>();
  collision.clear();
  ASSERT_NE(attack_target, nullptr)
      << "a wall in front of the nearest enemy cancelled the whole acquisition";
  EXPECT_EQ(attack_target->target_id, in_the_open->get_id());
}

TEST_F(CombatModeTest, ChasingUnitDoesNotRequestNewPathEveryFrame) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->cooldown = 0.0F;
  attack->melee_cooldown = 0.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(12.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = true;

  auto const first_query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), first_query_context, 0.016F);

  auto* movement = attacker->get_component<MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_TRUE(movement->get_has_target());
  float const first_goal_x = movement->get_goal_x();
  float const first_goal_y = movement->get_goal_y();
  float const first_target_x = movement->get_target_x();
  float const first_target_y = movement->get_target_y();

  auto const second_query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), second_query_context, 0.016F);

  EXPECT_TRUE(movement->get_has_target());
  EXPECT_FLOAT_EQ(movement->get_goal_x(), first_goal_x);
  EXPECT_FLOAT_EQ(movement->get_goal_y(), first_goal_y);
  EXPECT_FLOAT_EQ(movement->get_target_x(), first_target_x);
  EXPECT_FLOAT_EQ(movement->get_target_y(), first_target_y);
}

TEST_F(CombatModeTest, ArchersKeepTheirOrderWhileTheRoadLeadsThemRoundABuilding) {
  auto* archers = world->create_entity();
  auto* place = archers->add_component<TransformComponent>(-25.0F, 0.0F, 0.0F);
  auto* archers_unit = archers->add_component<UnitComponent>(100, 100, 1.0F, 40.0F);
  archers_unit->owner_id = 1;
  archers_unit->spawn_type = Game::Units::SpawnType::Archer;
  auto* attack = archers->add_component<AttackComponent>();
  attack->can_melee = false;
  attack->can_ranged = true;
  attack->range = 8.0F;
  attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attack->current_mode = AttackComponent::CombatMode::Ranged;

  auto* gate = world->create_entity();
  gate->add_component<TransformComponent>(5.0F, 0.0F, 0.0F);
  auto* gate_unit = gate->add_component<UnitComponent>(500, 500, 0.0F, 0.0F);
  gate_unit->owner_id = 2;
  gate_unit->spawn_type = Game::Units::SpawnType::WallGate;
  gate->add_component<BuildingComponent>();

  auto* attack_target = archers->add_component<AttackTargetComponent>();
  attack_target->target_id = gate->get_id();
  attack_target->should_chase = true;

  auto const tick = [&] {
    Game::Systems::Combat::process_attacks(
        world.get(),
        Game::Systems::Combat::build_combat_query_context(world.get()),
        0.016F);
  };
  tick();
  auto const* movement = archers->get_component<MovementComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_TRUE(movement->get_has_target());
  auto const first_order = movement->get_order_sequence();

  for (float sideways = 2.0F; sideways <= 20.0F; sideways += 2.0F) {
    place->position.z = sideways;
    tick();
  }
  EXPECT_EQ(movement->get_order_sequence(), first_order)
      << "every step to the side gave the archers a new road to begin";
}

TEST_F(CombatModeTest, ShortUnobstructedChaseGoesStraightThere) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->cooldown = 0.0F;
  attack->melee_cooldown = 0.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(6.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = true;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  auto* movement = attacker->get_component<MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_TRUE(movement->get_route().on_last_leg()) << "open ground has no corners";
}

TEST_F(CombatModeTest, MeleeChaseHasNoTooFarToStrikeTooCloseToMoveDeadZone) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->render_individuals_per_unit_override = 1;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->melee_range = 1.6F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(2.2F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  enemy_unit->render_individuals_per_unit_override = 1;

  ASSERT_FALSE(Combat::is_in_range(attacker, enemy, attack->melee_range));
  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = true;

  auto const query_context = Combat::build_combat_query_context(world.get());
  Combat::process_attacks(world.get(), query_context, 0.016F);

  auto* movement = attacker->get_component<MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_LT(movement->get_goal_x(), 2.2F);
  EXPECT_GT(movement->get_goal_x(), 0.0F);
}

TEST_F(CombatModeTest, RangedUnitHonorsExplicitTargetOutsideAutoEngagementRange) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Archer;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = true;
  attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attack->current_mode = AttackComponent::CombatMode::Ranged;
  attack->range = 6.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(16.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = true;

  auto const query_context = Combat::build_combat_query_context(world.get());
  Combat::process_attacks(world.get(), query_context, 0.016F);

  auto* movement = attacker->get_component<MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_TRUE(movement->get_has_target());
  EXPECT_EQ(attack_target->target_id, enemy->get_id());
}

TEST_F(CombatModeTest, ChasingUnitRequestsNewPathWhenTargetMovesFarEnough) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->cooldown = 0.0F;
  attack->melee_cooldown = 0.0F;

  auto* enemy = world->create_entity();
  auto* enemy_transform = enemy->add_component<TransformComponent>(12.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = true;

  auto const first_query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), first_query_context, 0.016F);

  auto* movement = attacker->get_component<MovementComponent>();
  ASSERT_NE(movement, nullptr);
  float const first_goal_x = movement->get_goal_x();

  MovementTestAccess::walk_to(
      *attacker, movement->get_goal_x(), movement->get_goal_y());

  enemy_transform->position.x = 16.0F;
  enemy_transform->position.z = 0.0F;

  auto const second_query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), second_query_context, 0.016F);

  EXPECT_TRUE(movement->get_has_target());
  EXPECT_NE(movement->get_goal_x(), first_goal_x);
}

TEST_F(CombatModeTest, EquivalentChaseKeepsSameGoal) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->cooldown = 0.0F;
  attack->melee_cooldown = 0.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(12.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = true;

  auto const first_query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), first_query_context, 0.016F);

  auto* movement = attacker->get_component<MovementComponent>();
  ASSERT_NE(movement, nullptr);
  float const first_goal_x = movement->get_goal_x();
  float const first_goal_y = movement->get_goal_y();

  auto const second_query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), second_query_context, 0.016F);

  EXPECT_FLOAT_EQ(movement->get_goal_x(), first_goal_x);
  EXPECT_FLOAT_EQ(movement->get_goal_y(), first_goal_y);
}

TEST_F(CombatModeTest, UnitStillAttacksWhenTargetReachesRange) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->melee_range = 2.0F;
  attack->damage = 10;
  attack->melee_damage = 10;
  attack->cooldown = 0.0F;
  attack->melee_cooldown = 0.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  use_single_body_combat_geometry({attacker, enemy});

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = true;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_LT(enemy_unit->health, 100);
  auto* movement = attacker->get_component<MovementComponent>();
  EXPECT_TRUE((movement == nullptr) || !movement->get_has_target());
}

} // namespace Tests::CombatMode
