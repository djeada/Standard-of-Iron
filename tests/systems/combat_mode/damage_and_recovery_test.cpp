#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>

#include "animation/death_pose_manifest.h"
#include "core/component.h"
#include "core/event_manager.h"
#include "core/world.h"
#include "systems/cleanup_system.h"
#include "systems/combat_system/attack_processor.h"
#include "systems/combat_system/combat_state_processor.h"
#include "systems/combat_system/combat_status_effect_processor.h"
#include "systems/combat_system/combat_utils.h"
#include "systems/combat_system/damage_application.h"
#include "systems/combat_system/damage_processor.h"
#include "systems/formation_combat_geometry.h"
#include "systems/healing_rules.h"
#include "systems/healing_system.h"
#include "systems/owner_registry.h"
#include "systems/projectile_system.h"
#include "systems/rpg_combat_system/rpg_commander_damage.h"
#include "tests/support/movement_test_access.h"
#include "tests/systems/combat_mode/fixture.h"
#include "units/spawn_type.h"

namespace Tests::CombatMode {

using namespace Engine::Core;
using namespace Game::Systems;

TEST_F(CombatModeTest, SoldiersNeitherPauseNorTurnAWarElephant) {
  auto* soldier = world->create_entity();
  soldier->add_component<TransformComponent>(-3.0F, 0.0F, 0.0F);
  auto* soldier_unit = soldier->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  soldier_unit->owner_id = 1;
  soldier_unit->spawn_type = Game::Units::SpawnType::Swordsman;

  auto* elephant = world->create_entity();
  auto* elephant_transform =
      elephant->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  elephant_transform->rotation.y = 0.0F;
  auto* elephant_unit = elephant->add_component<UnitComponent>(5000, 5000, 1.0F, 12.0F);
  elephant_unit->owner_id = 2;
  elephant_unit->spawn_type = Game::Units::SpawnType::Elephant;
  elephant->add_component<ElephantComponent>();
  auto* combat_state = elephant->add_component<CombatStateComponent>();
  combat_state->animation_state = CombatAnimationState::WindUp;
  combat_state->state_duration = 1.0F;
  combat_state->state_time = 0.25F;

  Game::Systems::Combat::deal_damage(world.get(), elephant, 5, soldier->get_id());

  EXPECT_FALSE(combat_state->is_hit_paused())
      << "a crowd of blows made every stomp stutter";
  EXPECT_FALSE(elephant_transform->has_desired_yaw)
      << "the elephant keeps facing its own target, not each attacker";
}

TEST_F(CombatModeTest, HitPauseUsesPerUnitCombatAnimationConstant) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Spearman;

  auto* target = world->create_entity();
  target->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* target_unit = target->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  target_unit->owner_id = 2;
  auto* combat_state = target->add_component<CombatStateComponent>();
  combat_state->animation_state = CombatAnimationState::WindUp;
  combat_state->state_duration = 1.0F;
  combat_state->state_time = 0.25F;

  Game::Systems::Combat::deal_damage(world.get(), target, 5, attacker->get_id());

  EXPECT_TRUE(combat_state->is_hit_paused());
  EXPECT_FLOAT_EQ(combat_state->hit_pause_remaining,
                  CombatStateComponent::k_combat_animation_hit_pause_duration);

  Game::Systems::Combat::process_combat_state(
      world.get(), CombatStateComponent::k_combat_animation_hit_pause_duration * 0.5F);
  EXPECT_TRUE(combat_state->is_hit_paused());
  EXPECT_FLOAT_EQ(combat_state->state_time, 0.25F);

  Game::Systems::Combat::process_combat_state(
      world.get(), CombatStateComponent::k_combat_animation_hit_pause_duration * 0.5F);
  EXPECT_FALSE(combat_state->is_hit_paused());
  EXPECT_FLOAT_EQ(combat_state->hit_pause_remaining, 0.0F);

  Game::Systems::Combat::process_combat_state(world.get(), 0.1F);
  EXPECT_GT(combat_state->state_time, 0.25F);
}

TEST_F(CombatModeTest, LethalDamageStartsDeathSequenceBeforeCleanup) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Swordsman;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->current_mode = AttackComponent::CombatMode::Melee;

  auto* target = world->create_entity();
  target->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  target->add_component<RenderableComponent>();
  auto* movement = target->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*target, 6.0F, 5.0F);
  MovementTestAccess::set_vx(*movement, 1.0F);
  MovementTestAccess::set_vz(*movement, 1.0F);
  auto* target_unit = target->add_component<UnitComponent>(30, 100, 1.0F, 12.0F);
  target_unit->owner_id = 2;

  Game::Systems::Combat::deal_damage(world.get(), target, 120, attacker->get_id());

  EXPECT_EQ(target_unit->health, 0);
  auto* death = target->get_component<DeathAnimationComponent>();
  ASSERT_NE(death, nullptr);
  EXPECT_EQ(death->state, DeathSequenceState::Dying);
  EXPECT_EQ(death->profile, DeathSequenceProfile::Infantry);

  EXPECT_EQ(Animation::humanoid_infantry_death_collapse(death->sequence_variant),
            Animation::HumanoidDeathCollapse::SideCrumple);
  EXPECT_FLOAT_EQ(death->state_duration,
                  Animation::humanoid_death_collapse_duration(
                      Animation::HumanoidDeathCollapse::SideCrumple));
  EXPECT_FALSE(target->has_component<PendingRemovalComponent>());
  EXPECT_FALSE(movement->get_has_target());
}

