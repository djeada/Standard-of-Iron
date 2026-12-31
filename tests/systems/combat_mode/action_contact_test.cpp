#include <gtest/gtest.h>
#include <memory>

#include "core/component.h"
#include "core/world.h"
#include "systems/combat_actions/combat_action_id.h"
#include "systems/combat_system/attack_processor.h"
#include "systems/combat_system/combat_action_processor.h"
#include "systems/combat_system/combat_state_processor.h"
#include "systems/combat_system/combat_utils.h"
#include "systems/projectile_system.h"
#include "systems/rpg_combat_system/rpg_commander_damage.h"
#include "systems/rpg_combat_system/rpg_targeting.h"
#include "tests/systems/combat_mode/fixture.h"

namespace Tests::CombatMode {

using namespace Engine::Core;
using namespace Game::Systems;

TEST_F(CombatModeTest, CommanderActionSwordTraceDealsDamageWhenBladeTouches) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.2F);
  auto* combat_state = begin_commander_strike(commander, enemy->get_id());
  combat_state->state_duration = 0.30F;

  auto* action = start_authored_action_at(
      commander,
      Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
      0.33F);
  ASSERT_NE(action, nullptr);

  Game::Systems::Combat::process_combat_state(
      world.get(),
      action_seconds(Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
                     0.026F));

  EXPECT_EQ(enemy->get_component<UnitComponent>()->health, 100);
  EXPECT_EQ(action->last_hit_target_id, 0U);
  EXPECT_EQ(action->hit_target_count, 0U);

  Game::Systems::Combat::process_combat_state(
      world.get(),
      action_seconds(Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
                     0.077F));

  EXPECT_EQ(enemy->get_component<UnitComponent>()->health, 90);
  EXPECT_EQ(action->last_hit_target_id, enemy->get_id());
  EXPECT_EQ(action->hit_target_count, 1U);
  EXPECT_EQ(action->hit_target_ids[0], enemy->get_id());
}

TEST_F(CombatModeTest, CommanderBladeContactSelectsExactFormationSoldier) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* formation = make_enemy_soldier(*world, 0.0F, 1.45F);
  auto* formation_unit = formation->get_component<UnitComponent>();
  ASSERT_NE(formation_unit, nullptr);
  formation_unit->render_individuals_per_unit_override = 6;
  auto* combat_state = begin_commander_strike(commander, formation->get_id());
  combat_state->state_duration = 0.30F;

  auto* action = start_authored_action_at(
      commander,
      Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
      0.33F);
  ASSERT_NE(action, nullptr);
  action->active_target_id = formation->get_id();

  Game::Systems::Combat::process_combat_state(
      world.get(),
      action_seconds(Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
                     0.102F));

  EXPECT_LT(formation_unit->health, 100);
  EXPECT_EQ(action->last_hit_target_id, formation->get_id());
  EXPECT_NE(action->last_hit_soldier_slot,
            RpgCommanderTargetComponent::k_no_soldier_slot);
  auto const* hit = formation->get_component<FormationHitPresentationComponent>();
  ASSERT_NE(hit, nullptr);
  EXPECT_NE(hit->for_slot(action->last_hit_soldier_slot), nullptr);
  auto const resolved = Game::Systems::RpgCombat::resolve_soldier_target(
      *formation, action->last_hit_soldier_slot);
  EXPECT_TRUE(resolved.has_value());
  auto const* target_state = commander->get_component<RpgCommanderTargetComponent>();
  ASSERT_NE(target_state, nullptr);
  EXPECT_EQ(target_state->recent_hit_target_id, formation->get_id());
  EXPECT_EQ(target_state->recent_hit_soldier_slot, action->last_hit_soldier_slot);
}

