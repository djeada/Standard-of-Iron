#include <QVector3D>

#include <gtest/gtest.h>
#include <memory>

#include "core/component.h"
#include "core/duellist.h"
#include "core/world.h"
#include "systems/combat_actions/combat_action_definition.h"
#include "systems/combat_status_effect_system.h"
#include "systems/combat_system/arrow_volley.h"
#include "systems/combat_system/combat_hit_resolver.h"
#include "systems/combat_system/combat_status_effect_processor.h"
#include "systems/projectile_system.h"
#include "systems/rpg_combat_system/rpg_commander_damage.h"
#include "tests/systems/combat_mode/fixture.h"

namespace Tests::CombatMode {

using namespace Engine::Core;
using namespace Game::Systems;

TEST_F(CombatModeTest, CombatHitResolverUsesCommanderGuardForCommanderTarget) {
  auto* attacker = make_fpv_commander(*world, 0.0F, 1.0F);
  auto* attacker_cmd = attacker->get_component<CommanderComponent>();
  ASSERT_NE(attacker_cmd, nullptr);
  attacker_cmd->combo_step = 2;
  attacker_cmd->power_strike_active = true;

  auto* target = make_enemy_soldier(*world, 0.0F, 0.0F);
  auto* target_cmd = target->add_component<CommanderComponent>();
  ASSERT_NE(target_cmd, nullptr);
  auto* guard = target->add_component<CommanderGuardComponent>();
  guard->active = true;
  guard->perfect_guard_remaining = 0.1F;
  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;

  auto result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .action_id =
                       Game::Systems::CombatActions::CombatActionId::RpgSwordThrust,
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Sword,
                   .attack_family = CombatAttackFamily::Sword,
                   .attack_direction = AttackDirection::Thrust,
                   .contact_point = QVector3D(0.0F, 0.0F, 0.0F),
                   .distance = 1.0F,
                   .local_forward = 1.0F},
       .damage_profile = {}});

  EXPECT_TRUE(result.attempted);
  EXPECT_FALSE(result.applied());
  EXPECT_TRUE(result.damage.perfect_guarded());
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 100);
  EXPECT_TRUE(attacker->has_component<StaggerComponent>());
  EXPECT_EQ(attacker_cmd->combo_step, 2);
  EXPECT_TRUE(attacker_cmd->power_strike_active);
  EXPECT_GT(target_cmd->riposte_window_remaining, 0.0F);
  EXPECT_EQ(target_cmd->riposte_target_id, attacker->get_id());
  EXPECT_FLOAT_EQ(target_cmd->punish_window_remaining, 0.0F);
}

TEST_F(CombatModeTest, NormalCommanderBlockPreventsHealthDamageAtWeaponContact) {
  auto* attacker = make_fpv_commander(*world, 0.0F, 1.0F);
  auto* target = make_enemy_soldier(*world, 0.0F, 0.0F);
  auto* target_cmd = target->add_component<CommanderComponent>();
  ASSERT_NE(target_cmd, nullptr);
  auto* guard = target->add_component<CommanderGuardComponent>();
  guard->active = true;
  guard->perfect_guard_remaining = 0.0F;
  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;

  auto const result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .action_id =
                       Game::Systems::CombatActions::CombatActionId::RpgSwordThrust,
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Sword,
                   .attack_family = CombatAttackFamily::Sword,
                   .attack_direction = AttackDirection::Thrust,
                   .contact_point = QVector3D(0.0F, 0.9F, 0.35F),
                   .distance = 1.0F,
                   .local_forward = 1.0F},
       .damage_profile = {.posture_damage = 10.0F, .guard_pressure = 14.0F},
       .explicit_raw_damage = 18});

  EXPECT_TRUE(result.attempted);
  EXPECT_FALSE(result.applied());
  EXPECT_TRUE(result.damage.blocked());
  EXPECT_FALSE(result.damage.guard_broken());
  EXPECT_EQ(result.damage.effective_damage, 0);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 100);
  EXPECT_GT(target_cmd->posture, 0.0F);
  auto const* presentation = target->get_component<RpgContactPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  ASSERT_EQ(presentation->entries.size(), 1U);
  EXPECT_EQ(presentation->entries.front().outcome, RpgContactOutcome::Block);
  EXPECT_FLOAT_EQ(presentation->entries.front().x, 0.0F);
  EXPECT_FLOAT_EQ(presentation->entries.front().y, 0.9F);
  EXPECT_FLOAT_EQ(presentation->entries.front().z, 0.35F);
}