TEST_F(CombatModeTest, TheFallMatchesWhereTheKillingBlowCameFrom) {

  auto kill_from = [this](float attacker_x, float attacker_z) {
    auto* attacker = world->create_entity();
    attacker->add_component<TransformComponent>(attacker_x, 0.0F, attacker_z);
    auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
    attacker_unit->owner_id = 1;
    attacker_unit->spawn_type = Game::Units::SpawnType::Swordsman;

    auto* target = world->create_entity();
    target->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
    auto* target_unit = target->add_component<UnitComponent>(30, 100, 1.0F, 12.0F);
    target_unit->owner_id = 2;

    Game::Systems::Combat::deal_damage(world.get(), target, 120, attacker->get_id());
    auto const* death = target->get_component<DeathAnimationComponent>();
    EXPECT_NE(death, nullptr);
    return death != nullptr
               ? Animation::humanoid_infantry_death_collapse(death->sequence_variant)
               : Animation::HumanoidDeathCollapse::None;
  };

  EXPECT_EQ(kill_from(0.0F, 4.0F), Animation::HumanoidDeathCollapse::BackSprawl);
  EXPECT_EQ(kill_from(0.0F, -4.0F), Animation::HumanoidDeathCollapse::FacePlant);
  EXPECT_EQ(kill_from(4.0F, 0.0F), Animation::HumanoidDeathCollapse::SideCrumple);
}

TEST_F(CombatModeTest, NonLethalDamageQueuesPerSoldierCasualtyAnimations) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Swordsman;

  auto* target = world->create_entity();
  target->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* target_unit = target->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  target_unit->owner_id = 2;
  target_unit->spawn_type = Game::Units::SpawnType::Archer;
  target_unit->render_individuals_per_unit_override = 3;

  Game::Systems::Combat::deal_damage(world.get(), target, 40, attacker->get_id());

  auto* casualties = target->get_component<SoldierCasualtyAnimationComponent>();
  ASSERT_NE(casualties, nullptr);
  ASSERT_EQ(casualties->entries.size(), 1U);
  auto const* hit = target->get_component<FormationHitPresentationComponent>();
  ASSERT_NE(hit, nullptr);
  EXPECT_NE(hit->for_slot(casualties->entries.front().slot_index), nullptr);
  EXPECT_LT(casualties->entries.front().slot_index, 3U);
  EXPECT_EQ(casualties->entries.front().state, DeathSequenceState::Dying);
  EXPECT_FALSE(target->has_component<DeathAnimationComponent>());
}

TEST_F(CombatModeTest, MountedAndElephantVictimsSelectDeathProfiles) {
  auto* mounted = world->create_entity();
  mounted->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* mounted_unit = mounted->add_component<UnitComponent>(120, 120, 1.0F, 12.0F);
  mounted_unit->owner_id = 1;
  mounted_unit->spawn_type = Game::Units::SpawnType::HorseArcher;

  auto* mounted_target = world->create_entity();
  mounted_target->add_component<TransformComponent>(1.5F, 0.0F, 0.0F);
  auto* mounted_target_unit =
      mounted_target->add_component<UnitComponent>(40, 100, 1.0F, 12.0F);
  mounted_target_unit->owner_id = 2;
  mounted_target_unit->spawn_type = Game::Units::SpawnType::MountedSwordsman;

  Game::Systems::Combat::deal_damage(
      world.get(), mounted_target, 80, mounted->get_id());
  auto* mounted_death = mounted_target->get_component<DeathAnimationComponent>();
  ASSERT_NE(mounted_death, nullptr);
  EXPECT_EQ(mounted_death->profile, DeathSequenceProfile::MountedRider);
  EXPECT_EQ(mounted_death->sequence_variant, 0U);

  auto* elephant = world->create_entity();
  elephant->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* elephant_unit = elephant->add_component<UnitComponent>(300, 300, 1.0F, 12.0F);
  elephant_unit->owner_id = 1;
  elephant_unit->spawn_type = Game::Units::SpawnType::Elephant;

  auto* target = world->create_entity();
  target->add_component<TransformComponent>(1.5F, 0.0F, 0.0F);
  auto* target_unit = target->add_component<UnitComponent>(40, 100, 1.0F, 12.0F);
  target_unit->owner_id = 2;
  target_unit->spawn_type = Game::Units::SpawnType::Elephant;

  Game::Systems::Combat::deal_damage(world.get(), target, 80, elephant->get_id());

  auto* death = target->get_component<DeathAnimationComponent>();
  ASSERT_NE(death, nullptr);
  EXPECT_EQ(death->profile, DeathSequenceProfile::Elephant);
  EXPECT_EQ(death->sequence_variant, 0U);
  EXPECT_GE(death->state_duration, 1.2F);
}

