#include <algorithm>
#include <cmath>
#include <vector>

#include "game/commander/commander_targeting.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/combat_action_events.h"
#include "game/systems/combat_actions/commander_combo.h"
#include "game/systems/duel_spacing.h"
#include "game/systems/projectile_system.h"
#include "game/systems/rpg_combat_system/rpg_damage_resolver.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "scene/camera.h"
#include "tests/core/commander_control_controller/fixture.h"

namespace TestSupport::Commander {

TEST_F(CommanderControlControllerTest,
       PrimaryStrikeUsesRpgDamageWithoutRtsAttackTarget) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* enemy = create_enemy(world, 0.0F, 1.2F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->fpv_controlled = true;

  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->melee_damage = 17;
  attack->melee_range = 1.6F;

  auto* enemy_unit = enemy->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(enemy_unit, nullptr);

  CommanderControlController controller;
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));

  EXPECT_EQ(enemy_unit->health, 100);
  EXPECT_FALSE(commander->has_component<Engine::Core::AttackTargetComponent>());
  EXPECT_FALSE(commander_data->has_combo_contact());
  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->phase, Engine::Core::RpgCommanderActionPhase::Strike);
  EXPECT_EQ(action->active_target_id, enemy->get_id());
  EXPECT_EQ(action->last_hit_target_id, 0U);
  auto* targets = commander->get_component<Engine::Core::RpgCommanderTargetComponent>();
  ASSERT_NE(targets, nullptr);
  EXPECT_EQ(targets->explicit_lock_target_id, 0U)
      << "a strike aims at what is in front of the commander; it does not lock on";
}

TEST_F(CommanderControlControllerTest, TheBowStaysInHandWithAManInsideSwordReach) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* enemy = create_enemy(world, 0.0F, 1.2F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);
  commander->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::RomanFieldCommander;
  commander->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->can_melee = true;
  attack->can_ranged = true;
  attack->range = 12.0F;
  attack->damage = 80;
  attack->melee_damage = 30;
  attack->melee_range = 1.8F;
  auto* aim =
      Engine::Core::get_or_add_component<Engine::Core::RpgCommanderAimComponent>(
          commander);
  ASSERT_NE(aim, nullptr);
  aim->stance = Engine::Core::FpvWeaponStance::Bow;
  aim->stance_resolved = true;

  CommanderControlController controller;
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));

  EXPECT_EQ(aim->stance, Engine::Core::FpvWeaponStance::Bow)
      << "the game changed the player's weapon for him";
  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      static_cast<Game::Systems::CombatActions::CombatActionId>(
          action->combat_action_id));
  ASSERT_NE(definition, nullptr);
  EXPECT_EQ(definition->weapon_family, Game::Systems::CombatActions::WeaponFamily::Bow)
      << "with the bow in hand the attack is a shot, however close the man stands";
}

TEST_F(CommanderControlControllerTest, ASwingAfterAPauseOpensFromTheGuardAgain) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  commander->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;

  CommanderControlController controller;
  Render::GL::Camera camera;
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));
  auto* combat_state = commander->get_component<Engine::Core::CombatStateComponent>();
  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(action, nullptr);
  auto const opener = action->combat_action_id;
  auto const opening_line = combat_state->intent;

  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
  combat_state->animation_state = Engine::Core::CombatAnimationState::Idle;
  combat_state->state_time = 0.0F;
  combat_state->state_duration = 0.0F;
  action->action_running = false;
  action->action_completed = true;
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  for (int tick = 0; tick < 120; ++tick) {
    Game::Systems::CombatActions::advance_combo(*data, action, 0.016F);
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
  }
  EXPECT_FLOAT_EQ(data->combo_window_remaining, 0.0F);

  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));
  EXPECT_EQ(action->combat_action_id, opener)
      << "two seconds after a swing the blade is back at the guard; the next "
         "press must open the chain the same way, or the heavy that follows "
         "it branches to a different attack than the player asked for";
  EXPECT_NEAR(combat_state->intent.strike_dir_x, opening_line.strike_dir_x, 1.0e-3F);
  EXPECT_NEAR(combat_state->intent.strike_dir_y, opening_line.strike_dir_y, 1.0e-3F);
}