TEST_F(CombatModeTest, CombatHitResolverAppliesAuthoredPostureDamageToCommander) {
  auto* attacker = make_fpv_commander(*world, 0.0F, 1.0F);

  auto* target = make_enemy_soldier(*world, 0.0F, 0.0F);
  auto* target_cmd = target->add_component<CommanderComponent>();
  ASSERT_NE(target_cmd, nullptr);
  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordFinisher);
  ASSERT_NE(definition, nullptr);

  auto result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .action_id = definition->id,
                   .weapon_family = definition->weapon_family,
                   .attack_family = definition->attack_family,
                   .attack_direction = definition->attack_direction,
                   .contact_point = QVector3D(0.0F, 0.0F, 0.0F),
                   .distance = 1.0F,
                   .local_forward = 1.0F},
       .damage_profile = definition->damage});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_EQ(result.raw_damage, 15);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 85);
  EXPECT_FLOAT_EQ(target_cmd->posture, definition->damage.posture_damage);
}

TEST_F(CombatModeTest, CombatHitResolverAppliesAuthoredGuardPressure) {
  auto* attacker = make_fpv_commander(*world, 0.0F, 1.0F);

  auto* target = make_enemy_soldier(*world, 0.0F, 0.0F);
  auto* target_cmd = target->add_component<CommanderComponent>();
  ASSERT_NE(target_cmd, nullptr);
  target_cmd->posture = 80.0F;
  target_cmd->posture_max = 100.0F;
  auto* guard = target->add_component<CommanderGuardComponent>();
  guard->active = true;
  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordFinisher);
  ASSERT_NE(definition, nullptr);
  ASSERT_GT(definition->damage.guard_pressure, 20.0F);

  auto result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .action_id = definition->id,
                   .weapon_family = definition->weapon_family,
                   .attack_family = definition->attack_family,
                   .attack_direction = definition->attack_direction,
                   .contact_point = QVector3D(0.0F, 0.0F, 0.0F),
                   .distance = 1.0F,
                   .local_forward = 1.0F},
       .damage_profile = definition->damage});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_TRUE(result.damage.guard_broken());
  EXPECT_FALSE(result.damage.blocked());
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 85);
  EXPECT_FALSE(guard->active);
  EXPECT_TRUE(guard->rearm_requires_release);
  EXPECT_GT(guard->guard_break_remaining, 0.0F);
  EXPECT_FLOAT_EQ(target_cmd->posture, target_cmd->posture_max);
  EXPECT_GT(target_cmd->punish_window_remaining, 0.0F);
}

TEST_F(CombatModeTest, CommanderActionContactMissesABodyRollingAwayFromIt) {
  auto* attacker = make_fpv_commander(*world, 0.0F, 1.0F);
  auto* target = make_enemy_soldier(*world, 0.0F, 0.0F);
  target->add_component<CommanderComponent>();
  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;
  target_rpg->dodge_grace_remaining = 0.10F;
  target_rpg->dodge_dir_x = 0.0F;
  target_rpg->dodge_dir_z = -1.0F;

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordThrust);
  ASSERT_NE(definition, nullptr);
  auto const result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .action_id = definition->id,
                   .weapon_family = definition->weapon_family,
                   .attack_family = definition->attack_family,
                   .attack_direction = definition->attack_direction},
       .damage_profile = definition->damage});

  EXPECT_TRUE(result.attempted);
  EXPECT_FALSE(result.applied());
  EXPECT_TRUE(result.damage.dodged());
  EXPECT_EQ(result.damage.effective_damage, 0);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 100);
  auto const* presentation = target->get_component<RpgContactPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  ASSERT_EQ(presentation->entries.size(), 1U);
  EXPECT_EQ(presentation->entries.front().outcome, RpgContactOutcome::Dodge);
}

TEST_F(CombatModeTest, CommanderFinisherUsesPunishOpeningThroughSharedResolver) {
  auto* attacker = make_fpv_commander(*world, 0.0F, 1.0F);
  auto* attacker_commander = attacker->get_component<CommanderComponent>();
  ASSERT_NE(attacker_commander, nullptr);
  attacker_commander->combo_step = 3;

  auto* target = make_enemy_soldier(*world, 0.0F, 0.0F);
  auto* target_commander = target->add_component<CommanderComponent>();
  target_commander->punish_window_remaining = 0.5F;
  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordFinisher);
  ASSERT_NE(definition, nullptr);
  auto const result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .action_id = definition->id,
                   .weapon_family = definition->weapon_family,
                   .attack_family = definition->attack_family,
                   .attack_direction = definition->attack_direction},
       .damage_profile = definition->damage});

  EXPECT_TRUE(result.applied());
  EXPECT_EQ(result.raw_damage, 15);
  EXPECT_EQ(result.damage.effective_damage, 31);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 69);
  EXPECT_TRUE(attacker_commander->has_combo_contact());
}

