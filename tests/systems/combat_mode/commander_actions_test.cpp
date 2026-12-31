#include <QVector3D>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <vector>

#include "core/component.h"
#include "core/world.h"
#include "systems/combat_actions/combat_action_definition.h"
#include "systems/combat_actions/combat_action_events.h"
#include "systems/combat_actions/combat_action_service.h"
#include "systems/combat_actions/weapon_trace.h"
#include "systems/combat_system/arrow_volley.h"
#include "systems/combat_system/combat_hit_resolver.h"
#include "systems/combat_system/combat_state_processor.h"
#include "systems/combat_system/combat_status_effect_processor.h"
#include "systems/combat_system/damage_application.h"
#include "systems/combat_system/damage_processor.h"
#include "systems/rpg_combat_system/rpg_targeting.h"
#include "tests/systems/combat_mode/fixture.h"
#include "units/spawn_type.h"

namespace Tests::CombatMode {

using namespace Engine::Core;
using namespace Game::Systems;

TEST_F(CombatModeTest, CommanderStrikeAdvancesAuthoredActionEvents) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* combat_state = begin_commander_strike(commander, 0U);
  combat_state->state_duration = 0.30F;

  auto* action = start_authored_action_at(
      commander,
      Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
      0.36F);
  ASSERT_NE(action, nullptr);

  Game::Systems::Combat::process_combat_state(
      world.get(),
      action_seconds(Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
                     0.026F));

  auto const& slash = *Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft);
  EXPECT_EQ(Game::Systems::CombatActions::last_event(*action, slash),
            Game::Systems::CombatActions::CombatActionEventType::WeaponTraceStart);

  Game::Systems::Combat::process_combat_state(
      world.get(),
      action_seconds(Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
                     0.234F));

  EXPECT_EQ(Game::Systems::CombatActions::last_event(*action, slash),
            Game::Systems::CombatActions::CombatActionEventType::WeaponTraceEnd);
}

TEST_F(CombatModeTest, OnlyARivalsOwnBlowCanHoldThePlayer) {
  // A crowd hacking at him must not be able to stall his swing. A blow of the man he
  // duels does, as his own does with that man.
  for (bool const rival : {true, false}) {
    auto* player = make_fpv_commander(*world, rival ? 0.0F : 40.0F, 0.0F);
    player->get_component<CommanderComponent>()->fpv_controlled = true;
    player->add_component<RpgHealthComponent>()->active = true;
    begin_commander_strike(player, 0U);
    auto* attacker = make_enemy_soldier(*world, rival ? 0.0F : 40.0F, 1.0F);
    if (rival) {
      attacker->add_component<CommanderComponent>();
    }
    auto const* action = start_authored_action_at(
        player, Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft, 0.10F);
    float const before = action->normalized_action_time;
    Game::Systems::Combat::apply_hit_feedback(
        player, attacker->get_id(), world.get(), {});
    Game::Systems::Combat::process_combat_state(world.get(), 0.02F);
    EXPECT_EQ(action->normalized_action_time > before, !rival);
  }
}

TEST_F(CombatModeTest, BowActiveWindowDoesNotEnableWeaponTrace) {
  auto* commander = make_fpv_bow_commander(*world, 0.0F, 0.0F);
  auto* combat_state = begin_commander_strike(commander, 0U);
  combat_state->state_duration = 0.30F;

  auto* action = start_authored_action_at(
      commander, Game::Systems::CombatActions::CombatActionId::RpgBowShot, 0.295F);
  ASSERT_NE(action, nullptr);

  Game::Systems::Combat::process_combat_state(world.get(), 0.02F);

  EXPECT_EQ(Game::Systems::CombatActions::last_event(
                *action,
                *Game::Systems::CombatActions::find_combat_action_definition(
                    Game::Systems::CombatActions::CombatActionId::RpgBowShot)),
            Game::Systems::CombatActions::CombatActionEventType::ActiveStart);
}