TEST_F(CombatModeTest, EnemyRtsSwordDamagesCommanderOnlyAtAuthoredBladeContact) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* rpg_health = commander->add_component<RpgHealthComponent>();
  rpg_health->active = true;

  auto* attacker = make_enemy_soldier(*world, 0.0F, -1.45F);
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->melee_damage = 23;
  auto* target = attacker->add_component<AttackTargetComponent>();
  target->target_id = commander->get_id();
  auto* state = attacker->add_component<CombatStateComponent>();
  state->animation_state = CombatAnimationState::Strike;
  state->state_duration = 1.0F;
  auto* action = start_authored_action_at(
      attacker, Game::Systems::CombatActions::CombatActionId::RtsSwordStrike, 0.20F);
  ASSERT_NE(action, nullptr);
  action->active_target_id = commander->get_id();
  action->requested_damage = 23;

  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.15F);
  EXPECT_EQ(commander->get_component<UnitComponent>()->health, 100);

  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.20F);

  EXPECT_EQ(commander->get_component<UnitComponent>()->health, 77);
  EXPECT_EQ(action->last_hit_target_id, commander->get_id());
  EXPECT_EQ(action->last_damage, 23);
  auto const* presentation =
      commander->get_component<RpgContactPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  ASSERT_FALSE(presentation->entries.empty());
  EXPECT_EQ(presentation->entries.back().outcome, RpgContactOutcome::Damage);
}

TEST_F(CombatModeTest, MovingCommanderOutsideBladeTracePreventsEnemyRtsDamage) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* commander_transform = commander->get_component<TransformComponent>();
  ASSERT_NE(commander_transform, nullptr);
  auto* rpg_health = commander->add_component<RpgHealthComponent>();
  rpg_health->active = true;

  auto* attacker = make_enemy_soldier(*world, 0.0F, -1.45F);
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->melee_damage = 23;
  auto* target = attacker->add_component<AttackTargetComponent>();
  target->target_id = commander->get_id();
  auto* state = attacker->add_component<CombatStateComponent>();
  state->animation_state = CombatAnimationState::Strike;
  state->state_duration = 1.0F;
  auto* action = start_authored_action_at(
      attacker, Game::Systems::CombatActions::CombatActionId::RtsSwordStrike, 0.20F);
  ASSERT_NE(action, nullptr);
  action->active_target_id = commander->get_id();
  action->requested_damage = 23;

  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.15F);
  commander_transform->position.x = 5.0F;
  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.25F);

  EXPECT_EQ(commander->get_component<UnitComponent>()->health, 100);
  EXPECT_EQ(action->last_hit_target_id, 0U);
  EXPECT_EQ(commander->get_component<RpgContactPresentationComponent>(), nullptr);
}

TEST_F(CombatModeTest, CommanderActionSwordTraceMissDoesNotUseImpactFallback) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* enemy = make_enemy_soldier(*world, 0.0F, -1.2F);
  auto* combat_state = begin_commander_strike(commander, enemy->get_id());
  combat_state->state_duration = 0.30F;

  auto* action = start_authored_action_at(
      commander,
      Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
      0.33F);
  ASSERT_NE(action, nullptr);

  Game::Systems::Combat::process_combat_state(world.get(), 0.06F);
  Game::Systems::Combat::process_combat_state(world.get(), 0.24F);

  EXPECT_EQ(enemy->get_component<UnitComponent>()->health, 100);
  EXPECT_EQ(action->last_hit_target_id, 0U);
  EXPECT_EQ(action->hit_target_count, 0U);
}

TEST_F(CombatModeTest, CommanderDuelTargetIsHitOnlyOncePerAuthoredSwing) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* target = make_enemy_soldier(*world, 0.0F, 1.5F);
  target->add_component<CommanderComponent>();
  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;
  auto* combat_state = begin_commander_strike(commander, target->get_id());
  combat_state->state_duration = 0.30F;
  auto* action = start_authored_action_at(
      commander,
      Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
      0.48F);
  ASSERT_NE(action, nullptr);
  action->active_target_id = target->get_id();

  Game::Systems::Combat::process_combat_state(world.get(), 0.04F);
  int const hp_after_first_contact = target->get_component<UnitComponent>()->health;
  Game::Systems::Combat::process_combat_state(world.get(), 0.04F);

  EXPECT_LT(hp_after_first_contact, 100);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, hp_after_first_contact);
  EXPECT_EQ(action->hit_target_count, 1U);
  EXPECT_EQ(action->hit_target_ids[0], target->get_id());
}