TEST_F(CombatModeTest, APerfectGuardDoesNotExposeTheDefenderToTheNextHit) {
  auto* defender = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* defender_cmd = defender->get_component<CommanderComponent>();
  ASSERT_NE(defender_cmd, nullptr);
  auto* guard = defender->add_component<CommanderGuardComponent>();
  guard->active = true;
  guard->perfect_guard_remaining = 0.1F;
  auto* defender_rpg = defender->add_component<RpgHealthComponent>();
  defender_rpg->active = true;
  auto* attacker = make_enemy_soldier(*world, 0.0F, 1.0F);

  auto const turned = Game::Systems::RpgCombat::deal_damage_to_rpg_commander(
      world.get(), defender, 40, attacker->get_id());
  ASSERT_TRUE(turned.perfect_guarded());
  EXPECT_EQ(defender_cmd->riposte_target_id, attacker->get_id());

  guard->active = false;
  auto const follow_up = Game::Systems::RpgCombat::deal_damage_to_rpg_commander(
      world.get(), defender, 10, attacker->get_id());
  EXPECT_GT(follow_up.effective_damage, 0);
  EXPECT_FALSE(defender->has_component<StaggerComponent>())
      << "parrying used to open the parrier, so the next ordinary hit flinched them";
}

TEST_F(CombatModeTest, ARiposteMakesOneHitOnTheTurnedAttackerPunishing) {
  auto* player = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* player_cmd = player->get_component<CommanderComponent>();
  ASSERT_NE(player_cmd, nullptr);
  auto* turned = make_enemy_soldier(*world, 0.0F, 1.0F);
  auto* bystander = make_enemy_soldier(*world, 1.0F, 1.0F);
  player_cmd->riposte_window_remaining = 0.6F;
  player_cmd->riposte_target_id = turned->get_id();

  auto const ordinary = Game::Systems::RpgCombat::deal_commander_attack_damage(
      world.get(), bystander, 15, player->get_id());
  ASSERT_GT(ordinary.effective_damage, 0);
  EXPECT_FALSE(bystander->has_component<StaggerComponent>());
  EXPECT_FLOAT_EQ(player_cmd->riposte_window_remaining, 0.6F)
      << "the riposte belongs to the attacker that was turned";

  auto const riposte = Game::Systems::RpgCombat::deal_commander_attack_damage(
      world.get(), turned, 15, player->get_id());
  EXPECT_GT(riposte.effective_damage, ordinary.effective_damage);
  EXPECT_TRUE(turned->has_component<StaggerComponent>());
  EXPECT_FLOAT_EQ(player_cmd->riposte_window_remaining, 0.0F);
  EXPECT_EQ(player_cmd->riposte_target_id, 0U);

  turned->remove_component<StaggerComponent>();
  auto const after = Game::Systems::RpgCombat::deal_commander_attack_damage(
      world.get(), turned, 15, player->get_id());
  EXPECT_EQ(after.effective_damage, ordinary.effective_damage)
      << "a riposte is one hit";
}

TEST_F(CombatModeTest, CombatHitResolverRoutesProjectileImpactWithExplicitDamage) {
  auto* attacker = make_fpv_bow_commander(*world, 0.0F, 0.0F);
  auto* attack = attacker->get_component<AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->damage = 99;
  auto* special_attack = attacker->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::CursedArrow;
  special_attack->use_projectile_system = true;
  special_attack->cursed_duration = 6.0F;
  special_attack->cursed_morale_penalty_per_hit = 8.0F;
  special_attack->cursed_stacks_per_hit = 1;

  auto* target = make_enemy_soldier(*world, 0.0F, 5.0F);
  auto* target_cmd = target->add_component<CommanderComponent>();
  ASSERT_NE(target_cmd, nullptr);
  auto* morale = target->add_component<MoraleComponent>();
  morale->morale = 70.0F;
  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;

  auto result = Game::Systems::Combat::resolve_projectile_impact_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Bow,
                   .attack_family = CombatAttackFamily::Bow,
                   .attack_direction = AttackDirection::Thrust,
                   .contact_point = QVector3D(0.0F, 1.05F, 5.0F),
                   .from_projectile = true,
                   .projectile_kind = Game::Systems::ProjectileKind::CursedArrow},
       .explicit_raw_damage = 17});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_EQ(result.raw_damage, 17);
  EXPECT_TRUE(result.contact.from_projectile);
  EXPECT_EQ(result.contact.projectile_kind, Game::Systems::ProjectileKind::CursedArrow);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 83);
  auto* cursed = target->get_component<CursedStatusComponent>();
  ASSERT_NE(cursed, nullptr);
  EXPECT_EQ(cursed->stacks, 1);
  EXPECT_FLOAT_EQ(cursed->duration, 6.0F);
  EXPECT_FLOAT_EQ(cursed->remaining_duration, 6.0F);
  EXPECT_FLOAT_EQ(morale->morale, 62.0F);
}