TEST_F(CombatModeTest, AuthoredActionTimelineDoesNotReadCompatibilityPhase) {
  RpgCommanderActionComponent action;
  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordThrust);
  ASSERT_NE(definition, nullptr);
  action.combat_action_id = static_cast<std::uint8_t>(definition->id);
  action.action_duration = definition->duration_seconds;
  Game::Systems::CombatActions::reset_combat_action_event_runtime(action);

  CombatStateComponent compatibility_state;
  compatibility_state.animation_state = CombatAnimationState::Idle;
  compatibility_state.state_time = 999.0F;

  auto const events = Game::Systems::CombatActions::advance_combat_action_events(
      action, definition->duration_seconds * 0.40F, *definition);

  EXPECT_NEAR(action.normalized_action_time, 0.40F, 0.0001F);
  EXPECT_EQ(Game::Systems::CombatActions::last_event(action, *definition),
            Game::Systems::CombatActions::CombatActionEventType::WeaponTraceStart);
  EXPECT_FALSE(events.empty());
  EXPECT_EQ(compatibility_state.animation_state, CombatAnimationState::Idle);
}

TEST_F(CombatModeTest, AWeaponTraceContactLandsOnTheTargetsHurtBody) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.3F);
  ASSERT_NE(enemy, nullptr);

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordOverhead);
  ASSERT_NE(definition, nullptr);

  auto* action = start_authored_action_at(
      commander, Game::Systems::CombatActions::CombatActionId::RpgSwordOverhead, 0.44F);
  ASSERT_NE(action, nullptr);
  action->active_target_id = enemy->get_id();

  auto const contact = Game::Systems::CombatActions::find_weapon_trace_contact(
      *world, *commander, *definition, {0.44F, 0.58F}, enemy->get_id());
  ASSERT_EQ(contact.target_id, enemy->get_id());

  auto const* enemy_transform = enemy->get_component<TransformComponent>();
  ASSERT_NE(enemy_transform, nullptr);
  float const local_height = contact.contact_point.y() - enemy_transform->position.y;
  EXPECT_GE(local_height, Game::Systems::RpgCombat::k_hurt_body_min_height);
  EXPECT_LE(local_height, Game::Systems::RpgCombat::k_hurt_body_max_height);

  float const planar =
      std::hypot(contact.contact_point.x() - enemy_transform->position.x,
                 contact.contact_point.z() - enemy_transform->position.z);
  EXPECT_LE(planar, 1.0F);
}

TEST_F(CombatModeTest, OneActionAppliesOneDamageAtEverySimulationRate) {
  const std::array<float, 4> rates{30.0F, 60.0F, 120.0F, 4.0F};
  std::vector<int> damage_per_rate;
  std::vector<int> contacts_per_rate;

  for (float const rate : rates) {
    World rate_world;
    auto* commander = make_fpv_commander(rate_world, 0.0F, 0.0F);
    auto* enemy = make_enemy_soldier(rate_world, 0.0F, 1.3F);
    ASSERT_NE(commander, nullptr) << rate;
    ASSERT_NE(enemy, nullptr) << rate;

    auto* enemy_unit = enemy->get_component<UnitComponent>();
    ASSERT_NE(enemy_unit, nullptr) << rate;
    enemy_unit->health = 5000;
    enemy_unit->max_health = 5000;

    auto* combat_state = begin_commander_strike(commander, enemy->get_id());
    ASSERT_NE(combat_state, nullptr) << rate;
    combat_state->state_duration = 0.30F;
    auto* action = start_authored_action_at(
        commander,
        Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft,
        0.0F);
    ASSERT_NE(action, nullptr) << rate;
    action->active_target_id = enemy->get_id();

    float const dt = 1.0F / rate;
    float elapsed = 0.0F;
    while (elapsed < action->action_duration + dt) {
      Game::Systems::Combat::process_combat_state(&rate_world, dt);
      elapsed += dt;
    }

    damage_per_rate.push_back(5000 - enemy_unit->health);
    contacts_per_rate.push_back(static_cast<int>(action->hit_target_count));
  }

  ASSERT_EQ(damage_per_rate.size(), rates.size());
  for (std::size_t index = 1; index < damage_per_rate.size(); ++index) {
    EXPECT_EQ(damage_per_rate[index], damage_per_rate[0])
        << "rate " << rates[index] << " Hz applied different damage";
    EXPECT_EQ(contacts_per_rate[index], contacts_per_rate[0])
        << "rate " << rates[index] << " Hz resolved a different contact count";
  }
  EXPECT_GT(damage_per_rate[0], 0);
  EXPECT_LE(contacts_per_rate[0], 1);
}