TEST_F(CombatModeTest, PerfectGuardNegatesDamageAndDoesNotConsumeCommanderComboState) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 1.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attacker_cmd = attacker->add_component<CommanderComponent>();
  attacker_cmd->combo_step = 2;
  attacker_cmd->power_strike_active = true;

  auto* target = world->create_entity();
  target->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* target_unit = target->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  target_unit->owner_id = 2;
  auto* target_cmd = target->add_component<CommanderComponent>();
  auto* guard = target->add_component<CommanderGuardComponent>();
  guard->active = true;
  guard->perfect_guard_remaining = 0.1F;

  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;

  Game::Systems::RpgCombat::deal_damage_to_rpg_commander(
      world.get(), target, 40, attacker->get_id());

  EXPECT_EQ(target_unit->health, 100);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 100);
  EXPECT_TRUE(attacker->has_component<StaggerComponent>());
  EXPECT_EQ(attacker_cmd->combo_step, 2);
  EXPECT_TRUE(attacker_cmd->power_strike_active);
  EXPECT_FALSE(attacker_cmd->has_combo_contact());
  EXPECT_GT(target_cmd->riposte_window_remaining, 0.0F);
  EXPECT_EQ(target_cmd->riposte_target_id, attacker->get_id());
  EXPECT_FLOAT_EQ(target_cmd->punish_window_remaining, 0.0F)
      << "a perfect guard must not leave the defender open to punishment";
}

TEST_F(CombatModeTest, ABeatenCommanderIsNeverStaggerLocked) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 1.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;

  auto* target = world->create_entity();
  target->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* target_unit = target->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  target_unit->owner_id = 2;
  target->add_component<CommanderComponent>();
  auto* combat_state = target->add_component<CombatStateComponent>();
  combat_state->animation_state = CombatAnimationState::WindUp;

  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;
  target->get_component<UnitComponent>()->health = 100000;
  target->get_component<UnitComponent>()->max_health = 100000;

  for (int blow = 0; blow < 12; ++blow) {
    Game::Systems::RpgCombat::deal_damage_to_rpg_commander(
        world.get(), target, 20, attacker->get_id());
  }

  auto const* stagger = target->get_component<StaggerComponent>();
  ASSERT_NE(stagger, nullptr);

  EXPECT_EQ(stagger->tier, StaggerTier::LightFlinch);
  EXPECT_LE(stagger->remaining, 0.25F);
}

TEST_F(CombatModeTest, AStaggeredCommanderIsNotAPunishOpening) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 1.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;

  auto* target = world->create_entity();
  target->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* target_unit = target->add_component<UnitComponent>(100000, 100000, 1.0F, 12.0F);
  target_unit->owner_id = 2;
  target->add_component<StaggerComponent>(0.5F);

  auto const first = Game::Systems::RpgCombat::deal_commander_attack_damage(
      world.get(), target, 40, attacker->get_id());

  target->remove_component<StaggerComponent>();
  auto const second = Game::Systems::RpgCombat::deal_commander_attack_damage(
      world.get(), target, 40, attacker->get_id());

  EXPECT_EQ(first.effective_damage, second.effective_damage);
}

TEST_F(CombatModeTest, RtsDamageDoesNotReadCommanderGuardOrComboState) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 1.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attacker_cmd = attacker->add_component<CommanderComponent>();
  attacker_cmd->combo_step = 3;
  attacker_cmd->power_strike_active = true;

  auto* target = world->create_entity();
  target->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* target_unit = target->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  target_unit->owner_id = 2;
  auto* target_cmd = target->add_component<CommanderComponent>();
  target_cmd->posture = 95.0F;
  auto* guard = target->add_component<CommanderGuardComponent>();
  guard->active = true;
  guard->perfect_guard_remaining = 0.1F;

  Game::Systems::Combat::deal_damage(world.get(), target, 20, attacker->get_id());

  EXPECT_EQ(target_unit->health, 80);
  EXPECT_TRUE(guard->active);
  EXPECT_FLOAT_EQ(guard->perfect_guard_remaining, 0.1F);
  EXPECT_FLOAT_EQ(target_cmd->posture, 95.0F);
  EXPECT_EQ(attacker_cmd->combo_step, 3);
  EXPECT_TRUE(attacker_cmd->power_strike_active);
  EXPECT_FALSE(attacker_cmd->has_combo_contact());
}

TEST_F(CombatModeTest, RpgCommanderAttackUsesCommanderComboOnFormationDamage) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 1.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attacker_cmd = attacker->add_component<CommanderComponent>();
  attacker_cmd->combo_step = 3;
  attacker_cmd->power_strike_active = true;

  auto* target = world->create_entity();
  target->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* target_unit = target->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  target_unit->owner_id = 2;

  Game::Systems::RpgCombat::deal_commander_attack_damage(
      world.get(),
      target,
      20,
      attacker->get_id(),
      {.swing = AttackDirection::Overhead});

  EXPECT_EQ(target_unit->health, 46);

  EXPECT_TRUE(attacker_cmd->has_combo_contact());
  EXPECT_FALSE(attacker_cmd->power_strike_active);
}