TEST_F(CombatModeTest, CombatHitResolverCursedProjectileSkipsUndeadTarget) {
  auto* attacker = make_fpv_bow_commander(*world, 0.0F, 0.0F);
  auto* special_attack = attacker->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::CursedArrow;
  special_attack->use_projectile_system = true;
  special_attack->cursed_duration = 6.0F;
  special_attack->cursed_morale_penalty_per_hit = 8.0F;
  special_attack->cursed_stacks_per_hit = 1;

  auto* target = make_enemy_soldier(*world, 0.0F, 5.0F);
  target->add_component<UndeadComponent>();
  auto* morale = target->add_component<MoraleComponent>();
  morale->morale = 70.0F;

  auto result = Game::Systems::Combat::resolve_projectile_impact_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Bow,
                   .attack_family = CombatAttackFamily::Bow,
                   .attack_direction = AttackDirection::Thrust,
                   .contact_point = QVector3D(0.0F, 0.0F, 5.0F),
                   .from_projectile = true,
                   .projectile_kind = Game::Systems::ProjectileKind::CursedArrow},
       .explicit_raw_damage = 17});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 83);
  EXPECT_EQ(target->get_component<CursedStatusComponent>(), nullptr);
  EXPECT_FLOAT_EQ(morale->morale, 70.0F);
}

TEST_F(CombatModeTest, CombatHitResolverFireballAppliesBurningStatus) {
  auto* attacker = make_fpv_bow_commander(*world, 0.0F, 0.0F);
  auto* special_attack = attacker->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  special_attack->use_projectile_system = true;
  special_attack->burn_duration = 1.4F;
  special_attack->burn_tick_interval = 0.25F;
  special_attack->burn_damage_per_tick = 2;
  special_attack->bonus_damage_multiplier_vs_fire_vulnerable = 1.7F;

  auto* target = make_enemy_soldier(*world, 0.0F, 5.0F);

  auto result = Game::Systems::Combat::resolve_projectile_impact_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Bow,
                   .attack_family = CombatAttackFamily::Bow,
                   .attack_direction = AttackDirection::Thrust,
                   .contact_point = QVector3D(0.0F, 0.0F, 5.0F),
                   .from_projectile = true,
                   .projectile_kind = Game::Systems::ProjectileKind::Fireball},
       .explicit_raw_damage = 17});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 83);
  auto* burning = target->get_component<BurningStatusComponent>();
  ASSERT_NE(burning, nullptr);
  EXPECT_FLOAT_EQ(burning->duration, 1.4F);
  EXPECT_FLOAT_EQ(burning->remaining_duration, 1.4F);
  EXPECT_FLOAT_EQ(burning->ignition_elapsed, 0.08F);
  EXPECT_FLOAT_EQ(burning->tick_interval, 0.25F);
  EXPECT_EQ(burning->damage_per_tick, 2);
  EXPECT_EQ(burning->attacker_id, attacker->get_id());
  EXPECT_FLOAT_EQ(burning->fire_bonus_multiplier, 1.7F);
}

TEST_F(CombatModeTest, CombatHitResolverFireballRefreshesExistingBurningStatus) {
  auto* attacker = make_fpv_bow_commander(*world, 0.0F, 0.0F);
  auto* special_attack = attacker->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  special_attack->use_projectile_system = true;
  special_attack->burn_duration = 1.4F;
  special_attack->burn_tick_interval = 0.25F;
  special_attack->burn_damage_per_tick = 4;
  special_attack->bonus_damage_multiplier_vs_fire_vulnerable = 1.8F;

  auto* target = make_enemy_soldier(*world, 0.0F, 5.0F);
  auto* burning = target->add_component<BurningStatusComponent>();
  burning->duration = 0.6F;
  burning->remaining_duration = 0.2F;
  burning->ignition_elapsed = 0.5F;
  burning->tick_interval = 0.5F;
  burning->damage_per_tick = 1;
  burning->fire_bonus_multiplier = 1.0F;

  auto result = Game::Systems::Combat::resolve_projectile_impact_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Bow,
                   .attack_family = CombatAttackFamily::Bow,
                   .attack_direction = AttackDirection::Thrust,
                   .contact_point = QVector3D(0.0F, 0.0F, 5.0F),
                   .from_projectile = true,
                   .projectile_kind = Game::Systems::ProjectileKind::Fireball},
       .explicit_raw_damage = 17});

  EXPECT_TRUE(result.attempted);
  EXPECT_TRUE(result.applied());
  EXPECT_FLOAT_EQ(burning->duration, 1.4F);
  EXPECT_FLOAT_EQ(burning->remaining_duration, 1.4F);
  EXPECT_FLOAT_EQ(burning->ignition_elapsed, 0.5F);
  EXPECT_FLOAT_EQ(burning->tick_interval, 0.25F);
  EXPECT_EQ(burning->damage_per_tick, 4);
  EXPECT_EQ(burning->attacker_id, attacker->get_id());
  EXPECT_FLOAT_EQ(burning->fire_bonus_multiplier, 1.8F);
}