TEST_F(CombatModeTest, CommanderLauncherBreaksPoiseAndCreatesBallisticLift) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.3F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);
  enemy->add_component<PoiseComponent>(20.0F);

  auto* combat_state = begin_commander_strike(commander, enemy->get_id());
  ASSERT_NE(combat_state, nullptr);
  auto* action = start_authored_action_at(
      commander,
      Game::Systems::CombatActions::CombatActionId::CommanderSwordLauncher,
      0.0F);
  ASSERT_NE(action, nullptr);
  action->active_target_id = enemy->get_id();

  complete_authored_action(*world, *commander);

  auto const* poise = enemy->get_component<PoiseComponent>();
  auto const* stagger = enemy->get_component<StaggerComponent>();
  auto const* launch = enemy->get_component<CombatLaunchComponent>();
  ASSERT_NE(poise, nullptr);
  ASSERT_NE(stagger, nullptr);
  ASSERT_NE(launch, nullptr);
  EXPECT_EQ(stagger->tier, StaggerTier::Knockback);
  EXPECT_GT(launch->velocity_y, 0.0F);
  EXPECT_GT(action->hit_target_count, 0U);
}

TEST_F(CombatModeTest, ABlowThatLandsGivesBackPartOfWhatItCost) {
  using Game::Systems::CombatActions::CombatActionId;
  auto const* slash = Game::Systems::CombatActions::find_combat_action_definition(
      CombatActionId::RpgSwordSlashLeft);
  ASSERT_NE(slash, nullptr);
  EXPECT_FLOAT_EQ(slash->light_stamina_cost,
                  CombatStateComponent::k_stamina_cost_commander_light_attack);
  EXPECT_FLOAT_EQ(slash->heavy_stamina_cost,
                  CombatStateComponent::k_stamina_cost_commander_heavy_attack);

  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.3F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(enemy, nullptr);
  auto* stamina = commander->add_component<StaminaComponent>();
  stamina->max_stamina = 180.0F;
  stamina->stamina = 100.0F;
  stamina->regen_delay_remaining = 0.5F;

  ASSERT_NE(begin_commander_strike(commander, enemy->get_id()), nullptr);
  auto* action =
      start_authored_action_at(commander, CombatActionId::RpgSwordSlashLeft, 0.0F);
  ASSERT_NE(action, nullptr);
  action->active_target_id = enemy->get_id();
  complete_authored_action(*world, *commander);

  ASSERT_GT(action->hit_target_count, 0U);
  EXPECT_FLOAT_EQ(stamina->stamina,
                  100.0F + (slash->light_stamina_cost *
                            CombatStateComponent::k_connected_blow_stamina_refund))
      << "a commander who keeps landing blows is winded after six of them";
  EXPECT_FLOAT_EQ(stamina->regen_delay_remaining, 0.5F)
      << "the refund must not restart or cancel the recovery pause";
}

TEST_F(CombatModeTest, ASwingAtTheAirGivesNothingBack) {
  using Game::Systems::CombatActions::CombatActionId;
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* stamina = commander->add_component<StaminaComponent>();
  stamina->max_stamina = 180.0F;
  stamina->stamina = 100.0F;

  ASSERT_NE(begin_commander_strike(commander, 0), nullptr);
  auto* action =
      start_authored_action_at(commander, CombatActionId::RpgSwordSlashLeft, 0.0F);
  ASSERT_NE(action, nullptr);
  complete_authored_action(*world, *commander);

  EXPECT_EQ(action->hit_target_count, 0U);
  EXPECT_FLOAT_EQ(stamina->stamina, 100.0F);
}