TEST_F(CombatModeTest, GuardBreakDropsGuardAndLetsTheBreakingHitThrough) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 1.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;

  auto* target = world->create_entity();
  target->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* target_unit = target->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  target_unit->owner_id = 2;
  auto* target_cmd = target->add_component<CommanderComponent>();
  target_cmd->posture = 95.0F;
  target_cmd->posture_max = 100.0F;
  auto* guard = target->add_component<CommanderGuardComponent>();
  guard->active = true;

  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;

  Game::Systems::RpgCombat::deal_damage_to_rpg_commander(
      world.get(), target, 20, attacker->get_id());

  EXPECT_EQ(target->get_component<UnitComponent>()->health, 80);
  EXPECT_FALSE(guard->active);
  EXPECT_TRUE(guard->rearm_requires_release);
  EXPECT_GT(guard->guard_break_remaining, 0.0F);
  EXPECT_GT(target_cmd->punish_window_remaining, 0.0F);
}

TEST_F(CombatModeTest, CleanupSystemRunsDeathThenDeadHoldThenSinkingBeforeRemoval) {
  auto* target = world->create_entity();
  auto target_id = target->get_id();
  target->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  target->add_component<RenderableComponent>();
  target->add_component<UnitComponent>(0, 100, 1.0F, 12.0F);
  auto* death = target->add_component<DeathAnimationComponent>();
  death->profile = DeathSequenceProfile::Infantry;
  death->state = DeathSequenceState::Dying;
  death->state_duration = 0.1F;
  death->dead_hold_duration = 0.1F;
  death->sink_duration = 0.1F;
  death->state_time = 0.0F;

  CleanupSystem cleanup;
  cleanup.update(world.get(), 0.02F);
  EXPECT_EQ(death->state, DeathSequenceState::Dying);
  EXPECT_NE(world->get_entity(target_id), nullptr);

  for (int i = 0; i < 6; ++i) {
    cleanup.update(world.get(), 0.02F);
  }
  auto* entity_mid = world->get_entity(target_id);
  ASSERT_NE(entity_mid, nullptr);
  auto* death_mid = entity_mid->get_component<DeathAnimationComponent>();
  ASSERT_NE(death_mid, nullptr);
  EXPECT_EQ(death_mid->state, DeathSequenceState::DeadHold);

  for (int i = 0; i < 6; ++i) {
    cleanup.update(world.get(), 0.02F);
  }
  auto* entity_sinking = world->get_entity(target_id);
  ASSERT_NE(entity_sinking, nullptr);
  auto* death_sinking = entity_sinking->get_component<DeathAnimationComponent>();
  ASSERT_NE(death_sinking, nullptr);
  EXPECT_EQ(death_sinking->state, DeathSequenceState::Sinking);
  EXPECT_TRUE(entity_sinking->get_component<RenderableComponent>()->visible);

  for (int i = 0; i < 6; ++i) {
    cleanup.update(world.get(), 0.02F);
  }
  EXPECT_EQ(world->get_entity(target_id), nullptr);
}

TEST_F(CombatModeTest, GravePriestHealingTargetsUndeadAndLivingHealersSkipThem) {
  HealingSystem healing_system;

  auto* grave_priest = world->create_entity();
  grave_priest->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* grave_priest_unit =
      grave_priest->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  grave_priest_unit->owner_id = 1;
  auto* grave_priest_healer = grave_priest->add_component<HealerComponent>();
  grave_priest_healer->healing_range = 8.0F;
  grave_priest_healer->healing_amount = 12;
  grave_priest_healer->healing_cooldown = 1.0F;
  grave_priest_healer->time_since_last_heal = 1.0F;
  grave_priest_healer->target_affinity = HealerComponent::TargetAffinity::UndeadAllies;

  auto* living_healer = world->create_entity();
  living_healer->add_component<TransformComponent>(0.0F, 0.0F, 1.0F);
  auto* living_healer_unit =
      living_healer->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  living_healer_unit->owner_id = 1;
  auto* living_healer_comp = living_healer->add_component<HealerComponent>();
  living_healer_comp->healing_range = 8.0F;
  living_healer_comp->healing_amount = 9;
  living_healer_comp->healing_cooldown = 1.0F;
  living_healer_comp->time_since_last_heal = 1.0F;
  living_healer_comp->target_affinity = HealerComponent::TargetAffinity::LivingAllies;

  auto* undead_ally = world->create_entity();
  undead_ally->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* undead_unit = undead_ally->add_component<UnitComponent>(50, 80, 1.0F, 12.0F);
  undead_unit->owner_id = 1;
  undead_ally->add_component<UndeadComponent>();

  auto* living_ally = world->create_entity();
  living_ally->add_component<TransformComponent>(2.0F, 0.0F, 1.0F);
  auto* living_unit = living_ally->add_component<UnitComponent>(45, 90, 1.0F, 12.0F);
  living_unit->owner_id = 1;

  healing_system.update(world.get(), 0.1F);

  EXPECT_EQ(undead_unit->health, 62);
  EXPECT_EQ(living_unit->health, 54);
}