TEST_F(CommanderControlControllerTest,
       PrimaryActionGrowsTheNextSwingOutOfWhereTheLastOneFinished) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->fpv_controlled = true;

  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;

  CommanderControlController controller;
  Render::GL::Camera camera;
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));

  auto* combat_state = commander->get_component<Engine::Core::CombatStateComponent>();
  ASSERT_NE(combat_state, nullptr);
  EXPECT_EQ(combat_state->attack_variant, 0U);
  EXPECT_FALSE(combat_state->finisher_attack);

  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->combat_action_id,
            static_cast<std::uint8_t>(
                Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft));
  EXPECT_EQ(action->melee_attack_sequence, 1U);

  auto const first_swing = combat_state->intent;
  EXPECT_LT(first_swing.strike_dir_x, 0.0F);
  EXPECT_LT(first_swing.strike_dir_y, 0.0F);

  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
  combat_state->animation_state = Engine::Core::CombatAnimationState::Idle;
  combat_state->state_time = 0.0F;
  combat_state->state_duration = 0.0F;
  action->action_running = false;
  action->action_completed = true;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));

  EXPECT_EQ(combat_state->attack_variant, 0U);
  EXPECT_GT(combat_state->intent.strike_dir_x, 0.0F);
  EXPECT_GT(combat_state->intent.strike_dir_y, 0.0F);
  EXPECT_EQ(action->combat_action_id,
            static_cast<std::uint8_t>(
                Game::Systems::CombatActions::CombatActionId::RpgSwordSlashRight));
  EXPECT_EQ(action->melee_attack_sequence, 2U);
}

TEST_F(CommanderControlControllerTest,
       RpgSwordActionDefinitionsCoverCurrentCommanderSwordStyles) {
  using Game::Systems::CombatActions::CombatActionId;
  using Game::Systems::CombatActions::find_combat_action_definition;
  using Game::Systems::CombatActions::WeaponFamily;

  auto const* left = find_combat_action_definition(CombatActionId::RpgSwordSlashLeft);
  auto const* right = find_combat_action_definition(CombatActionId::RpgSwordSlashRight);
  auto const* overhead =
      find_combat_action_definition(CombatActionId::RpgSwordOverhead);
  auto const* thrust = find_combat_action_definition(CombatActionId::RpgSwordThrust);
  auto const* finisher =
      find_combat_action_definition(CombatActionId::RpgSwordFinisher);

  ASSERT_NE(left, nullptr);
  ASSERT_NE(right, nullptr);
  ASSERT_NE(overhead, nullptr);
  ASSERT_NE(thrust, nullptr);
  ASSERT_NE(finisher, nullptr);

  EXPECT_EQ(left->weapon_family, WeaponFamily::Sword);
  EXPECT_EQ(left->sword_clip, Animation::SwordAttackAnimation::RpgSlashLeft);
  EXPECT_EQ(right->sword_clip, Animation::SwordAttackAnimation::RpgSlashRight);
  EXPECT_EQ(finisher->sword_clip, Animation::SwordAttackAnimation::RpgFinisher);
  EXPECT_EQ(overhead->sword_clip, Animation::SwordAttackAnimation::RpgOverhead);
  EXPECT_EQ(thrust->sword_clip, Animation::SwordAttackAnimation::RpgThrust);
  EXPECT_EQ(finisher->attack_direction, Engine::Core::AttackDirection::HeavyOverhead);
  EXPECT_FALSE(left->events.empty());
  EXPECT_FALSE(finisher->events.empty());
}