TEST_F(CombatModeTest, ALightCommanderSwingLeavesAShorterRecoveryPause) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  commander->get_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::CarthageSwordCommander;
  auto* stamina = commander->add_component<StaminaComponent>();
  stamina->max_stamina = 180.0F;
  stamina->stamina = 180.0F;

  auto const result = Game::Systems::CombatActions::CombatActionService::request_attack(
      *world, {.attacker_id = commander->get_id()});
  ASSERT_TRUE(result.accepted);
  EXPECT_FLOAT_EQ(stamina->stamina,
                  180.0F - CombatStateComponent::k_stamina_cost_commander_light_attack);
  EXPECT_FLOAT_EQ(stamina->regen_delay_remaining,
                  CombatStateComponent::k_light_attack_regen_delay_seconds)
      << "chained light swings never let the pool recover at all";

  stamina->spend(CombatStateComponent::k_stamina_cost_dodge);
  EXPECT_FLOAT_EQ(stamina->regen_delay_remaining,
                  StaminaComponent::k_regen_delay_seconds);
  stamina->spend(1.0F, CombatStateComponent::k_light_attack_regen_delay_seconds);
  EXPECT_FLOAT_EQ(stamina->regen_delay_remaining,
                  StaminaComponent::k_regen_delay_seconds)
      << "a cheap spend must not shorten a pause already running";
}

TEST_F(CombatModeTest, ACommandersBladeDentsTheEnemyHouseInFrontOfHim) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  commander->get_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::CarthageSwordCommander;
  auto* house = world->create_entity();
  house->add_component<TransformComponent>(0.0F, 0.0F, 3.2F);
  auto* house_unit = house->add_component<UnitComponent>(800, 800, 0.0F, 12.0F);
  house_unit->owner_id = 2;
  house_unit->spawn_type = Game::Units::SpawnType::Home;
  house->add_component<BuildingComponent>();

  ASSERT_NE(begin_commander_strike(commander, 0), nullptr);
  auto* action = start_authored_action_at(
      commander, Game::Systems::CombatActions::CombatActionId::RpgSwordThrust, 0.0F);
  ASSERT_NE(action, nullptr);
  complete_authored_action(*world, *commander);

  EXPECT_LT(house_unit->health, 800)
      << "a commander hacking at an enemy house a pace in front of him did no damage";
  EXPECT_EQ(action->hit_target_count, 1U);
}

TEST_F(CombatModeTest, CommanderRadialFinisherDamagesNearbyEnemies) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* primary = make_enemy_soldier(*world, 0.0F, 1.25F);
  auto* flank = make_enemy_soldier(*world, 1.15F, 1.25F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(primary, nullptr);
  ASSERT_NE(flank, nullptr);

  auto* combat_state = begin_commander_strike(commander, primary->get_id());
  ASSERT_NE(combat_state, nullptr);
  auto* action = start_authored_action_at(
      commander,
      Game::Systems::CombatActions::CombatActionId::CommanderSwordSpin,
      0.0F);
  ASSERT_NE(action, nullptr);
  action->active_target_id = primary->get_id();

  complete_authored_action(*world, *commander);

  EXPECT_LT(primary->get_component<UnitComponent>()->health, 100);
  EXPECT_LT(flank->get_component<UnitComponent>()->health, 100);
  EXPECT_GE(action->hit_target_count, 2U);
}

TEST_F(CombatModeTest, PoiseAndBallisticLaunchRecoverThroughStatusProcessing) {
  auto* enemy = make_enemy_soldier(*world, 0.0F, 0.0F);
  auto* poise = enemy->add_component<PoiseComponent>(80.0F);
  poise->current = 10.0F;
  poise->regeneration_delay = 0.1F;
  enemy->add_component<CombatLaunchComponent>(3.0F, 0.0F, 0.0F, 0.0F);

  (void)Game::Systems::Combat::process_combat_status_effects(world.get(), 0.1F);
  EXPECT_FLOAT_EQ(poise->current, 10.0F);
  EXPECT_GT(enemy->get_component<TransformComponent>()->position.y, 0.0F);

  for (int step = 0; step < 20; ++step) {
    (void)Game::Systems::Combat::process_combat_status_effects(world.get(), 0.1F);
  }
  EXPECT_GT(poise->current, 10.0F);
  EXPECT_EQ(enemy->get_component<CombatLaunchComponent>(), nullptr);
  EXPECT_FLOAT_EQ(enemy->get_component<TransformComponent>()->position.y, 0.0F);
}

