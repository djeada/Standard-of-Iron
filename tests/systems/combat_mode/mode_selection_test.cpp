#include <QVector3D>

#include <gtest/gtest.h>

#include "core/component.h"
#include "core/world.h"
#include "systems/combat_system/attack_processor.h"
#include "systems/combat_system/auto_engagement.h"
#include "systems/combat_system/combat_mode_processor.h"
#include "systems/combat_system/combat_utils.h"
#include "systems/movement/command_service.h"
#include "systems/movement/movement_pipeline.h"
#include "tests/systems/combat_mode/fixture.h"
#include "units/spawn_type.h"

namespace Tests::CombatMode {

using namespace Engine::Core;
using namespace Game::Systems;

TEST_F(CombatModeTest, NoAttackModeWhenMovingNearEnemy) {

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->render_individuals_per_unit_override = 1;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = true;
  attacker_attack->can_ranged = false;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Auto;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(2.0F, 0.0F, 2.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  enemy_unit->render_individuals_per_unit_override = 1;

  Combat::update_combat_mode(attacker, world.get(), attacker_attack);

  EXPECT_EQ(attacker_attack->current_mode, AttackComponent::CombatMode::Melee);
  EXPECT_FALSE(attacker_attack->in_melee_lock);
}

TEST_F(CombatModeTest, AttackModeTriggersWhenEngaged) {

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = true;
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Auto;
  attacker_attack->melee_range = 3.0F;
  attacker_attack->range = 10.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(2.0F, 0.0F, 2.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = true;

  Combat::update_combat_mode(attacker, world.get(), attacker_attack);

  EXPECT_EQ(attacker_attack->current_mode, AttackComponent::CombatMode::Melee);
}

TEST_F(CombatModeTest, MeleeLockOverridesArchersRangedPreference) {
  auto* archer = world->create_entity();
  archer->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* archer_unit = archer->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  archer_unit->owner_id = 1;
  archer_unit->spawn_type = Game::Units::SpawnType::Archer;
  auto* archer_attack = archer->add_component<AttackComponent>();
  archer_attack->can_melee = true;
  archer_attack->can_ranged = true;
  archer_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  archer_attack->current_mode = AttackComponent::CombatMode::Ranged;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  archer_attack->in_melee_lock = true;
  archer_attack->melee_lock_target_id = enemy->get_id();
  Combat::update_combat_mode(archer, world.get(), archer_attack);

  EXPECT_EQ(archer_attack->current_mode, AttackComponent::CombatMode::Melee);
  EXPECT_EQ(archer_attack->preferred_mode, AttackComponent::CombatMode::Ranged);
}

TEST_F(CombatModeTest, UndeadHelpersMapCombatFamiliesAndAutoEngageRoles) {
  EXPECT_EQ(resolve_combat_attack_family(Game::Units::SpawnType::SkeletonSwordsman,
                                         AttackComponent::CombatMode::Melee),
            CombatAttackFamily::Sword);
  EXPECT_EQ(resolve_combat_attack_family(Game::Units::SpawnType::SkeletonArcher,
                                         AttackComponent::CombatMode::Ranged),
            CombatAttackFamily::Bow);
  EXPECT_EQ(resolve_combat_attack_family(Game::Units::SpawnType::GravePriest,
                                         AttackComponent::CombatMode::Ranged),
            CombatAttackFamily::Bow);

  auto const make_undead = [this](Game::Units::SpawnType type, bool ranged) {
    auto* entity = world->create_entity();
    auto* unit = entity->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
    EXPECT_NE(unit, nullptr);
    unit->spawn_type = type;
    auto* attack = entity->add_component<AttackComponent>();
    EXPECT_NE(attack, nullptr);
    attack->can_melee = true;
    attack->can_ranged = ranged;
    attack->range = ranged ? 9.0F : 1.2F;
    attack->preferred_mode = ranged ? AttackComponent::CombatMode::Ranged
                                    : AttackComponent::CombatMode::Melee;
    attack->current_mode = attack->preferred_mode;
    return entity;
  };

  auto* skeleton_swordsman =
      make_undead(Game::Units::SpawnType::SkeletonSwordsman, false);
  auto* skeleton_archer = make_undead(Game::Units::SpawnType::SkeletonArcher, true);
  auto* grave_priest = make_undead(Game::Units::SpawnType::GravePriest, true);

  for (auto* undead : {skeleton_swordsman, skeleton_archer, grave_priest}) {
    EXPECT_TRUE(Game::Systems::Combat::auto_acquires_targets(undead))
        << "an undead soldier waited to be told to fight";
  }

  EXPECT_FALSE(Game::Systems::Combat::opens_fire_without_closing(skeleton_swordsman));
  EXPECT_TRUE(Game::Systems::Combat::opens_fire_without_closing(skeleton_archer));
  EXPECT_TRUE(Game::Systems::Combat::opens_fire_without_closing(grave_priest));

  EXPECT_FLOAT_EQ(Game::Systems::Combat::acquisition_range(skeleton_swordsman), 12.0F);
  EXPECT_FLOAT_EQ(Game::Systems::Combat::acquisition_range(skeleton_archer), 9.0F);
}

TEST_F(CombatModeTest, MoveCommandScalesHoldExitToCurrentKneelDepth) {
  auto* unit = world->create_entity();
  unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  unit->add_component<MovementComponent>();
  auto* hold_mode = unit->add_component<HoldModeComponent>();
  hold_mode->active = true;
  hold_mode->stand_up_duration = 2.0F;
  hold_mode->kneel_entry_progress = 0.5F;

  CommandService::move_unit(*world, unit->get_id(), QVector3D(8.0F, 0.0F, 6.0F));

  EXPECT_FALSE(hold_mode->active);
  EXPECT_FLOAT_EQ(hold_mode->exit_cooldown, 1.0F);
}

TEST_F(CombatModeTest, ManualMoveSuppressesRangedOpportunisticAttackStop) {
  auto* archer = world->create_entity();
  archer->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* archer_unit = archer->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  archer_unit->owner_id = 1;
  archer_unit->spawn_type = Game::Units::SpawnType::Archer;
  auto* archer_attack = archer->add_component<AttackComponent>();
  archer_attack->can_melee = false;
  archer_attack->can_ranged = true;
  archer_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  archer_attack->current_mode = AttackComponent::CombatMode::Ranged;
  archer_attack->range = 10.0F;
  archer_attack->melee_range = 1.0F;
  archer_attack->cooldown = 0.0F;
  archer_attack->time_since_last = 1.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(4.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  CommandService::move_unit(*world, archer->get_id(), QVector3D(7.0F, 0.0F, 0.0F));

  auto* movement = archer->get_component<MovementComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_TRUE(movement->get_has_target());
  EXPECT_TRUE(Game::Systems::Combat::suppresses_opportunistic_combat(archer));

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_TRUE(movement->get_has_target());
  EXPECT_FLOAT_EQ(movement->get_goal_x(), 7.0F);
  EXPECT_FALSE(archer->has_component<AttackTargetComponent>());
  EXPECT_EQ(enemy_unit->health, 100);
}

TEST_F(CombatModeTest, ManualMultiUnitMoveSuppressesAutoEngagementWhileMoving) {
  auto* first = world->create_entity();
  first->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* first_unit = first->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  first_unit->owner_id = 1;
  first_unit->spawn_type = Game::Units::SpawnType::Spearman;
  auto* first_attack = first->add_component<AttackComponent>();
  first_attack->can_melee = true;
  first_attack->can_ranged = false;
  first_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  first_attack->current_mode = AttackComponent::CombatMode::Melee;

  auto* flank = world->create_entity();
  flank->add_component<TransformComponent>(0.0F, 0.0F, 1.0F);
  auto* flank_unit = flank->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  flank_unit->owner_id = 1;
  flank_unit->spawn_type = Game::Units::SpawnType::Spearman;
  auto* flank_attack = flank->add_component<AttackComponent>();
  flank_attack->can_melee = true;
  flank_attack->can_ranged = false;
  flank_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  flank_attack->current_mode = AttackComponent::CombatMode::Melee;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  CommandService::MoveOptions const options;
  CommandService::move_units(
      *world,
      {first->get_id(), flank->get_id()},
      {QVector3D(18.0F, 0.0F, 0.0F), QVector3D(18.0F, 0.0F, 1.0F)},
      options);

  auto* first_movement = first->get_component<MovementComponent>();
  ASSERT_NE(first_movement, nullptr);
  EXPECT_TRUE(first_movement->get_has_target());
  EXPECT_TRUE(Game::Systems::Combat::suppresses_opportunistic_combat(first));

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::AutoEngagement auto_engagement;
  auto_engagement.process(world.get(), query_context, 0.016F);

  EXPECT_FALSE(first->has_component<AttackTargetComponent>());
  EXPECT_FALSE(flank->has_component<AttackTargetComponent>());
}

TEST_F(CombatModeTest, AutoEngagementResumesAfterManualMoveArrives) {
  auto* spearman = world->create_entity();
  spearman->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* spearman_unit = spearman->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  spearman_unit->owner_id = 1;
  spearman_unit->spawn_type = Game::Units::SpawnType::Spearman;
  auto* spearman_attack = spearman->add_component<AttackComponent>();
  spearman_attack->can_melee = true;
  spearman_attack->can_ranged = false;
  spearman_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  spearman_attack->current_mode = AttackComponent::CombatMode::Melee;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  CommandService::move_unit(*world, spearman->get_id(), QVector3D(0.02F, 0.0F, 0.0F));

  auto* movement = spearman->get_component<MovementComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_TRUE(Game::Systems::Combat::suppresses_opportunistic_combat(spearman));

  MovementPipeline movement_system;
  movement_system.update(world.get(), 0.016F);

  EXPECT_FALSE(movement->get_has_target());
  EXPECT_FALSE(Game::Systems::Combat::suppresses_opportunistic_combat(spearman));

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::AutoEngagement auto_engagement;
  auto_engagement.process(world.get(), query_context, 0.016F);

  auto* attack_target = spearman->get_component<AttackTargetComponent>();
  ASSERT_NE(attack_target, nullptr);
  EXPECT_EQ(attack_target->target_id, enemy->get_id());
}

TEST_F(CombatModeTest, HoldModeSpearmanStillLocksEnemyInMelee) {
  auto* spearman = world->create_entity();
  auto* spearman_transform =
      spearman->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* spearman_unit = spearman->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  spearman_unit->owner_id = 1;
  spearman_unit->spawn_type = Game::Units::SpawnType::Spearman;
  auto* spearman_attack = spearman->add_component<AttackComponent>();
  spearman_attack->can_melee = true;
  spearman_attack->can_ranged = false;
  spearman_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  spearman_attack->current_mode = AttackComponent::CombatMode::Melee;
  spearman_attack->melee_range = 1.0F;
  spearman_attack->time_since_last = 1.0F;
  auto* hold_mode = spearman->add_component<HoldModeComponent>();
  hold_mode->active = true;

  auto* enemy = world->create_entity();
  auto* enemy_transform = enemy->add_component<TransformComponent>(1.5F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  enemy_unit->spawn_type = Game::Units::SpawnType::Swordsman;
  auto* enemy_attack = enemy->add_component<AttackComponent>();
  enemy_attack->can_melee = true;
  enemy_attack->can_ranged = false;
  enemy_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  enemy_attack->current_mode = AttackComponent::CombatMode::Melee;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_TRUE(hold_mode->active);
  EXPECT_TRUE(spearman_attack->in_melee_lock);
  EXPECT_EQ(spearman_attack->melee_lock_target_id, enemy->get_id());
  EXPECT_TRUE(enemy_attack->in_melee_lock);
  EXPECT_EQ(enemy_attack->melee_lock_target_id, spearman->get_id());
  EXPECT_FLOAT_EQ(spearman_transform->position.x, 0.0F);
  EXPECT_FLOAT_EQ(enemy_transform->position.x, 1.5F);
}

TEST_F(CombatModeTest, BuildingsExcludedFromCombatMode) {

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = true;
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Auto;
  attacker_attack->melee_range = 3.0F;
  attacker_attack->range = 10.0F;

  auto* building = world->create_entity();
  building->add_component<TransformComponent>(2.0F, 0.0F, 2.0F);
  auto* building_unit = building->add_component<UnitComponent>(500, 500, 0.0F, 12.0F);
  building_unit->owner_id = 2;
  building->add_component<BuildingComponent>();

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = building->get_id();
  attack_target->should_chase = false;

  Combat::update_combat_mode(attacker, world.get(), attacker_attack);

  EXPECT_EQ(attacker_attack->current_mode, AttackComponent::CombatMode::Ranged);
}

TEST_F(CombatModeTest, RangedUnitUsesRangedModeWhenNotEngaged) {

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = false;
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Auto;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(5.0F, 0.0F, 5.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  Combat::update_combat_mode(attacker, world.get(), attacker_attack);

  EXPECT_EQ(attacker_attack->current_mode, AttackComponent::CombatMode::Ranged);
  EXPECT_FALSE(attacker_attack->in_melee_lock);
}

TEST_F(CombatModeTest, CombatDoesNotDisplaceBuildingMeleeLockParticipants) {

  auto* unit = world->create_entity();
  auto* unit_transform = unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  auto* unit_attack = unit->add_component<AttackComponent>();
  unit_attack->can_melee = true;
  unit_attack->can_ranged = false;

  auto* building = world->create_entity();
  auto* building_transform =
      building->add_component<TransformComponent>(10.0F, 0.0F, 0.0F);
  auto* building_comp = building->add_component<UnitComponent>(500, 500, 0.0F, 12.0F);
  building_comp->owner_id = 2;
  auto* building_attack = building->add_component<AttackComponent>();
  building_attack->can_melee = false;
  building_attack->can_ranged = true;
  building->add_component<BuildingComponent>();

  float const initial_unit_x = unit_transform->position.x;
  float const initial_building_x = building_transform->position.x;

  unit_attack->in_melee_lock = true;
  unit_attack->melee_lock_target_id = building->get_id();
  building_attack->in_melee_lock = true;
  building_attack->melee_lock_target_id = unit->get_id();

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_EQ(unit_transform->position.x, initial_unit_x);
  EXPECT_EQ(building_transform->position.x, initial_building_x);
}

TEST_F(CombatModeTest, CombatDoesNotDisplaceHomeMeleeLockParticipants) {

  auto* unit = world->create_entity();
  auto* unit_transform = unit->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit_comp = unit->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit_comp->owner_id = 1;
  auto* unit_attack = unit->add_component<AttackComponent>();
  unit_attack->can_melee = true;
  unit_attack->can_ranged = false;

  auto* home = world->create_entity();
  auto* home_transform = home->add_component<TransformComponent>(10.0F, 0.0F, 0.0F);
  auto* home_comp = home->add_component<UnitComponent>(1000, 1000, 0.0F, 15.0F);
  home_comp->owner_id = 2;
  auto* home_attack = home->add_component<AttackComponent>();
  home_attack->can_melee = false;
  home_attack->can_ranged = false;
  home->add_component<BuildingComponent>();

  float const initial_unit_x = unit_transform->position.x;
  float const initial_home_x = home_transform->position.x;

  unit_attack->in_melee_lock = true;
  unit_attack->melee_lock_target_id = home->get_id();
  home_attack->in_melee_lock = true;
  home_attack->melee_lock_target_id = unit->get_id();

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_EQ(unit_transform->position.x, initial_unit_x);
  EXPECT_EQ(home_transform->position.x, initial_home_x);
}

TEST_F(CombatModeTest, InitialMeleeLockDoesNotDirectlyDisplaceTransforms) {
  auto* attacker = world->create_entity();
  auto* attacker_transform =
      attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = true;
  attacker_attack->can_ranged = false;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attacker_attack->melee_range = 1.5F;
  attacker_attack->cooldown = 0.0F;
  attacker_attack->melee_cooldown = 0.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  use_single_body_combat_geometry({attacker, enemy});

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = true;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_TRUE(attacker_attack->in_melee_lock);
  EXPECT_EQ(attacker_attack->melee_lock_target_id, enemy->get_id());
  EXPECT_FLOAT_EQ(attacker_transform->position.x, 0.0F);
}

TEST_F(CombatModeTest, FpvCommanderUsesRpgMeleeRulesInsteadOfRtsLock) {
  auto* commander = world->create_entity();
  commander->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* commander_unit = commander->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  commander_unit->owner_id = 1;
  auto* commander_attack = commander->add_component<AttackComponent>();
  commander_attack->can_melee = true;
  commander_attack->can_ranged = false;
  commander_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  commander_attack->current_mode = AttackComponent::CombatMode::Melee;
  auto* commander_data = commander->add_component<CommanderComponent>();
  commander_data->fpv_controlled = true;
  auto* commander_rpg = commander->add_component<RpgHealthComponent>();
  commander_rpg->active = true;
  commander->get_component<UnitComponent>()->health = 120;
  commander->get_component<UnitComponent>()->max_health = 120;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(0.6F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  use_single_body_combat_geometry({commander, enemy});
  auto* enemy_attack = enemy->add_component<AttackComponent>();
  enemy_attack->can_melee = true;
  enemy_attack->can_ranged = false;
  enemy_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  enemy_attack->current_mode = AttackComponent::CombatMode::Melee;
  enemy_attack->cooldown = 0.0F;
  enemy_attack->melee_cooldown = 0.0F;
  enemy_attack->time_since_last = 1.0F;

  auto* enemy_target = enemy->add_component<AttackTargetComponent>();
  enemy_target->target_id = commander->get_id();
  enemy_target->should_chase = true;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_FALSE(commander_attack->in_melee_lock);
  EXPECT_EQ(commander_attack->melee_lock_target_id, 0U);
  EXPECT_FALSE(enemy_attack->in_melee_lock);
  EXPECT_EQ(enemy_attack->melee_lock_target_id, 0U);
  EXPECT_LT(commander->get_component<UnitComponent>()->health,
            commander->get_component<UnitComponent>()->max_health);
}

TEST_F(CombatModeTest, RpgAttackerIgnoresStaleRtsAttackTargetComponent) {
  auto* commander = world->create_entity();
  commander->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* commander_unit = commander->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  commander_unit->owner_id = 1;
  auto* commander_attack = commander->add_component<AttackComponent>();
  commander_attack->can_melee = true;
  commander_attack->can_ranged = false;
  commander_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  commander_attack->current_mode = AttackComponent::CombatMode::Melee;
  commander_attack->cooldown = 0.0F;
  commander_attack->melee_cooldown = 0.0F;
  commander_attack->time_since_last = 1.0F;
  auto* commander_data = commander->add_component<CommanderComponent>();
  commander_data->fpv_controlled = true;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(0.0F, 0.0F, 1.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto* stale_target = commander->add_component<AttackTargetComponent>();
  stale_target->target_id = enemy->get_id();
  stale_target->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_EQ(enemy_unit->health, 100);
  EXPECT_TRUE(commander->has_component<AttackTargetComponent>());
}

TEST_F(CombatModeTest, MeleeAttackUsesElephantCombatRadius) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Spearman;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->melee_range = 0.75F;
  attack->melee_cooldown = 0.0F;

  auto* elephant = world->create_entity();
  elephant->add_component<TransformComponent>(3.0F, 0.0F, 0.0F);
  auto* elephant_unit = elephant->add_component<UnitComponent>(300, 300, 1.0F, 12.0F);
  elephant_unit->owner_id = 2;
  elephant_unit->spawn_type = Game::Units::SpawnType::Elephant;
  auto* elephant_comp = elephant->add_component<ElephantComponent>();
  elephant_comp->trample_radius = 2.5F;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = elephant->get_id();
  attack_target->should_chase = true;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_TRUE(attack->in_melee_lock);
  EXPECT_EQ(attack->melee_lock_target_id, elephant->get_id());

  auto* combat_state = attacker->get_component<CombatStateComponent>();
  ASSERT_NE(combat_state, nullptr);
  EXPECT_NE(combat_state->animation_state, CombatAnimationState::Idle);
  EXPECT_EQ(combat_state->attack_family, CombatAttackFamily::Spear);
}

TEST_F(CombatModeTest, SurroundedElephantKeepsStableMeleeFacing) {
  auto* front_attacker = world->create_entity();
  front_attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* front_unit =
      front_attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  front_unit->owner_id = 1;
  auto* front_attack = front_attacker->add_component<AttackComponent>();
  front_attack->can_melee = true;
  front_attack->can_ranged = false;
  front_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  front_attack->current_mode = AttackComponent::CombatMode::Melee;
  front_attack->in_melee_lock = true;

  auto* elephant = world->create_entity();
  auto* elephant_transform =
      elephant->add_component<TransformComponent>(3.0F, 0.0F, 0.0F);
  auto* elephant_unit = elephant->add_component<UnitComponent>(300, 300, 1.0F, 12.0F);
  elephant_unit->owner_id = 2;
  elephant_unit->spawn_type = Game::Units::SpawnType::Elephant;
  elephant->add_component<ElephantComponent>();
  auto* elephant_attack = elephant->add_component<AttackComponent>();
  elephant_attack->can_melee = true;
  elephant_attack->can_ranged = false;
  elephant_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  elephant_attack->current_mode = AttackComponent::CombatMode::Melee;

  auto* side_attacker = world->create_entity();
  side_attacker->add_component<TransformComponent>(3.0F, 0.0F, 3.0F);
  auto* side_unit = side_attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  side_unit->owner_id = 1;
  use_single_body_combat_geometry({front_attacker, side_attacker});
  auto* side_attack = side_attacker->add_component<AttackComponent>();
  side_attack->can_melee = true;
  side_attack->can_ranged = false;
  side_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  side_attack->current_mode = AttackComponent::CombatMode::Melee;
  side_attack->in_melee_lock = true;

  front_attack->melee_lock_target_id = elephant->get_id();
  side_attack->melee_lock_target_id = elephant->get_id();
  elephant_attack->in_melee_lock = true;
  elephant_attack->melee_lock_target_id = front_attacker->get_id();

  float const initial_x = elephant_transform->position.x;
  float const initial_z = elephant_transform->position.z;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());

  for (int tick = 0; tick < 70; ++tick) {
    Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);
  }

  EXPECT_FLOAT_EQ(elephant_transform->position.x, initial_x);
  EXPECT_FLOAT_EQ(elephant_transform->position.z, initial_z);

  EXPECT_FALSE(elephant_transform->has_desired_yaw);
  EXPECT_NEAR(elephant_transform->desired_yaw, -90.0F, 0.5F)
      << "the elephant squares up to the attacker it is locked on, not the "
         "one on its flank";
}

TEST_F(CombatModeTest, ALockedBodyTurnsOntoItsOpponentAtABoundedRate) {
  auto* attacker = world->create_entity();
  auto* attacker_transform =
      attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->render_individuals_per_unit_override = 1;
  attacker->add_component<MovementComponent>();
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = true;
  attacker_attack->can_ranged = false;
  attacker_attack->in_melee_lock = true;

  auto* enemy = world->create_entity();
  auto* enemy_transform = enemy->add_component<TransformComponent>(-1.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  enemy_unit->render_individuals_per_unit_override = 1;
  enemy->add_component<MovementComponent>();
  auto* enemy_attack = enemy->add_component<AttackComponent>();
  enemy_attack->can_melee = true;
  enemy_attack->can_ranged = false;
  enemy_attack->in_melee_lock = true;

  attacker_attack->melee_lock_target_id = enemy->get_id();
  enemy_attack->melee_lock_target_id = attacker->get_id();

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  constexpr float k_dt = 0.016F;
  Game::Systems::Combat::process_attacks(world.get(), query_context, k_dt);

  EXPECT_LT(attacker_transform->rotation.y, -0.5F);
  EXPECT_GT(attacker_transform->rotation.y, -(360.0F * k_dt) - 0.01F);
  EXPECT_LT(enemy_transform->rotation.y, 90.0F + 0.01F);
  EXPECT_GT(enemy_transform->rotation.y, 0.5F);

  for (int tick = 0; tick < 40; ++tick) {
    Game::Systems::Combat::process_attacks(world.get(), query_context, k_dt);
  }
  EXPECT_NEAR(attacker_transform->rotation.y, -90.0F, 0.5F);
  EXPECT_NEAR(enemy_transform->rotation.y, 90.0F, 0.5F);
  EXPECT_FALSE(attacker_transform->has_desired_yaw);
}

} // namespace Tests::CombatMode