TEST_F(CombatModeTest, CombatHitResolverFireballAreaImpactSpawnsFirePatch) {
  auto* attacker = make_fpv_bow_commander(*world, 0.0F, 0.0F);
  auto* special_attack = attacker->add_component<SpecialAttackComponent>();
  special_attack->projectile_kind = Game::Systems::ProjectileKind::Fireball;
  special_attack->use_projectile_system = true;
  special_attack->splash_radius = 1.5F;
  special_attack->splash_damage_multiplier = 0.5F;
  special_attack->fire_patch_duration = 2.0F;
  special_attack->fire_patch_radius = 1.4F;
  special_attack->burn_duration = 1.2F;
  special_attack->burn_tick_interval = 0.3F;
  special_attack->burn_damage_per_tick = 3;

  auto* primary = make_enemy_soldier(*world, 0.0F, 5.0F);
  auto* splash = make_enemy_soldier(*world, 0.6F, 5.2F);
  auto* ally = world->create_entity();
  ally->add_component<TransformComponent>(0.4F, 0.0F, 5.0F);
  auto* ally_unit = ally->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(ally_unit, nullptr);
  ally_unit->owner_id = 1;

  auto result = Game::Systems::Combat::resolve_projectile_area_impact_hit(
      world.get(),
      {.attacker_id = attacker->get_id(),
       .primary_target_id = primary->get_id(),
       .impact_point = QVector3D(0.0F, 0.85F, 5.0F),
       .projectile_kind = Game::Systems::ProjectileKind::Fireball,
       .explicit_raw_damage = 20,
       .radius = 1.5F,
       .splash_damage_multiplier = 0.5F,
       .friendly_fire = false});

  EXPECT_EQ(result.attempted_hits, 2);
  EXPECT_EQ(result.applied_hits, 2);
  EXPECT_TRUE(result.fire_patch_spawned);
  EXPECT_EQ(primary->get_component<UnitComponent>()->health, 80);
  EXPECT_EQ(splash->get_component<UnitComponent>()->health, 90);
  EXPECT_EQ(ally_unit->health, 100);
  EXPECT_NE(primary->get_component<BurningStatusComponent>(), nullptr);
  EXPECT_NE(splash->get_component<BurningStatusComponent>(), nullptr);
  EXPECT_EQ(ally->get_component<BurningStatusComponent>(), nullptr);

  auto fire_patches = world->collect_entities_with<FirePatchComponent>();
  ASSERT_EQ(fire_patches.size(), 1U);
  auto* fire_patch = fire_patches.front()->get_component<FirePatchComponent>();
  auto* fire_patch_transform =
      fire_patches.front()->get_component<TransformComponent>();
  ASSERT_NE(fire_patch, nullptr);
  ASSERT_NE(fire_patch_transform, nullptr);
  EXPECT_FLOAT_EQ(fire_patch->radius, 1.4F);
  EXPECT_FLOAT_EQ(fire_patch->remaining_duration, 2.0F);
  EXPECT_EQ(fire_patch->attacker_id, attacker->get_id());
  EXPECT_EQ(fire_patch->attacker_owner_id, 1);
  EXPECT_FALSE(fire_patch->friendly_fire);
  EXPECT_FLOAT_EQ(fire_patch_transform->position.y, 0.0F);
}

TEST_F(CombatModeTest, CombatStatusEffectsBurningTickRoutesThroughHitResolver) {
  auto* attacker = make_fpv_bow_commander(*world, 0.0F, 0.0F);
  auto* target = make_enemy_soldier(*world, 0.0F, 5.0F);
  auto* target_unit = target->get_component<UnitComponent>();
  ASSERT_NE(target_unit, nullptr);
  auto* target_cmd = target->add_component<CommanderComponent>();
  ASSERT_NE(target_cmd, nullptr);
  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;

  auto* burning = target->add_component<BurningStatusComponent>();
  burning->remaining_duration = 1.0F;
  burning->tick_interval = 0.25F;
  burning->tick_accumulator = 0.0F;
  burning->damage_per_tick = 7;
  burning->attacker_id = attacker->get_id();

  auto result =
      Game::Systems::Combat::process_combat_status_effects(world.get(), 0.25F);

  EXPECT_EQ(result.burning_ticks, 1);
  EXPECT_EQ(result.expired_burning_statuses, 0);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 93);
  ASSERT_NE(target->get_component<BurningStatusComponent>(), nullptr);
  EXPECT_FLOAT_EQ(target->get_component<BurningStatusComponent>()->remaining_duration,
                  0.75F);
}