TEST_F(CombatModeTest, SwordTraceRejectsTargetsBehindCommander) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* enemy = make_enemy_soldier(*world, 0.0F, -1.2F);
  ASSERT_NE(enemy, nullptr);

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft);
  ASSERT_NE(definition, nullptr);

  auto const contact = Game::Systems::CombatActions::find_weapon_trace_contact(
      *world, *commander, *definition, enemy->get_id());

  EXPECT_EQ(contact.target_id, 0U) << "local_forward=" << contact.local_forward
                                   << " local_right=" << contact.local_right;
}

TEST_F(CombatModeTest, SpearTraceUsesLongNarrowThrustShape) {
  auto* commander = make_fpv_spear_commander(*world, 0.0F, 0.0F);
  auto* forward_enemy = make_enemy_soldier(*world, 0.0F, 2.45F);
  auto* side_enemy = make_enemy_soldier(*world, 2.0F, 2.0F);
  ASSERT_NE(forward_enemy, nullptr);
  ASSERT_NE(side_enemy, nullptr);

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSpearThrust);
  ASSERT_NE(definition, nullptr);
  EXPECT_EQ(definition->weapon_family,
            Game::Systems::CombatActions::WeaponFamily::Spear);
  EXPECT_EQ(definition->attack_direction, AttackDirection::Thrust);
  EXPECT_FLOAT_EQ(definition->hit_shape.radius, 0.16F);

  auto const forward_contact = Game::Systems::CombatActions::find_weapon_trace_contact(
      *world, *commander, *definition, forward_enemy->get_id());
  EXPECT_EQ(forward_contact.target_id, forward_enemy->get_id());

  std::array<EntityID, 1> const ignored_forward{forward_enemy->get_id()};
  auto const side_contact = Game::Systems::CombatActions::find_weapon_trace_contact(
      *world, *commander, *definition, side_enemy->get_id(), ignored_forward);
  EXPECT_EQ(side_contact.target_id, 0U)
      << "local_forward=" << side_contact.local_forward
      << " local_right=" << side_contact.local_right;
}

TEST_F(CombatModeTest, ACommanderSwingsHisSwordForHisSwordsDamageNotHisBows) {
  // A commander who carries a bow keeps the unit in ranged mode. His sword
  // used to cut for the arrows' damage, at every body the swing touched.
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* attack = commander->get_component<AttackComponent>();
  attack->can_ranged = true;
  attack->damage = 80;
  attack->melee_damage = 30;
  attack->current_mode = AttackComponent::CombatMode::Ranged;
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.4F);
  enemy->get_component<UnitComponent>()->health = 1000;
  enemy->get_component<UnitComponent>()->max_health = 1000;

  auto const* slash = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft);
  ASSERT_NE(slash, nullptr);
  auto const strike = [&](std::uint8_t bodies_already_struck) {
    return Game::Systems::Combat::resolve_commander_action_hit(
        world.get(),
        {.contact = {.attacker_id = commander->get_id(),
                     .target_id = enemy->get_id(),
                     .action_id = slash->id,
                     .weapon_family = slash->weapon_family,
                     .attack_family = slash->attack_family,
                     .attack_direction = slash->attack_direction,
                     .contact_point = QVector3D(0.0F, 1.0F, 0.7F),
                     .distance = 1.4F,
                     .local_forward = 1.4F},
         .damage_profile = slash->damage,
         .bodies_already_struck = bodies_already_struck});
  };

  auto const first = strike(0U);
  ASSERT_TRUE(first.attempted);
  EXPECT_EQ(first.raw_damage, 30);
  auto const second = strike(1U);
  ASSERT_TRUE(second.attempted);
  EXPECT_LT(second.raw_damage, first.raw_damage / 2)
      << "the second body a swing touches took a full blow";
  EXPECT_GT(second.raw_damage, 0);
}