TEST_F(CommanderControlControllerTest, RpgSpearActionDefinitionsUseSpearFamily) {
  using Game::Systems::CombatActions::CombatActionId;
  using Game::Systems::CombatActions::find_combat_action_definition;
  using Game::Systems::CombatActions::WeaponFamily;

  auto const* thrust = find_combat_action_definition(CombatActionId::RpgSpearThrust);
  auto const* sweep = find_combat_action_definition(CombatActionId::RpgSpearSweep);

  ASSERT_NE(thrust, nullptr);
  ASSERT_NE(sweep, nullptr);
  EXPECT_EQ(thrust->weapon_family, WeaponFamily::Spear);
  EXPECT_EQ(thrust->attack_family, Engine::Core::CombatAttackFamily::Spear);
  EXPECT_EQ(thrust->attack_direction, Engine::Core::AttackDirection::Thrust);
  EXPECT_GT(thrust->hit_shape.reach, sweep->hit_shape.reach);
  EXPECT_LT(thrust->hit_shape.radius, sweep->hit_shape.radius);
  EXPECT_EQ(sweep->max_targets, 6);
  EXPECT_TRUE(thrust->commander_only);
  EXPECT_TRUE(sweep->commander_only);
  EXPECT_FALSE(thrust->events.empty());
  EXPECT_FALSE(sweep->events.empty());
}

TEST_F(CommanderControlControllerTest, RpgBowActionDefinitionUsesProjectileRelease) {
  using Game::Systems::CombatActions::CombatActionEventType;
  using Game::Systems::CombatActions::CombatActionId;
  using Game::Systems::CombatActions::find_combat_action_definition;
  using Game::Systems::CombatActions::WeaponFamily;

  auto const* bow = find_combat_action_definition(CombatActionId::RpgBowShot);
  ASSERT_NE(bow, nullptr);

  EXPECT_EQ(bow->weapon_family, WeaponFamily::Bow);
  EXPECT_EQ(bow->attack_family, Engine::Core::CombatAttackFamily::Bow);
  EXPECT_TRUE(bow->requires_projectile_release);
  EXPECT_FALSE(bow->events.empty());
  EXPECT_NE(std::find_if(bow->events.begin(),
                         bow->events.end(),
                         [](auto const& event) {
                           return event.type ==
                                  CombatActionEventType::ProjectileRelease;
                         }),
            bow->events.end());
}

TEST_F(CommanderControlControllerTest, MountedActionDefinitionsUseMountedProfiles) {
  using Game::Systems::CombatActions::CombatActionId;
  using Game::Systems::CombatActions::find_combat_action_definition;
  using Game::Systems::CombatActions::WeaponFamily;

  auto const* sword = find_combat_action_definition(CombatActionId::MountedSwordSlash);
  auto const* spear = find_combat_action_definition(CombatActionId::MountedSpearThrust);
  auto const* infantry_sword =
      find_combat_action_definition(CombatActionId::RpgSwordSlashRight);
  auto const* infantry_spear =
      find_combat_action_definition(CombatActionId::RpgSpearThrust);

  ASSERT_NE(sword, nullptr);
  ASSERT_NE(spear, nullptr);
  ASSERT_NE(infantry_sword, nullptr);
  ASSERT_NE(infantry_spear, nullptr);

  EXPECT_EQ(sword->weapon_family, WeaponFamily::Sword);
  EXPECT_EQ(sword->attack_family, Engine::Core::CombatAttackFamily::Sword);
  EXPECT_EQ(spear->weapon_family, WeaponFamily::Spear);
  EXPECT_EQ(spear->attack_family, Engine::Core::CombatAttackFamily::Spear);
  EXPECT_GT(sword->hit_shape.reach, infantry_sword->hit_shape.reach);
  EXPECT_GT(spear->hit_shape.reach, infantry_spear->hit_shape.reach);
  EXPECT_EQ(sword->max_targets, 2);
  EXPECT_EQ(spear->max_targets, 2);
  EXPECT_FALSE(sword->events.empty());
  EXPECT_FALSE(spear->events.empty());
}

TEST_F(CommanderControlControllerTest, PrimaryActionUsesSpearActionForSpearCommander) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* unit = commander->get_component<Engine::Core::UnitComponent>();
  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(commander_data, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  commander_data->fpv_controlled = true;

  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->melee_range = 2.6F;

  CommanderControlController controller;
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));

  auto* combat_state = commander->get_component<Engine::Core::CombatStateComponent>();
  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(action, nullptr);

  EXPECT_EQ(combat_state->attack_family, Engine::Core::CombatAttackFamily::Spear);
  EXPECT_EQ(combat_state->attack_direction(), Engine::Core::AttackDirection::Thrust);
  EXPECT_EQ(action->combat_action_id,
            static_cast<std::uint8_t>(
                Game::Systems::CombatActions::CombatActionId::RpgSpearThrust));
}