TEST_F(CombatModeTest, CombatStatusEffectsExpireCursesAndFirePatches) {
  auto* cursed_target = make_enemy_soldier(*world, 10.0F, 5.0F);
  auto* cursed = cursed_target->add_component<CursedStatusComponent>();
  cursed->remaining_duration = 0.1F;

  auto* fire_patch_entity = world->create_entity();
  fire_patch_entity->add_component<TransformComponent>(1.0F, 0.0F, 5.0F);
  auto* fire_patch = fire_patch_entity->add_component<FirePatchComponent>();
  fire_patch->radius = 1.25F;
  fire_patch->duration = 0.3F;
  fire_patch->remaining_duration = 0.3F;
  fire_patch->burn_duration = 0.8F;
  fire_patch->burn_tick_interval = 0.2F;
  fire_patch->burn_damage_per_tick = 3;
  fire_patch->attacker_owner_id = 1;
  fire_patch->attacker_id = 77;
  fire_patch->friendly_fire = false;

  auto* burn_target = make_enemy_soldier(*world, 1.2F, 5.1F);
  burn_target->get_component<UnitComponent>()->owner_id = 2;

  auto first = Game::Systems::Combat::process_combat_status_effects(world.get(), 0.1F);

  EXPECT_EQ(first.expired_curses, 1);
  EXPECT_EQ(cursed_target->get_component<CursedStatusComponent>(), nullptr);
  EXPECT_EQ(first.fire_patch_contacts, 1);
  EXPECT_EQ(first.expired_fire_patches, 0);
  ASSERT_NE(burn_target->get_component<BurningStatusComponent>(), nullptr);
  EXPECT_FLOAT_EQ(
      burn_target->get_component<BurningStatusComponent>()->remaining_duration, 0.8F);

  auto second =
      Game::Systems::Combat::process_combat_status_effects(world.get(), 0.25F);

  EXPECT_EQ(second.expired_fire_patches, 1);
  EXPECT_NE(fire_patch_entity->get_component<PendingRemovalComponent>(), nullptr);
}

TEST_F(CombatModeTest, CombatStatusEffectSystemTicksBurningDuringWorldUpdate) {
  world->add_system(std::make_unique<Game::Systems::CombatStatusEffectSystem>());

  auto* target = make_enemy_soldier(*world, 0.0F, 5.0F);
  auto* target_unit = target->get_component<UnitComponent>();
  ASSERT_NE(target_unit, nullptr);
  auto* burning = target->add_component<BurningStatusComponent>();
  burning->remaining_duration = 0.5F;
  burning->tick_interval = 0.1F;
  burning->damage_per_tick = 5;

  world->update(0.1F);

  EXPECT_EQ(target_unit->health, 95);
  ASSERT_NE(target->get_component<BurningStatusComponent>(), nullptr);
  EXPECT_FLOAT_EQ(target->get_component<BurningStatusComponent>()->remaining_duration,
                  0.4F);
}

TEST_F(CombatModeTest, ProjectileSystemImpactRoutesThroughRpgResolver) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = make_fpv_bow_commander(*world, 0.0F, 0.0F);
  auto* target = make_enemy_soldier(*world, 0.0F, 5.0F);
  auto* target_cmd = target->add_component<CommanderComponent>();
  ASSERT_NE(target_cmd, nullptr);
  auto* target_rpg = target->add_component<RpgHealthComponent>();
  target_rpg->active = true;

  auto* projectile_system = world->get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectile_system, nullptr);
  projectile_system->spawn_arrow(QVector3D(0.0F, 1.15F, 0.0F),
                                 QVector3D(0.0F, 0.85F, 5.0F),
                                 QVector3D(1.0F, 1.0F, 1.0F),
                                 30.0F,
                                 false,
                                 Game::Systems::ProjectileKind::Arrow,
                                 true,
                                 11,
                                 attacker->get_id(),
                                 target->get_id());

  advance_projectiles(*world, 0.6F, 0.05F);

  EXPECT_TRUE(projectile_system->projectiles().empty());
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 89);
  auto const* feedback = attacker->get_component<RpgCommanderTargetComponent>();
  ASSERT_NE(feedback, nullptr);
  EXPECT_EQ(feedback->hit_confirm_sequence, 1U);
  EXPECT_EQ(feedback->recent_hit_target_id, target->get_id());
  EXPECT_FALSE(feedback->recent_hit_blocked);
}