TEST_F(CombatModeTest, AnUnblockableHeavyGoesStraightThroughARaisedGuard) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* guard = commander->add_component<CommanderGuardComponent>();
  guard->active = true;
  auto* rpg = commander->add_component<RpgHealthComponent>();
  rpg->active = true;
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.4F);

  auto const* heavy = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RtsHeavyOverhead);
  ASSERT_NE(heavy, nullptr);
  ASSERT_TRUE(heavy->damage.unblockable);

  auto const result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = enemy->get_id(),
                   .target_id = commander->get_id(),
                   .action_id = heavy->id,
                   .weapon_family = heavy->weapon_family,
                   .attack_family = heavy->attack_family,
                   .attack_direction = heavy->attack_direction,
                   .contact_point = QVector3D(0.0F, 1.0F, 0.7F),
                   .distance = 1.4F,
                   .local_forward = 1.4F},
       .damage_profile = heavy->damage});

  ASSERT_TRUE(result.attempted);
  EXPECT_FALSE(result.damage.blocked())
      << "a red-telegraphed heavy has to beat a raised guard, or the tell means "
         "nothing";
  EXPECT_LT(commander->get_component<UnitComponent>()->health, 100);
}

TEST_F(CombatModeTest, ARollAwayFromAnUnblockableHeavyStillBeatsIt) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* rpg = commander->add_component<RpgHealthComponent>();
  rpg->active = true;

  rpg->dodge_grace_remaining = 0.10F;
  rpg->dodge_dir_x = 0.0F;
  rpg->dodge_dir_z = -1.0F;
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.4F);

  auto const* heavy = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RtsHeavyOverhead);
  ASSERT_NE(heavy, nullptr);

  auto const result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = enemy->get_id(),
                   .target_id = commander->get_id(),
                   .action_id = heavy->id,
                   .weapon_family = heavy->weapon_family,
                   .attack_family = heavy->attack_family,
                   .attack_direction = heavy->attack_direction,
                   .contact_point = QVector3D(0.0F, 1.0F, 0.7F),
                   .distance = 1.4F,
                   .local_forward = 1.4F},
       .damage_profile = heavy->damage});

  ASSERT_TRUE(result.attempted);
  EXPECT_TRUE(result.damage.dodged());
  EXPECT_EQ(commander->get_component<UnitComponent>()->health, 100)
      << "the answer to an unblockable is the dodge; i-frames must still work";
}

TEST_F(CombatModeTest, OnlyPartOfASquadVolleyIsAimedAtTheCommander) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* rpg = commander->add_component<RpgHealthComponent>();
  rpg->active = true;
  auto* archers = make_enemy_soldier(*world, 0.0F, 8.0F);
  auto* other_squad = make_enemy_soldier(*world, 3.0F, 8.0F);

  int const on_commander =
      Game::Systems::Combat::volley_damage_on_target(*archers, *commander, 26);
  EXPECT_LT(on_commander, 26)
      << "skeleton archers fire through the bow action, which used to land the "
         "whole squad's volley on one man";
  EXPECT_GT(on_commander, 0);
  EXPECT_EQ(Game::Systems::Combat::volley_damage_on_target(*archers, *other_squad, 26),
            26);
  EXPECT_EQ(Game::Systems::Combat::volley_damage_on_target(*commander, *archers, 26),
            26);
}

TEST_F(CombatModeTest, ARollThroughTheAttackerStillBeatsItsBlade) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* rpg = commander->add_component<RpgHealthComponent>();
  rpg->active = true;

  rpg->dodge_grace_remaining = 0.10F;
  rpg->dodge_dir_x = 0.0F;
  rpg->dodge_dir_z = 1.0F;
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.4F);

  auto const* heavy = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RtsHeavyOverhead);
  ASSERT_NE(heavy, nullptr);

  auto const result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = enemy->get_id(),
                   .target_id = commander->get_id(),
                   .action_id = heavy->id,
                   .weapon_family = heavy->weapon_family,
                   .attack_family = heavy->attack_family,
                   .attack_direction = heavy->attack_direction,
                   .contact_point = QVector3D(0.0F, 1.0F, 0.7F),
                   .distance = 1.4F,
                   .local_forward = 1.4F},
       .damage_profile = heavy->damage});

  ASSERT_TRUE(result.attempted);
  EXPECT_TRUE(result.damage.dodged())
      << "inside a crowd every roll is toward somebody; the i-frames have to hold "
         "whichever way the commander rolls";
  EXPECT_EQ(commander->get_component<UnitComponent>()->health, 100);
}