TEST_F(CombatModeTest, HealersMendTroopsButNotBuildingsOrSiegeEngines) {
  HealingSystem healing_system;

  auto* healer_entity = world->create_entity();
  healer_entity->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* healer_unit =
      healer_entity->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  healer_unit->owner_id = 1;
  auto* healer = healer_entity->add_component<HealerComponent>();
  healer->healing_range = 8.0F;
  healer->healing_amount = 10;
  healer->healing_cooldown = 1.0F;
  healer->time_since_last_heal = 1.0F;

  auto add_wounded = [&](float x, Game::Units::SpawnType type) {
    auto* entity = world->create_entity();
    entity->add_component<TransformComponent>(x, 0.0F, 0.0F);
    auto* unit = entity->add_component<UnitComponent>(50, 100, 1.0F, 12.0F);
    unit->owner_id = 1;
    unit->spawn_type = type;
    return entity;
  };

  auto* tower = add_wounded(1.0F, Game::Units::SpawnType::DefenseTower);
  tower->add_component<BuildingComponent>();
  auto* ram = add_wounded(2.0F, Game::Units::SpawnType::Ram);
  auto* catapult = add_wounded(3.0F, Game::Units::SpawnType::Catapult);
  auto* swordsman = add_wounded(4.0F, Game::Units::SpawnType::Swordsman);

  healing_system.update(world.get(), 0.1F);

  EXPECT_EQ(tower->get_component<UnitComponent>()->health, 50);
  EXPECT_EQ(ram->get_component<UnitComponent>()->health, 50);
  EXPECT_EQ(catapult->get_component<UnitComponent>()->health, 50);
  EXPECT_EQ(swordsman->get_component<UnitComponent>()->health, 60);
}

TEST_F(CombatModeTest, AHealerCannotHealItself) {
  auto* healer = world->create_entity();
  healer->add_component<TransformComponent>();
  auto* unit = healer->add_component<UnitComponent>(50, 100, 1.0F, 12.0F);
  healer->add_component<HealerComponent>();

  EXPECT_FALSE(HealingRules::heal(*healer, *healer, OwnerRegistry::instance()));
  HealingSystem system;
  for (int tick = 0; tick < 10; ++tick) {
    system.update(world.get(), 1.5F);
  }
  EXPECT_EQ(unit->health, 50);
  EXPECT_FALSE(healer->has_component<HealingRecoveryComponent>());
}

TEST_F(CombatModeTest, AlliedHealersShareAnOrdinaryTargetsPulseInterval) {
  auto& owners = OwnerRegistry::instance();
  for (int owner : {1, 2, 3}) {
    owners.register_owner_with_id(owner, OwnerType::Player, "Player");
    owners.set_owner_team(owner, owner == 3 ? 2 : 1);
  }
  auto add_unit = [&](int owner, float x, int health) {
    auto* entity = world->create_entity();
    entity->add_component<TransformComponent>(x, 0.0F, 0.0F);
    auto* unit = entity->add_component<UnitComponent>(health, 100, 1.0F, 12.0F);
    unit->owner_id = owner;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    return entity;
  };
  for (float x : {0.0F, 1.0F}) {
    auto* healer = add_unit(1, x, 100)->add_component<HealerComponent>();
    healer->healing_amount = 15;
    healer->healing_cooldown = 1.5F;
  }
  auto* ally = add_unit(2, 2.0F, 50);
  auto* allied_unit = ally->get_component<UnitComponent>();
  auto* enemy_unit = add_unit(3, 3.0F, 50)->get_component<UnitComponent>();

  HealingSystem system;
  system.update(world.get(), 1.5F);
  EXPECT_EQ(allied_unit->health, 65);
  EXPECT_EQ(enemy_unit->health, 50);
  system.update(world.get(), 0.5F);
  EXPECT_EQ(allied_unit->health, 65);
  system.update(world.get(), 1.0F);
  EXPECT_EQ(allied_unit->health, 80);

  for (int tick = 0; tick < 16 && allied_unit->health > 0; ++tick) {
    Combat::deal_damage(world.get(), ally, 20);
    system.update(world.get(), 1.5F);
  }
  EXPECT_LE(allied_unit->health, 0);
}

TEST_F(CombatModeTest, HealerRecoverySharesDiminishingReturnsAcrossAlliedCasters) {
  auto& owners = OwnerRegistry::instance();
  for (int owner : {1, 2, 3}) {
    owners.register_owner_with_id(owner, OwnerType::Player, "Player");
    owners.set_owner_team(owner, 1);
  }
  auto add_healer = [&](int owner, int health) {
    auto* entity = world->create_entity();
    auto* unit = entity->add_component<UnitComponent>(health, 100, 1.0F, 12.0F);
    unit->owner_id = owner;
    unit->spawn_type = Game::Units::SpawnType::Healer;
    entity->add_component<HealerComponent>()->healing_amount = 15;
    return entity;
  };
  auto* first = add_healer(1, 100);
  auto* second = add_healer(2, 100);
  auto* target = add_healer(3, 50);
  auto* unit = target->get_component<UnitComponent>();

  HealingSystem system;
  EXPECT_TRUE(HealingRules::heal(*first, *target, owners));
  EXPECT_EQ(unit->health, 53);
  EXPECT_FALSE(HealingRules::heal(*second, *target, owners));
  system.update(world.get(), 1.5F);
  EXPECT_TRUE(HealingRules::heal(*second, *target, owners));
  EXPECT_EQ(unit->health, 54);

  system.update(world.get(), 7.5F);
  EXPECT_FALSE(HealingRules::heal(*first, *target, owners));
  EXPECT_EQ(unit->health, 54);
  system.update(world.get(), 0.5F);
  EXPECT_TRUE(HealingRules::heal(*first, *target, owners));
  EXPECT_EQ(unit->health, 57);
}