TEST_F(CommanderControlControllerTest,
       PrimaryActionUsesMountedSwordActionForMountedCommander) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* unit = commander->get_component<Engine::Core::UnitComponent>();
  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(commander_data, nullptr);
  unit->spawn_type = Game::Units::SpawnType::MountedSwordsman;
  commander_data->fpv_controlled = true;

  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->melee_range = 2.2F;

  CommanderControlController controller;
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));

  auto* combat_state = commander->get_component<Engine::Core::CombatStateComponent>();
  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(action, nullptr);

  EXPECT_EQ(combat_state->attack_family, Engine::Core::CombatAttackFamily::Sword);

  EXPECT_EQ(combat_state->attack_direction(), Engine::Core::AttackDirection::LeftSlash);
  EXPECT_EQ(action->combat_action_id,
            static_cast<std::uint8_t>(
                Game::Systems::CombatActions::CombatActionId::MountedSwordSlash));
}

TEST_F(CommanderControlControllerTest,
       PrimaryActionUsesMountedSpearActionForHorseSpearmanCommander) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* unit = commander->get_component<Engine::Core::UnitComponent>();
  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(commander_data, nullptr);
  unit->spawn_type = Game::Units::SpawnType::HorseSpearman;
  commander_data->fpv_controlled = true;

  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->melee_range = 3.0F;

  CommanderControlController controller;
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));

  auto* combat_state = commander->get_component<Engine::Core::CombatStateComponent>();
  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(action, nullptr);

  EXPECT_EQ(combat_state->attack_family, Engine::Core::CombatAttackFamily::Spear);
  EXPECT_EQ(combat_state->attack_direction(), Engine::Core::AttackDirection::Thrust);
  EXPECT_EQ(action->combat_action_id,
            static_cast<std::uint8_t>(
                Game::Systems::CombatActions::CombatActionId::MountedSpearThrust));
}

TEST_F(CommanderControlControllerTest, PrimaryActionUsesBowActionForRangedCommander) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  // Out of sword reach: a man inside it is cut instead (the test below).
  auto* enemy = create_enemy(world, 0.0F, 5.0F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);

  auto* unit = commander->get_component<Engine::Core::UnitComponent>();
  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(commander_data, nullptr);
  unit->spawn_type = Game::Units::SpawnType::Archer;
  commander_data->fpv_controlled = true;

  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->can_melee = true;
  attack->can_ranged = true;
  attack->preferred_mode = Engine::Core::AttackComponent::CombatMode::Ranged;
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Ranged;
  attack->range = 8.0F;
  attack->damage = 12;

  CommanderControlController controller;
  ASSERT_TRUE(press_primary(controller, world, commander->get_id()));

  auto* combat_state = commander->get_component<Engine::Core::CombatStateComponent>();
  auto* action = commander->get_component<Engine::Core::RpgCommanderActionComponent>();
  ASSERT_NE(combat_state, nullptr);
  ASSERT_NE(action, nullptr);

  EXPECT_EQ(attack->current_mode, Engine::Core::AttackComponent::CombatMode::Ranged);
  EXPECT_EQ(combat_state->attack_family, Engine::Core::CombatAttackFamily::Bow);
  EXPECT_EQ(action->active_target_id, 0U)
      << "a drawn bow aims down the view; it does not acquire a melee target";
  EXPECT_EQ(action->combat_action_id,
            static_cast<std::uint8_t>(
                Game::Systems::CombatActions::CombatActionId::RpgBowShot));
}