TEST_F(CombatModeTest, AnOrdinaryStrikeIsStillStoppedByTheGuard) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* guard = commander->add_component<CommanderGuardComponent>();
  guard->active = true;
  auto* rpg = commander->add_component<RpgHealthComponent>();
  rpg->active = true;
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.4F);

  auto const* light = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RtsSwordStrike);
  ASSERT_NE(light, nullptr);
  ASSERT_FALSE(light->damage.unblockable);

  auto const result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = enemy->get_id(),
                   .target_id = commander->get_id(),
                   .action_id = light->id,
                   .weapon_family = light->weapon_family,
                   .attack_family = light->attack_family,
                   .attack_direction = light->attack_direction,
                   .contact_point = QVector3D(0.0F, 1.0F, 0.7F),
                   .distance = 1.4F,
                   .local_forward = 1.4F},
       .damage_profile = light->damage});

  ASSERT_TRUE(result.attempted);
  EXPECT_TRUE(result.damage.blocked());
}

TEST_F(CombatModeTest, ContactSparksAreNeverStrandedAwayFromTheBodyTheyLandOn) {
  auto* commander = make_fpv_commander(*world, 40.0F, 40.0F);
  auto* rpg = commander->add_component<RpgHealthComponent>();
  rpg->active = true;
  auto* enemy = make_enemy_soldier(*world, 40.0F, 41.4F);

  auto const result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = enemy->get_id(),
                   .target_id = commander->get_id(),
                   .action_id =
                       Game::Systems::CombatActions::CombatActionId::RtsSwordStrike,
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Sword,
                   .attack_family = CombatAttackFamily::Sword,
                   .attack_direction = AttackDirection::LeftSlash,
                   .contact_point = QVector3D(0.0F, 0.0F, 0.0F),
                   .distance = 1.4F,
                   .local_forward = 1.4F},
       .damage_profile = {}});
  ASSERT_TRUE(result.attempted);

  auto const* presentation =
      commander->get_component<RpgContactPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  ASSERT_FALSE(presentation->entries.empty());

  auto const& entry = presentation->entries.back();
  float const dx = entry.x - 40.0F;
  float const dz = entry.z - 40.0F;
  EXPECT_LT(std::hypot(dx, dz), 4.0F)
      << "an unset contact point must snap to the body, not strand a spark at the "
         "world origin";
}

TEST_F(CombatModeTest, ContactSparksStayOnTheBodyNotTheRaisedBlade) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* rpg = commander->add_component<RpgHealthComponent>();
  rpg->active = true;
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.4F);

  auto const result = Game::Systems::Combat::resolve_commander_action_hit(
      world.get(),
      {.contact = {.attacker_id = enemy->get_id(),
                   .target_id = commander->get_id(),
                   .action_id =
                       Game::Systems::CombatActions::CombatActionId::RtsSwordStrike,
                   .weapon_family = Game::Systems::CombatActions::WeaponFamily::Sword,
                   .attack_family = CombatAttackFamily::Sword,
                   .attack_direction = AttackDirection::Overhead,

                   .contact_point = QVector3D(0.0F, 3.2F, 0.7F),
                   .distance = 1.4F,
                   .local_forward = 1.4F},
       .damage_profile = {}});
  ASSERT_TRUE(result.attempted);

  auto const* presentation =
      commander->get_component<RpgContactPresentationComponent>();
  ASSERT_NE(presentation, nullptr);
  ASSERT_FALSE(presentation->entries.empty());

  auto const* transform = commander->get_component<TransformComponent>();
  ASSERT_NE(transform, nullptr);
  auto const& entry = presentation->entries.back();
  EXPECT_LE(entry.y, transform->position.y + 1.55F)
      << "an overhead swing samples the blade high above the head; the spark has to "
         "land on the body it struck, not hang in the air";
  EXPECT_GE(entry.y, transform->position.y + 0.35F);
}