TEST_F(CombatModeTest, HealingRestoresSurvivorsWithoutResurrectingFormationCasualties) {
  HealingSystem healing_system;

  auto* healer_entity = world->create_entity();
  healer_entity->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* healer_unit =
      healer_entity->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  healer_unit->owner_id = 1;
  auto* healer = healer_entity->add_component<HealerComponent>();
  healer->healing_range = 8.0F;
  healer->healing_amount = 20;
  healer->healing_cooldown = 1.0F;
  healer->time_since_last_heal = 1.0F;

  auto* formation = world->create_entity();
  formation->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* formation_unit = formation->add_component<UnitComponent>(30, 180, 1.0F, 12.0F);
  formation_unit->owner_id = 1;
  auto* roster = formation->add_component<FormationRosterPresentationComponent>();
  roster->total_count = 18;
  roster->live_count = 4;
  roster->alive.assign(18U, 0U);
  std::fill(roster->alive.end() - 4, roster->alive.end(), std::uint8_t{1U});

  healing_system.update(world.get(), 0.1F);

  EXPECT_EQ(formation_unit->health, 40);
  EXPECT_EQ(resolve_surviving_individual_count(
                formation_unit->health, formation_unit->max_health, 18),
            4);
  EXPECT_EQ(std::count(roster->alive.begin(), roster->alive.end(), std::uint8_t{1U}),
            4);

  healer->time_since_last_heal = healer->healing_cooldown;
  healing_system.update(world.get(), 0.1F);
  EXPECT_EQ(formation_unit->health, 40);
  EXPECT_FALSE(healer->is_healing_active);
}

TEST_F(CombatModeTest, DamageTakenAfterHealthOutrunsTheRosterDoesNotRaiseTheDead) {
  auto* formation = world->create_entity();
  formation->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* formation_unit = formation->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  formation_unit->owner_id = 1;
  formation_unit->spawn_type = Game::Units::SpawnType::Archer;

  const int total_count =
      Game::Systems::FormationCombat::resolve_definition(*formation_unit).total_count;
  ASSERT_GT(total_count, 4);

  auto* roster = formation->add_component<FormationRosterPresentationComponent>();
  roster->total_count = static_cast<std::uint16_t>(total_count);
  roster->live_count = 4;
  roster->alive.assign(static_cast<std::size_t>(total_count), 0U);
  std::fill(roster->alive.end() - 4, roster->alive.end(), std::uint8_t{1U});

  Game::Systems::Combat::apply_unit_damage(world.get(), formation, 10);

  const auto living =
      std::count(roster->alive.begin(), roster->alive.end(), std::uint8_t{1U});
  EXPECT_EQ(living, 4)
      << "a unit whose health outran its roster must not refill its ranks when hit";
  EXPECT_EQ(roster->live_count, living)
      << "the published survivor count must match the slots that are actually alive";
  EXPECT_EQ(Game::Systems::FormationCombat::living_slot_count(*formation, total_count),
            static_cast<int>(living));
  auto const wounded =
      Game::Systems::Combat::apply_unit_damage(world.get(), formation, 89);
  EXPECT_EQ(wounded.new_health, 1);
  EXPECT_EQ(roster->live_count, 1);
  EXPECT_EQ(wounded.queued_soldier_casualties, 3);
}

TEST_F(CombatModeTest, GravePriestSuppressesFireballWhileUndeadHealingIsAvailable) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 14.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::GravePriest;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->current_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->range = 8.0F;
  attacker_attack->damage = 24;
  attacker_attack->cooldown = 0.0F;
  attacker_attack->time_since_last = 1.0F;
  attacker->add_component<SpecialAttackComponent>()->projectile_kind =
      Game::Systems::ProjectileKind::Fireball;
  auto* special_attack = attacker->get_component<SpecialAttackComponent>();
  special_attack->use_projectile_system = true;
  special_attack->splash_radius = 2.4F;
  auto* healer = attacker->add_component<HealerComponent>();
  healer->healing_range = 8.0F;
  healer->healing_amount = 10;
  healer->healing_cooldown = 0.5F;
  healer->time_since_last_heal = 1.0F;
  healer->target_affinity = HealerComponent::TargetAffinity::UndeadAllies;
  healer->suppress_attack_while_healing = true;

  auto* undead_ally = world->create_entity();
  undead_ally->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  auto* undead_unit = undead_ally->add_component<UnitComponent>(60, 80, 1.0F, 12.0F);
  undead_unit->owner_id = 1;
  undead_ally->add_component<UndeadComponent>();

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(6.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto* target = attacker->add_component<AttackTargetComponent>();
  target->target_id = enemy->get_id();
  target->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  auto* projectile_system = world->get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectile_system, nullptr);
  EXPECT_TRUE(projectile_system->projectiles().empty());
  EXPECT_EQ(enemy_unit->health, 100);
}