TEST_F(CommanderControlControllerTest, BowIndicatorRequiresAClearLineFromTheBowHand) {
  using namespace Engine::Core;
  World world;
  auto* archer = create_commander(world, 0.0F, 0.0F);
  archer->add_component<AttackComponent>()->range = 15.0F;
  auto* enemy = create_solo_enemy(world, 0.0F, 9.0F);
  auto* aim = archer->add_component<RpgCommanderAimComponent>();
  aim->stance = FpvWeaponStance::Bow;
  aim->camera_origin_valid = true;
  aim->camera_origin_x = 3.0F;
  aim->camera_origin_y = 1.4F;
  aim->camera_origin_z = 0.0F;
  aim->camera_forward_valid = true;
  aim->camera_forward_x = -3.0F;
  aim->camera_forward_y = -0.3F;
  aim->camera_forward_z = 9.0F;
  Game::Commander::CommanderTargeting targeting;
  auto preview = [&] {
    return targeting.resolve_aim_candidate(
        world, *archer, archer->get_id(), 1, aim, 0.0F);
  };
  EXPECT_EQ(preview(), enemy->get_id());
  aim->camera_forward_x += 0.48F;
  EXPECT_EQ(preview(), 0U);
  aim->camera_forward_x -= 0.48F;
  auto* wagon = create_commander(world, 0.0F, 2.0F);
  wagon->get_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::SupplyWagon;
  world.spatial_index().rebuild(world);
  EXPECT_EQ(preview(), 0U);
}

TEST_F(CommanderControlControllerTest, GuardCancelsBowDrawBeforeCameraPresentation) {
  Engine::Core::World world;
  auto* commander = create_bow_commander(world);

  CommanderControlController controller;
  controller.primary_action_down();
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  auto* aim = commander->get_component<Engine::Core::RpgCommanderAimComponent>();
  ASSERT_NE(aim, nullptr);
  ASSERT_TRUE(aim->is_drawing());

  controller.secondary_action_down();
  ASSERT_TRUE(controller.update_simulation(world, commander->get_id(), 1, 0.016F));
  auto* guard = commander->get_component<Engine::Core::CommanderGuardComponent>();
  ASSERT_NE(guard, nullptr);
  EXPECT_TRUE(guard->active);
  EXPECT_FALSE(aim->is_drawing());
  EXPECT_FALSE(commander->get_component<Engine::Core::RpgCommanderActionComponent>()
                   ->action_running);
}

TEST_F(CommanderControlControllerTest, GuardCancelsEvenAFullyDrawnBowWithoutFiring) {
  Engine::Core::World world;
  world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* commander = create_bow_commander(world);
  CommanderControlController controller;
  controller.primary_action_down();
  advance_bow(controller, world, *commander, 40);
  auto const* aim = commander->get_component<Engine::Core::RpgCommanderAimComponent>();
  ASSERT_NE(aim, nullptr);
  ASSERT_EQ(aim->draw_stage, Engine::Core::BowDrawStage::FullDraw);
  controller.secondary_action_down();
  advance_bow(controller, world, *commander, 1);
  EXPECT_FALSE(aim->is_drawing());
  controller.primary_action_up();
  advance_bow(controller, world, *commander, 40);
  EXPECT_EQ(aim->shot_sequence, 0U);
  EXPECT_TRUE(
      world.get_system<Game::Systems::ProjectileSystem>()->projectiles().empty());
}

TEST_F(CommanderControlControllerTest, BowQueuesTheNextDrawOnlyWhileThePressIsHeld) {
  for (bool const keep_held : {false, true}) {
    SCOPED_TRACE(keep_held);
    Engine::Core::World world;
    world.add_system(std::make_unique<Game::Systems::ProjectileSystem>());
    auto* commander = create_bow_commander(world);
    CommanderControlController controller;
    controller.primary_action_down();
    controller.primary_action_up();
    advance_bow(controller, world, *commander, 1);
    auto const* aim =
        commander->get_component<Engine::Core::RpgCommanderAimComponent>();
    ASSERT_NE(aim, nullptr);
    ASSERT_EQ(aim->shot_sequence, 1U);

    controller.primary_action_down();
    advance_bow(controller, world, *commander, 2);
    EXPECT_FALSE(aim->is_drawing());
    if (!keep_held) {
      controller.primary_action_up();
    }
    advance_bow(controller, world, *commander, 55);
    EXPECT_EQ(aim->is_drawing(), keep_held);
    EXPECT_EQ(aim->shot_sequence, 1U);
    controller.primary_action_up();
    advance_bow(controller, world, *commander, 1);
    EXPECT_EQ(aim->shot_sequence, keep_held ? 2U : 1U);
  }
}

} // namespace TestSupport::Commander