TEST_F(CombatModeTest, PlainDealDamageRoutesIntoTheRpgPool) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* rpg = commander->add_component<RpgHealthComponent>();
  rpg->active = true;
  auto* enemy = make_enemy_soldier(*world, 0.0F, 1.0F);

  Game::Systems::Combat::deal_damage(world.get(), commander, 20, enemy->get_id());

  EXPECT_LT(commander->get_component<UnitComponent>()->health, 100);
}

TEST_F(CombatModeTest, SpearFinisherIsAHeavierLongerLungeThanTheThrust) {
  auto const* finisher = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSpearFinisher);
  auto const* thrust = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RpgSpearThrust);
  ASSERT_NE(finisher, nullptr);
  ASSERT_NE(thrust, nullptr);

  EXPECT_EQ(finisher->weapon_family, Game::Systems::CombatActions::WeaponFamily::Spear);
  EXPECT_EQ(finisher->attack_direction, AttackDirection::Thrust);
  EXPECT_GT(finisher->damage.base_multiplier, thrust->damage.base_multiplier);
  EXPECT_GT(finisher->hit_shape.reach, thrust->hit_shape.reach);
  EXPECT_GT(finisher->duration_seconds, thrust->duration_seconds);
  EXPECT_EQ(finisher->max_targets, 4);
}

TEST_F(CombatModeTest, SpearFinisherComboStepSelectsTheSpearFinisher) {
  auto* commander = make_fpv_spear_commander(*world, 0.0F, 0.0F);
  auto* commander_data = commander->get_component<CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->combo_step = 2;
  commander_data->combo_window_remaining = 0.3F;
  auto* sweep = get_or_add_component<RpgCommanderActionComponent>(commander);
  sweep->combat_action_id = static_cast<std::uint8_t>(
      Game::Systems::CombatActions::CombatActionId::RpgSpearSweep);
  auto* enemy = make_enemy_soldier(*world, 0.0F, 2.0F);

  auto const result = Game::Systems::CombatActions::CombatActionService::request_attack(
      *world, {.attacker_id = commander->get_id(), .target_hint_id = enemy->get_id()});
  ASSERT_TRUE(result.accepted);

  auto const* action = commander->get_component<RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(static_cast<Game::Systems::CombatActions::CombatActionId>(
                action->combat_action_id),
            Game::Systems::CombatActions::CombatActionId::RpgSpearFinisher);
}

TEST_F(CombatModeTest, AHeavyThatMissesDoesNotMakeTheNextLightAttackHeavy) {
  auto* commander = make_fpv_commander(*world, 0.0F, 0.0F);
  auto* commander_data = commander->get_component<CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);

  auto const heavy = Game::Systems::CombatActions::CombatActionService::request_attack(
      *world,
      {.attacker_id = commander->get_id(),
       .intent_type = Engine::Core::CommanderCombatIntentType::Heavy});
  ASSERT_TRUE(heavy.accepted);
  EXPECT_TRUE(commander_data->power_strike_active);

  auto* action = commander->get_component<RpgCommanderActionComponent>();
  auto* combat_state = commander->get_component<CombatStateComponent>();
  ASSERT_NE(action, nullptr);
  ASSERT_NE(combat_state, nullptr);
  action->action_running = false;
  action->action_completed = true;
  combat_state->animation_state = CombatAnimationState::Idle;

  auto const light = Game::Systems::CombatActions::CombatActionService::request_attack(
      *world,
      {.attacker_id = commander->get_id(),
       .intent_type = Engine::Core::CommanderCombatIntentType::Light});
  ASSERT_TRUE(light.accepted);
  EXPECT_FALSE(commander_data->power_strike_active);
}

} // namespace Tests::CombatMode