TEST_F(CombatModeTest,
       FireballProjectileDamagesEnemiesInAreaWithoutHittingAlliedUndead) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 14.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::GravePriest;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->current_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->range = 8.0F;
  attacker_attack->damage = 24;
  attacker_attack->cooldown = 0.0F;
  attacker_attack->time_since_last = 1.0F;
  auto* special_attack = attacker->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  special_attack->use_projectile_system = true;
  special_attack->splash_radius = 2.5F;
  special_attack->splash_damage_multiplier = 0.5F;
  special_attack->fire_patch_duration = 2.0F;
  special_attack->fire_patch_radius = 2.1F;
  special_attack->burn_duration = 1.2F;
  special_attack->burn_tick_interval = 0.3F;
  special_attack->burn_damage_per_tick = 3;

  auto* primary_enemy = world->create_entity();
  primary_enemy->add_component<TransformComponent>(6.0F, 0.0F, 0.0F);
  auto* primary_enemy_unit =
      primary_enemy->add_component<UnitComponent>(40, 40, 1.0F, 12.0F);
  primary_enemy_unit->owner_id = 2;

  auto* splash_enemy = world->create_entity();
  splash_enemy->add_component<TransformComponent>(7.5F, 0.0F, 0.2F);
  auto* splash_enemy_unit =
      splash_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  splash_enemy_unit->owner_id = 2;

  auto* allied_undead = world->create_entity();
  allied_undead->add_component<TransformComponent>(6.5F, 0.0F, 0.1F);
  auto* allied_undead_unit =
      allied_undead->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  allied_undead_unit->owner_id = 1;
  allied_undead->add_component<UndeadComponent>();

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = primary_enemy->get_id();
  attack_target->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);
  complete_authored_action(*world, *attacker);

  auto* projectile_system = world->get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectile_system, nullptr);
  ASSERT_EQ(projectile_system->projectiles().size(), 1U);
  EXPECT_EQ(primary_enemy_unit->health, 40);

  advance_projectiles(*world);

  EXPECT_LT(primary_enemy_unit->health, 40);
  EXPECT_LT(splash_enemy_unit->health, 100);
  EXPECT_EQ(allied_undead_unit->health, 100);
  EXPECT_EQ(world->collect_entities_with<FirePatchComponent>().size(), 1U);
  EXPECT_NE(primary_enemy->get_component<BurningStatusComponent>(), nullptr);
  EXPECT_NE(splash_enemy->get_component<BurningStatusComponent>(), nullptr);
  EXPECT_EQ(allied_undead->get_component<BurningStatusComponent>(), nullptr);

  int const primary_after_impact = primary_enemy_unit->health;
  int const splash_after_impact = splash_enemy_unit->health;
  advance_projectiles(*world, 0.6F, 0.05F);
  EXPECT_LT(primary_enemy_unit->health, primary_after_impact);
  EXPECT_LT(splash_enemy_unit->health, splash_after_impact);
  EXPECT_EQ(allied_undead_unit->health, 100);
}

TEST_F(CombatModeTest, FireballRespectsAttackCooldownBeforeLaunchingProjectile) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 14.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::GravePriest;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->current_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->range = 8.0F;
  attacker_attack->damage = 24;
  attacker_attack->cooldown = 2.0F;
  attacker_attack->time_since_last = 0.2F;
  auto* special_attack = attacker->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  special_attack->use_projectile_system = true;
  special_attack->splash_radius = 2.5F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(6.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  auto* projectile_system = world->get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectile_system, nullptr);
  EXPECT_TRUE(projectile_system->projectiles().empty());
  EXPECT_EQ(enemy_unit->health, 100);
}

TEST_F(CombatModeTest, FireballBurnContinuesAfterCasterDies) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 14.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::GravePriest;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->current_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->range = 8.0F;
  attacker_attack->damage = 24;
  attacker_attack->cooldown = 0.0F;
  attacker_attack->time_since_last = 1.0F;
  auto* special_attack = attacker->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  special_attack->use_projectile_system = true;
  special_attack->splash_radius = 2.0F;
  special_attack->splash_damage_multiplier = 0.6F;
  special_attack->fire_patch_duration = 1.8F;
  special_attack->fire_patch_radius = 1.8F;
  special_attack->burn_duration = 1.4F;
  special_attack->burn_tick_interval = 0.25F;
  special_attack->burn_damage_per_tick = 2;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(6.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);
  complete_authored_action(*world, *attacker);
  advance_projectiles(*world, 0.8F, 0.08F);

  ASSERT_NE(enemy->get_component<BurningStatusComponent>(), nullptr);
  int const health_after_impact = enemy_unit->health;

  world->destroy_entity(attacker->get_id());
  advance_projectiles(*world, 0.6F, 0.05F);

  EXPECT_LT(enemy_unit->health, health_after_impact);
}