TEST_F(CombatModeTest, GuardUsesTheShotDirectionEvenIfTheArcherHasMoved) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  auto* attacker = make_fpv_bow_commander(*world, 0.0F, 4.0F);
  auto* target = make_enemy_soldier(*world, 0.0F, 0.0F);
  target->add_component<CommanderComponent>();
  auto* health = target->add_component<RpgHealthComponent>();
  health->active = true;
  auto* guard = target->add_component<CommanderGuardComponent>();
  guard->active = true;
  guard->damage_multiplier = 0.0F;
  auto* projectiles = world->get_system<Game::Systems::ProjectileSystem>();
  projectiles->spawn_arrow({0.0F, 1.0F, 4.0F},
                           {0.0F, 1.0F, 0.21F},
                           {1.0F, 1.0F, 1.0F},
                           30.0F,
                           false,
                           Game::Systems::ProjectileKind::Arrow,
                           true,
                           11,
                           attacker->get_id(),
                           target->get_id());
  attacker->get_component<TransformComponent>()->position.z = -4.0F;
  advance_projectiles(*world, 0.6F, 0.05F);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 100);
  EXPECT_EQ(health->last_blow.outcome, RpgContactOutcome::Block);
  EXPECT_NEAR(health->last_blow.bearing_degrees, 0.0F, 0.01F);
  auto const* feedback = attacker->get_component<RpgCommanderTargetComponent>();
  ASSERT_NE(feedback, nullptr);
  EXPECT_EQ(feedback->hit_confirm_sequence, 1U);
  EXPECT_TRUE(feedback->recent_hit_blocked);
}

TEST_F(CombatModeTest, AShieldStopsAnArrowThoughTheManHasTakenAStep) {
  auto* archer = make_enemy_soldier(*world, 0.0F, 9.0F);
  for (float const step : {-0.5F, 0.0F, 0.5F}) {
    SCOPED_TRACE(step);
    world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());
    auto* man = make_fpv_commander(*world, 0.0F, 0.0F);
    auto* health = man->add_component<RpgHealthComponent>();
    health->active = true;
    auto* guard = man->add_component<CommanderGuardComponent>();
    guard->active = true;
    guard->damage_multiplier = 0.0F;
    auto* projectiles = world->get_system<Game::Systems::ProjectileSystem>();
    Game::Systems::Combat::spawn_rts_arrow_volley(archer, man, projectiles, 78);
    ASSERT_FALSE(projectiles->projectiles().empty());

    man->get_component<TransformComponent>()->position.x += step;
    man->get_component<TransformComponent>()->position.z += 0.3F;
    advance_projectiles(*world, 1.5F, 0.05F);

    EXPECT_EQ(man->get_component<UnitComponent>()->health, 100)
        << "the arrow came down where he had stood, past the shield he held up";
    EXPECT_EQ(health->last_blow.outcome, RpgContactOutcome::Block);
    EXPECT_TRUE(guard->active) << "one arrow beat a fresh guard down";
    EXPECT_LT(man->get_component<CommanderComponent>()->posture, 25.0F);
    man->get_component<UnitComponent>()->health = 0;
  }
}

TEST_F(CombatModeTest, AChampionsArrowFindsAManOnHisWayAndMissesOneWhoChangesIt) {
  auto* champion = make_enemy_soldier(*world, 0.0F, 9.0F);
  champion->add_component<DuellistComponent>();
  for (bool const keeps_his_step : {true, false}) {
    SCOPED_TRACE(keeps_his_step);
    world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());
    auto* man = make_fpv_commander(*world, 0.0F, 0.0F);
    man->add_component<RpgHealthComponent>()->active = true;
    man->add_component<MovementComponent>()->set_manual_velocity(2.0F, 0.0F);
    auto* projectiles = world->get_system<Game::Systems::ProjectileSystem>();
    Game::Systems::Combat::spawn_rts_arrow_volley(champion, man, projectiles, 40);

    auto* body = man->get_component<TransformComponent>();
    for (int tick = 0; tick < 30; ++tick) {
      body->position.x += 0.05F * (keeps_his_step ? 2.0F : -2.0F);
      projectiles->update(world.get(), 0.05F);
    }
    int const health = man->get_component<UnitComponent>()->health;
    EXPECT_EQ(health < 100, keeps_his_step);
    man->get_component<UnitComponent>()->health = 0;
  }
}