TEST_F(CombatModeTest, MountedSwordActionTraceDealsDamageDuringActiveWindow) {
  auto* commander = make_fpv_mounted_sword_commander(*world, 0.0F, 0.0F);
  auto* enemy = make_enemy_soldier(*world, 0.45F, 0.32F);
  auto* combat_state = begin_commander_strike(commander, enemy->get_id());
  combat_state->state_duration = 0.30F;
  combat_state->attack_family = CombatAttackFamily::Sword;

  auto* action = start_authored_action_at(
      commander,
      Game::Systems::CombatActions::CombatActionId::MountedSwordSlash,
      0.28F);
  ASSERT_NE(action, nullptr);

  Game::Systems::Combat::process_combat_state(world.get(), 0.06F);

  EXPECT_EQ(enemy->get_component<UnitComponent>()->health, 79);
  EXPECT_EQ(action->last_hit_target_id, enemy->get_id());
  EXPECT_EQ(action->hit_target_count, 1U);
}

TEST_F(CombatModeTest, MountedSpearActionTraceDealsDamageDuringActiveWindow) {
  auto* commander = make_fpv_mounted_spear_commander(*world, 0.0F, 0.0F);
  auto* enemy = make_enemy_soldier(*world, -0.10F, 2.0F);
  auto* combat_state = begin_commander_strike(commander, enemy->get_id());
  combat_state->state_duration = 0.30F;
  combat_state->attack_family = CombatAttackFamily::Spear;

  auto* action = start_authored_action_at(
      commander,
      Game::Systems::CombatActions::CombatActionId::MountedSpearThrust,
      0.24F);
  ASSERT_NE(action, nullptr);

  for (int frame = 0;
       frame < 20 && enemy->get_component<UnitComponent>()->health == 100;
       ++frame) {
    Game::Systems::Combat::process_combat_state(
        world.get(),
        action_seconds(Game::Systems::CombatActions::CombatActionId::MountedSpearThrust,
                       0.018F));
  }

  EXPECT_EQ(enemy->get_component<UnitComponent>()->health, 78);
  EXPECT_EQ(action->last_hit_target_id, enemy->get_id());
  EXPECT_EQ(action->hit_target_count, 1U);
}

TEST_F(CombatModeTest, MountedWeaponActionMissDoesNotUseBroadShapeFallback) {
  auto* sword_commander = make_fpv_mounted_sword_commander(*world, 0.0F, 0.0F);
  auto* sword_enemy = make_enemy_soldier(*world, 0.0F, 2.0F);
  auto* sword_state = begin_commander_strike(sword_commander, sword_enemy->get_id());
  sword_state->state_duration = 0.30F;
  sword_state->attack_family = CombatAttackFamily::Sword;
  auto* sword_action = start_authored_action_at(
      sword_commander,
      Game::Systems::CombatActions::CombatActionId::MountedSwordSlash,
      0.28F);
  ASSERT_NE(sword_action, nullptr);

  Game::Systems::Combat::process_combat_state(world.get(), 0.16F);

  EXPECT_EQ(sword_enemy->get_component<UnitComponent>()->health, 100);
  EXPECT_EQ(sword_action->last_hit_target_id, 0U);
  EXPECT_EQ(sword_action->hit_target_count, 0U);

  auto* spear_commander = make_fpv_mounted_spear_commander(*world, 4.0F, 0.0F);
  auto* spear_enemy = make_enemy_soldier(*world, 4.0F, 3.0F);
  auto* spear_state = begin_commander_strike(spear_commander, spear_enemy->get_id());
  spear_state->state_duration = 0.30F;
  spear_state->attack_family = CombatAttackFamily::Spear;
  auto* spear_action = start_authored_action_at(
      spear_commander,
      Game::Systems::CombatActions::CombatActionId::MountedSpearThrust,
      0.24F);
  ASSERT_NE(spear_action, nullptr);

  Game::Systems::Combat::process_combat_state(world.get(), 0.16F);

  EXPECT_EQ(spear_enemy->get_component<UnitComponent>()->health, 100);
  EXPECT_EQ(spear_action->last_hit_target_id, 0U);
  EXPECT_EQ(spear_action->hit_target_count, 0U);
}