TEST_F(CombatModeTest, FireballBurnKeepsIgnitionAgeWhileFirePatchRefreshesDuration) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 14.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::GravePriest;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->current_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->range = 8.0F;
  attacker_attack->damage = 24;
  attacker_attack->cooldown = 0.0F;
  attacker_attack->time_since_last = 1.0F;
  auto* special_attack = attacker->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  special_attack->use_projectile_system = true;
  special_attack->splash_radius = 2.0F;
  special_attack->splash_damage_multiplier = 0.6F;
  special_attack->fire_patch_duration = 1.8F;
  special_attack->fire_patch_radius = 1.8F;
  special_attack->burn_duration = 1.4F;
  special_attack->burn_tick_interval = 0.25F;
  special_attack->burn_damage_per_tick = 2;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(6.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);
  complete_authored_action(*world, *attacker);
  advance_projectiles(*world, 0.8F, 0.08F);

  auto* burning = enemy->get_component<BurningStatusComponent>();
  ASSERT_NE(burning, nullptr);
  float const initial_ignition_elapsed = burning->ignition_elapsed;
  float const refreshed_duration = burning->duration;

  advance_projectiles(*world, 0.4F, 0.05F);

  burning = enemy->get_component<BurningStatusComponent>();
  ASSERT_NE(burning, nullptr);
  EXPECT_GT(burning->ignition_elapsed, initial_ignition_elapsed);
  EXPECT_FLOAT_EQ(burning->duration, refreshed_duration);
  EXPECT_FLOAT_EQ(burning->remaining_duration, burning->duration);
}

TEST_F(CombatModeTest, ABurnTakesHealthWithoutLandingLikeABlow) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(4.0F, 0.0F, 0.0F);
  attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F)->owner_id = 1;

  auto* victim = world->create_entity();
  victim->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  victim->add_component<UnitComponent>(100, 100, 1.0F, 12.0F)->owner_id = 2;
  auto* swing = victim->add_component<CombatStateComponent>();
  auto* burning = victim->add_component<BurningStatusComponent>();
  burning->attacker_id = attacker->get_id();
  burning->remaining_duration = burning->duration = 2.0F;
  burning->tick_interval = 0.25F;
  burning->damage_per_tick = 3;

  int ticks = 0;
  int blows = 0;
  Engine::Core::ScopedEventSubscription<Engine::Core::CombatHitEvent> const listener(
      [&](const Engine::Core::CombatHitEvent& event) {
        ++(event.over_time ? ticks : blows);
      });
  for (int step = 0; step < 4; ++step) {
    (void)Game::Systems::Combat::process_combat_status_effects(world.get(), 0.25F);
  }

  EXPECT_LT(victim->get_component<UnitComponent>()->health, 100);
  EXPECT_GE(ticks, 3);
  EXPECT_EQ(blows, 0) << "a burn was announced as a weapon hit";
  EXPECT_FALSE(swing->is_hit_paused()) << "a burn stopped the victim's own swing";
  auto const* feedback = victim->get_component<Engine::Core::HitFeedbackComponent>();
  EXPECT_TRUE(feedback == nullptr || !feedback->is_reacting);
}

TEST_F(CombatModeTest, CursedVolleyAppliesAndRefreshesCurseOnLivingTargets) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 14.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::SkeletonArcher;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->current_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->range = 8.0F;
  attacker_attack->damage = 14;
  attacker_attack->cooldown = 0.0F;
  attacker_attack->time_since_last = 1.0F;
  auto* special_attack = attacker->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::CursedArrow;
  special_attack->use_projectile_system = true;
  special_attack->cursed_duration = 6.0F;
  special_attack->cursed_morale_penalty_per_hit = 8.0F;
  special_attack->cursed_stacks_per_hit = 1;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(6.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  auto* morale = enemy->add_component<MoraleComponent>();
  morale->morale = 70.0F;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = false;

  auto query_context = Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);
  complete_authored_action(*world, *attacker);
  advance_projectiles(*world, 0.8F, 0.08F);

  auto* cursed = enemy->get_component<CursedStatusComponent>();
  ASSERT_NE(cursed, nullptr);
  EXPECT_EQ(cursed->stacks, 1);
  EXPECT_FLOAT_EQ(morale->morale, 62.0F);

  cursed->remaining_duration = 1.5F;
  attacker_attack->time_since_last = 1.0F;
  query_context = Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);
  complete_authored_action(*world, *attacker);
  advance_projectiles(*world, 0.8F, 0.08F);

  ASSERT_NE(enemy->get_component<CursedStatusComponent>(), nullptr);
  EXPECT_EQ(enemy->get_component<CursedStatusComponent>()->stacks, 2);
  EXPECT_GT(enemy->get_component<CursedStatusComponent>()->remaining_duration, 5.0F);
  EXPECT_FLOAT_EQ(morale->morale, 54.0F);
}

TEST_F(CombatModeTest, CursedVolleyDoesNotAffectUndeadTargets) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 14.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::SkeletonArcher;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->current_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->range = 8.0F;
  attacker_attack->damage = 14;
  attacker_attack->cooldown = 0.0F;
  attacker_attack->time_since_last = 1.0F;
  auto* special_attack = attacker->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::CursedArrow;
  special_attack->use_projectile_system = true;
  special_attack->cursed_duration = 6.0F;
  special_attack->cursed_morale_penalty_per_hit = 8.0F;
  special_attack->cursed_stacks_per_hit = 1;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(6.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  enemy->add_component<UndeadComponent>();
  auto* morale = enemy->add_component<MoraleComponent>();
  morale->morale = 70.0F;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);
  complete_authored_action(*world, *attacker);
  advance_projectiles(*world, 0.8F, 0.08F);

  EXPECT_EQ(enemy_unit->health, 86);
  EXPECT_EQ(morale->morale, 70.0F);
  EXPECT_EQ(enemy->get_component<CursedStatusComponent>(), nullptr);
}

} // namespace Tests::CombatMode