TEST_F(CombatModeTest, AnArcherAimsAtTheNearSideOfAManFromHisOwnBowHand) {
  auto* archer = make_enemy_soldier(*world, 0.0F, 6.0F);
  auto* man = make_fpv_commander(*world, 0.0F, 0.0F);
  auto const aim = Game::Systems::Combat::aim_at_a_man(*archer, *man, 14.0F);
  EXPECT_GT(aim.contact.z(), 0.2F) << "a shaft that ends behind him passes his shield";
  EXPECT_LT(aim.contact.z(), 0.6F);
  EXPECT_LT(aim.loosed_from.z(), 6.0F);
  EXPECT_LT(aim.loosed_from.y(), 1.4F) << "it left the bow above the archer's head";
  EXPECT_EQ(aim.stands_at, QVector3D(0.0F, 0.0F, 0.0F));
}

TEST_F(CombatModeTest, AnOngoingBurnCannotBeParriedOrReplaceAnImpactCue) {
  auto* target = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* attacker = make_enemy_soldier(*world, 0.0F, 1.0F);
  auto* health = target->add_component<RpgHealthComponent>();
  health->active = true;
  health->dodge_grace_remaining = 0.1F;
  health->last_blow.sequence = 4;
  auto* guard = target->add_component<CommanderGuardComponent>();
  guard->active = true;
  guard->perfect_guard_remaining = 0.2F;
  auto const tick = Game::Systems::Combat::resolve_projectile_impact_hit(
      world.get(),
      {.contact = {.attacker_id = attacker->get_id(),
                   .target_id = target->get_id(),
                   .unaimed = true},
       .explicit_raw_damage = 5});
  EXPECT_EQ(tick.damage.effective_damage, 5);
  EXPECT_EQ(target->get_component<UnitComponent>()->health, 95);
  EXPECT_EQ(health->last_blow.sequence, 4U);
  EXPECT_FLOAT_EQ(guard->perfect_guard_remaining, 0.2F);
}

TEST_F(CombatModeTest, ProjectileDamageAndVisibleImpactPublishOnTheSameArrivalTick) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;

  auto* target = world->create_entity();
  target->add_component<TransformComponent>(10.0F, 0.0F, 0.0F);
  auto* target_unit = target->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  target_unit->owner_id = 2;

  auto* projectile_system = world->get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectile_system, nullptr);
  projectile_system->spawn_arrow(QVector3D(0.0F, 1.0F, 0.0F),
                                 QVector3D(10.0F, 0.0F, 0.0F),
                                 QVector3D(0.8F, 0.9F, 1.0F),
                                 10.0F,
                                 false,
                                 Game::Systems::ProjectileKind::Arrow,
                                 true,
                                 17,
                                 attacker->get_id(),
                                 target->get_id());

  projectile_system->update(world.get(), 0.98F);
  EXPECT_EQ(target_unit->health, 100);
  EXPECT_TRUE(projectile_system->impacts().empty());
  ASSERT_EQ(projectile_system->projectiles().size(), 1U);

  projectile_system->update(world.get(), 0.10F);
  EXPECT_EQ(target_unit->health, 83);
  EXPECT_TRUE(projectile_system->projectiles().empty());
  ASSERT_EQ(projectile_system->impacts().size(), 1U);
  auto const& impact = projectile_system->impacts().front();
  EXPECT_FLOAT_EQ(impact.age, 0.0F);
  EXPECT_TRUE(impact.hit_target);
  EXPECT_TRUE(impact.damage_applied);
  EXPECT_EQ(impact.attacker_id, attacker->get_id());
  EXPECT_EQ(impact.target_id, target->get_id());
}

TEST_F(CombatModeTest, EscapedProjectileStillPublishesVisibleMissWithoutDamage) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;

  auto* target = world->create_entity();
  auto* target_transform = target->add_component<TransformComponent>(8.0F, 0.0F, 0.0F);
  auto* target_unit = target->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  target_unit->owner_id = 2;

  auto* projectile_system = world->get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectile_system, nullptr);
  projectile_system->spawn_arrow(QVector3D(0.0F, 1.0F, 0.0F),
                                 QVector3D(8.0F, 0.0F, 0.0F),
                                 QVector3D(0.8F, 0.9F, 1.0F),
                                 8.0F,
                                 false,
                                 Game::Systems::ProjectileKind::Arrow,
                                 true,
                                 17,
                                 attacker->get_id(),
                                 target->get_id());
  target_transform->position.z = 3.0F;

  projectile_system->update(world.get(), 1.1F);

  EXPECT_EQ(target_unit->health, 100);
  ASSERT_EQ(projectile_system->impacts().size(), 1U);
  EXPECT_FALSE(projectile_system->impacts().front().hit_target);
  EXPECT_FALSE(projectile_system->impacts().front().damage_applied);
}

} // namespace Tests::CombatMode