TEST_F(CombatModeTest, CommanderBowActionReleasesProjectileAtAuthoredEvent) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* commander = make_fpv_bow_commander(*world, 0.0F, 0.0F);
  auto* enemy = make_enemy_soldier(*world, 0.0F, 5.0F);
  auto* combat_state = begin_commander_strike(commander, enemy->get_id());
  combat_state->state_duration = 0.30F;
  combat_state->attack_family = CombatAttackFamily::Bow;

  auto* action = start_authored_action_at(
      commander, Game::Systems::CombatActions::CombatActionId::RpgBowShot, 0.39F);
  ASSERT_NE(action, nullptr);

  auto* projectile_system = world->get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectile_system, nullptr);

  Game::Systems::Combat::process_combat_state(
      world.get(),
      action_seconds(Game::Systems::CombatActions::CombatActionId::RpgBowShot, 0.057F));

  EXPECT_TRUE(projectile_system->projectiles().empty());

  Game::Systems::Combat::process_combat_state(
      world.get(),
      action_seconds(Game::Systems::CombatActions::CombatActionId::RpgBowShot, 0.039F));

  ASSERT_EQ(projectile_system->projectiles().size(), 1U);
  auto const& projectile = projectile_system->projectiles().front();
  EXPECT_TRUE(projectile->should_apply_damage());
  EXPECT_EQ(projectile->get_attacker_id(), commander->get_id());
  EXPECT_EQ(projectile->get_target_id(), enemy->get_id());
  EXPECT_EQ(projectile->get_damage(), 13);
  EXPECT_EQ(action->last_hit_target_id, enemy->get_id());
  EXPECT_EQ(action->last_damage, 13);
  EXPECT_EQ(enemy->get_component<UnitComponent>()->health, 100);
}

TEST_F(CombatModeTest, CommanderStrikeConnectsWithEnemyInSwingArcWhenLockFled) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* fled = make_enemy_soldier(*world, 0.0F, 6.0F);
  auto* in_arc = make_enemy_soldier(*world, 0.3F, 1.4F);
  begin_commander_strike(commander, fled->get_id());
  auto* action = start_authored_action_at(
      commander, Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft, 0.0F);
  ASSERT_NE(action, nullptr);

  for (int frame = 0;
       frame < 90 && in_arc->get_component<UnitComponent>()->health == 100;
       ++frame) {
    Game::Systems::Combat::process_combat_state(world.get(), 1.0F / 60.0F);
  }

  EXPECT_EQ(fled->get_component<UnitComponent>()->health, 100);
  EXPECT_LT(in_arc->get_component<UnitComponent>()->health, 100);
  EXPECT_EQ(action->hit_target_count, 1U);
}

TEST_F(CombatModeTest, BackRankMeleeEnemyCannotStrikeFpvCommander) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* rpg_health = commander->add_component<RpgHealthComponent>();
  rpg_health->active = true;

  auto* front_attacker = make_enemy_soldier(*world, 0.0F, 2.0F);

  auto* back_rank = world->create_entity();
  back_rank->add_component<TransformComponent>(1.2F, 0.0F, 0.0F);
  auto* back_rank_unit = back_rank->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  back_rank_unit->owner_id = 2;
  auto* back_rank_attack = back_rank->add_component<AttackComponent>();
  back_rank_attack->can_melee = true;
  back_rank_attack->can_ranged = false;
  back_rank_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  back_rank_attack->current_mode = AttackComponent::CombatMode::Melee;
  back_rank_attack->melee_range = 1.6F;
  back_rank_attack->melee_damage = 10;
  back_rank_attack->melee_cooldown = 0.0F;
  back_rank_attack->time_since_last = 1.0F;
  auto* attack_target = back_rank->add_component<AttackTargetComponent>();
  attack_target->target_id = commander->get_id();
  attack_target->should_chase = true;

  auto* engagement = commander->add_component<RpgEngagementComponent>();
  engagement->engagement_slots.push_back(
      {.entity_id = front_attacker->get_id(), .pressing = true});
  engagement->engagement_slots.push_back(
      {.entity_id = back_rank->get_id(), .obstructed = true, .pressing = false});

  auto const first_query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), first_query_context, 0.016F);

  EXPECT_EQ(commander->get_component<UnitComponent>()->health, 100);

  engagement->engagement_slots[0].pressing = false;
  engagement->engagement_slots[1].obstructed = false;
  engagement->engagement_slots[1].pressing = true;

  auto const second_query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), second_query_context, 0.016F);

  EXPECT_LT(commander->get_component<UnitComponent>()->health, 100);
}

} // namespace Tests::CombatMode
