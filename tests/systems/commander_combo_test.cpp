#include <algorithm>
#include <gtest/gtest.h>

#include "game/core/commander_flight.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_events.h"
#include "game/systems/combat_actions/combat_action_service.h"
#include "game/systems/combat_actions/commander_combo.h"
#include "game/systems/combat_system/action_contact_damage.h"
#include "game/systems/combat_system/authored_action_reaction.h"
#include "game/systems/combat_system/combat_action_processor.h"
#include "game/systems/combat_system/combat_hit_resolver.h"
#include "game/systems/combat_system/combat_status_effect_processor.h"
#include "game/systems/combat_system/damage_application.h"
#include "game/systems/combat_system/rts_commander_attack.h"
#include "game/systems/owner_registry.h"
#include "game/systems/rpg_combat_system/rpg_engagement_system.h"
#include "game/units/commander_catalog.h"

namespace {

using namespace Engine::Core;
namespace Actions = Game::Systems::CombatActions;
namespace Combat = Game::Systems::Combat;
using Id = Actions::CombatActionId;
using Intent = CommanderCombatIntentType;
using Weapon = Actions::WeaponFamily;
using Type = Game::Units::SpawnType;
using Action = RpgCommanderActionComponent;

class CommanderComboTest : public ::testing::Test {
protected:
  World world;

  void SetUp() override {
    auto& owners = Game::Systems::OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player);
    owners.register_owner_with_id(2, Game::Systems::OwnerType::AI);
    owners.set_owner_team(1, 1);
    owners.set_owner_team(2, 2);
  }

  void TearDown() override { Game::Systems::OwnerRegistry::instance().clear(); }

  auto fighter(int owner, float x, float z, Type type = Type::Archer) -> Entity* {
    auto* entity = world.create_entity();
    entity->add_component<TransformComponent>(x, 0.0F, z)->rotation.y =
        owner == 1 ? 180.0F : 0.0F;
    auto* unit = entity->add_component<UnitComponent>(3600, 3600, 1.0F, 12.0F);
    unit->spawn_type = type;
    unit->owner_id = owner;
    unit->render_individuals_per_unit_override = 1;
    return entity;
  }

  auto hero(int owner, float z, Type type = Type::CarthageSwordCommander) -> Entity* {
    auto* entity = fighter(owner, 0.0F, z, type);
    auto* attack = entity->add_component<AttackComponent>(2.0F, 70, 1.4F);
    attack->current_mode = AttackComponent::CombatMode::Melee;
    attack->melee_range = 2.0F;
    entity->add_component<CommanderComponent>()->fpv_controlled = owner == 1;
    if (owner == 1) {
      entity->add_component<RpgHealthComponent>()->active = true;
    }
    entity->add_component<CombatStateComponent>();
    return entity;
  }

  void finish(Entity& actor) {
    auto* action = actor.get_component<Action>();
    ASSERT_NE(action, nullptr);
    auto* state = actor.get_component<CombatStateComponent>();
    for (int tick = 0; action->action_running && tick < 160; ++tick) {
      Combat::process_authored_combat_action(&world, actor, 1.0F / 60.0F);
    }
    EXPECT_FALSE(action->action_running);
    state->animation_state = CombatAnimationState::Idle;
  }

  static auto hp(Entity* entity) -> int {
    return entity->get_component<UnitComponent>()->health;
  }
};

TEST_F(CommanderComboTest, StaggerExpiresOncePerWorldTickRegardlessOfViewers) {
  auto* soldier = fighter(2, 0.0F, 0.0F);
  auto* first = hero(1, 1.0F, Type::RomanVeteranConsul);
  (void)hero(1, 3.0F, Type::RomanVeteranConsul);
  Game::Systems::RpgEngagementSystem engagements;
  for (auto* subject : {soldier, first}) {
    Combat::add_or_extend_stagger(subject, 0.5F, StaggerTier::HeavyStagger);
    auto* effect = subject->get_component<HitFeedbackComponent>();
    ASSERT_NE(effect, nullptr);
    EXPECT_TRUE(effect->is_reacting);
    effect->reaction_time = 0.08F;
  }
  for (int tick = 1; tick <= 4; ++tick) {
    (void)Combat::process_combat_status_effects(&world, 0.125F);
    engagements.update(&world, 0.125F);
    for (auto* subject : {soldier, first}) {
      auto const* stagger = subject->get_component<StaggerComponent>();
      if (tick == 4) {
        EXPECT_EQ(stagger, nullptr);
      } else {
        ASSERT_NE(stagger, nullptr);
        EXPECT_FLOAT_EQ(stagger->remaining, 0.5F - tick * 0.125F);
      }
      EXPECT_FLOAT_EQ(subject->get_component<HitFeedbackComponent>()->reaction_time,
                      0.08F);
    }
  }
}

TEST_F(CommanderComboTest, ABlowDuringWindUpSpendsPoiseOnlyOnce) {
  auto* player = hero(1, 1.0F, Type::RomanVeteranConsul);
  auto* rival = hero(2, 0.0F);
  auto* poise = player->add_component<PoiseComponent>(200.0F);
  auto const* slash = Actions::find_combat_action_definition(Id::RpgSwordSlashLeft);
  ASSERT_NE(slash, nullptr);

  // The opening costs 4 x 30 poise. Applying the reaction must not deduct
  // a second cost, either on a trade or after poise refills on a break.
  for (int i = 0; i < 2; ++i) {
    // The blow that checks him lets his weapon down. He gathers another each time.
    player->get_component<CombatStateComponent>()->animation_state =
        CombatAnimationState::WindUp;
    player->remove_component<StaggerComponent>();
    auto const hit = Combat::resolve_commander_action_hit(
        &world,
        {.contact = {.attacker_id = rival->get_id(),
                     .target_id = player->get_id(),
                     .action_id = slash->id,
                     .weapon_family = Weapon::Sword},
         .damage_profile = {.posture_damage = 30.0F},
         .explicit_raw_damage = 10});
    ASSERT_TRUE(hit.applied());
    EXPECT_EQ(hit.damage.poise_broken, i == 1);
    Combat::apply_authored_action_reaction(world, *rival, *player, *slash, hit);
    EXPECT_FLOAT_EQ(poise->current, i == 0 ? 80.0F : 100.0F);
    auto const* stagger = player->get_component<StaggerComponent>();
    ASSERT_NE(stagger, nullptr) << "a rival's own blow always checks him";
    EXPECT_EQ(stagger->off_balance(), i == 1);
  }
}

TEST_F(CommanderComboTest, ArmyArcherRespondsToRangeAndTargetMovement) {
  auto* archer = hero(2, 0.0F, Type::RomanFieldCommander);
  auto* target = hero(1, 8.0F);
  auto* defender = target->get_component<CommanderComponent>();
  auto* attack = archer->get_component<AttackComponent>();
  attack->can_ranged = true;
  attack->current_mode = AttackComponent::CombatMode::Ranged;
  auto const draw = [&]() {
    Combat::begin_rts_bow_action(world, archer, target, 37, 1.3F);
    auto* action = archer->get_component<Action>();
    EXPECT_TRUE(action->action_running);
    EXPECT_EQ(action->active_target_id, target->get_id());
    return static_cast<Id>(action->combat_action_id);
  };
  EXPECT_EQ(draw(), Id::CommanderBowPowerShot);
  defender->fpv_motion_requested = true;
  EXPECT_EQ(draw(), Id::RpgBowShot);
  target->get_component<TransformComponent>()->position.z = 2.8F;
  EXPECT_EQ(draw(), Id::CommanderBowEvasiveShot);
}

TEST_F(CommanderComboTest, SignatureSweepsOnceAndRespectsDodgeAndAlliances) {
  auto* attacker = hero(2, 0.0F);
  auto* primary = fighter(1, 0.0F, 1.1F);
  auto* flank = fighter(1, 1.25F, 0.0F);
  auto* ally = fighter(2, -0.75F, 0.2F);
  auto* player = hero(1, -1.0F, Type::RomanVeteranConsul);
  player->get_component<RpgHealthComponent>()->dodge_grace_remaining = 0.5F;
  auto* leader = attacker->get_component<CommanderComponent>();
  leader->signature_move =
      static_cast<std::uint8_t>(Game::Units::CommanderSignatureMove::EncirclingCut);
  leader->signature_max_targets = 3;
  leader->signature_stagger_seconds = 0.3F;
  leader->signature_cooldown = 7.0F;
  Combat::begin_rts_melee_action(world, attacker, primary, 70);
  auto* action = attacker->get_component<Action>();
  ASSERT_NE(action, nullptr);
  ASSERT_EQ(static_cast<Id>(action->combat_action_id), Id::RtsCommanderCut);
  EXPECT_FLOAT_EQ(leader->signature_cooldown_remaining, 7.0F);
  finish(*attacker);
  EXPECT_EQ(action->hit_target_count, 1U);
  EXPECT_EQ(action->last_hit_target_id, primary->get_id());
  EXPECT_LT(hp(primary), hp(flank));
  EXPECT_LT(hp(flank), 3600);
  EXPECT_EQ(hp(ally), 3600);
  EXPECT_EQ(hp(player), 3600);
  EXPECT_FALSE(player->has_component<StaggerComponent>());
  EXPECT_EQ(
      player->get_component<RpgHealthComponent>()->taken(RpgContactOutcome::Dodge), 1U);
  Combat::begin_rts_melee_action(world, attacker, primary, 70);
  EXPECT_NE(static_cast<Id>(action->combat_action_id), Id::RtsCommanderCut);
}

TEST_F(CommanderComboTest, GroundRouteIsPaidForByHitsAndEndsAfterTheFinisher) {
  auto* player = hero(1, 1.0F);
  auto* enemy = fighter(2, 0.0F, 0.0F);
  auto* commander = player->get_component<CommanderComponent>();
  auto const press = [&](Intent intent) {
    return Actions::CombatActionService::request_attack(
        world,
        {.attacker_id = player->get_id(),
         .target_hint_id = enemy->get_id(),
         .intent_type = intent});
  };
  int step = 0;
  for (auto id : {Id::RpgSwordSlashLeft,
                  Id::RpgSwordSlashRight,
                  Id::CommanderSwordSpin,
                  Id::RpgSwordFinisher}) {
    auto const result = press(Intent::Light);
    ASSERT_EQ(result.action_id, id);
    ASSERT_EQ(commander->combo_step, step);
    EXPECT_FALSE(commander->has_combo_contact());
    int const before = hp(enemy);
    finish(*player);
    EXPECT_LT(hp(enemy), before);
    EXPECT_EQ(Actions::confirmed_hits(*commander), ++step);
  }
  EXPECT_EQ(Actions::combo_source(*commander, player->get_component<Action>()),
            nullptr);
  ASSERT_EQ(press(Intent::Light).action_id, Id::RpgSwordSlashLeft);
  EXPECT_EQ(commander->combo_step, 0);
  enemy->get_component<TransformComponent>()->position.z = -20.0F;
  finish(*player);
  EXPECT_FALSE(commander->has_combo_contact());
  EXPECT_EQ(press(Intent::Light).action_id, Id::RpgSwordSlashLeft);
  EXPECT_EQ(commander->combo_step, 0);
}

TEST_F(CommanderComboTest, ABlowCatchesInTheBodyAndStillEndsOnTime) {
  constexpr float k_tick = 1.0F / 60.0F;
  struct Swing {
    int held{0};
    int recovered_at{0};
    int ended_at{0};
  };
  auto const swing = [&](Entity& striker, EntityID target) {
    auto const blow =
        Actions::CombatActionService::request_attack(world,
                                                     {.attacker_id = striker.get_id(),
                                                      .target_hint_id = target,
                                                      .intent_type = Intent::Light});
    auto const* action = striker.get_component<Action>();
    auto const& definition = *Actions::find_combat_action_definition(blow.action_id);
    float const recovery = Actions::action_timing(definition).recovery;
    Swing seen;
    for (int tick = 1; action->action_running && tick < 160; ++tick) {
      float const before = action->normalized_action_time;
      Combat::process_authored_combat_action(&world, striker, k_tick);
      float const moved =
          (action->normalized_action_time - before) * action->action_duration / k_tick;
      EXPECT_GT(moved, 0.0F) << "the blade never backs out of the cut";
      if (action->normalized_action_time < recovery) {
        seen.held += moved < 0.25F ? 1 : 0;
        seen.recovered_at = tick + 1;
      }
      seen.ended_at = tick;
    }
    return seen;
  };
  auto const* enemy = fighter(2, 0.0F, 0.0F);
  auto const landed = swing(*hero(1, 1.0F), enemy->get_id());
  auto const missed = swing(*hero(1, -20.0F), 0U);
  EXPECT_GE(landed.held, 2) << "a blow that lands has to be felt";
  EXPECT_EQ(missed.held, 0);
  EXPECT_EQ(landed.recovered_at, missed.recovered_at)
      << "the next press opens at the same moment, hit or miss";
  EXPECT_EQ(landed.ended_at, missed.ended_at);
}

TEST_F(CommanderComboTest, EarnedSweepCutsThroughTheRanksAndRefundsOnlyOnce) {
  auto* player = hero(1, 1.0F, Type::RomanVeteranConsul);
  auto* stamina = player->add_component<StaminaComponent>();
  auto* front = fighter(2, 0.0F, 0.0F);
  auto* side = fighter(2, -1.0F, 1.0F);
  auto* rear = fighter(2, 0.0F, 2.0F);
  auto press = [&](Intent intent) {
    return Actions::CombatActionService::request_attack(
               world,
               {.attacker_id = player->get_id(),
                .target_hint_id = front->get_id(),
                .intent_type = intent})
        .action_id;
  };
  ASSERT_EQ(press(Intent::Special), Id::CommanderSwordSpin);
  finish(*player);
  int const unlinked = 3600 - hp(rear);
  ASSERT_GT(unlinked, 0);
  player->get_component<CommanderComponent>()->break_combo();
  ASSERT_EQ(press(Intent::Light), Id::RpgSwordSlashLeft);
  finish(*player);
  int const before = hp(rear);
  int const side_before = hp(side);
  float const breath = stamina->stamina;
  ASSERT_EQ(press(Intent::Special), Id::CommanderSwordSpin);
  finish(*player);
  EXPECT_GT(before - hp(rear), unlinked * 1.5F);
  EXPECT_LT(hp(side), side_before);
  EXPECT_NEAR(breath - stamina->stamina, 12.0F * 0.75F, 0.01F);
  float const before_finish = stamina->stamina;
  ASSERT_EQ(press(Intent::Heavy), Id::RpgSwordFinisher);
  finish(*player);
  EXPECT_NEAR(before_finish - stamina->stamina, 22.0F * 0.55F, 0.01F);
}

TEST_F(CommanderComboTest, SwordAndSpearUseTheirOwnLauncherAndDiveBranches) {
  for (auto weapon : {Weapon::Sword, Weapon::Spear}) {
    bool const sword = weapon == Weapon::Sword;
    CommanderComponent commander;
    Action action;
    auto link = [&](Intent intent, Id expected, int step) {
      auto const blow =
          Actions::plan_commander_blow(commander, &action, weapon, intent);
      ASSERT_EQ(blow.id, expected);
      EXPECT_EQ(blow.step, step);
      Actions::commit_commander_blow(
          commander, blow, *Actions::find_combat_action_definition(blow.id));
      action.combat_action_id = static_cast<std::uint8_t>(blow.id);
      commander.combo_window_remaining = 0.60F;
    };
    link(Intent::Light, sword ? Id::RpgSwordSlashLeft : Id::RpgSpearThrust, 0);
    if (!sword) {
      link(Intent::Light, Id::CommanderSpearStepThrust, 1);
    }
    link(Intent::Heavy,
         sword ? Id::CommanderSwordLauncher : Id::CommanderSpearLauncher,
         sword ? 1 : 2);
    commander.jump_active = true;
    link(Intent::Jump,
         sword ? Id::CommanderSwordAirLight : Id::CommanderSpearAirThrust,
         sword ? 2 : 3);
    link(Intent::Heavy, sword ? Id::CommanderSwordDive : Id::CommanderSpearDive, 3);
    EXPECT_TRUE(commander.dive_attack_active);
    EXPECT_EQ(Actions::combo_source(commander, &action), nullptr);
  }
}

TEST_F(CommanderComboTest,
       RivalUsesTheFullWeaponTraceAgainstADirectlyControlledFighter) {
  auto* rival = hero(2, 0.0F);
  auto* player = hero(1, 1.0F, Type::RomanVeteranConsul);
  auto* enemy = rival->get_component<CommanderComponent>();
  Combat::begin_rts_melee_action(world, rival, player, 70);
  auto* action = rival->get_component<Action>();
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(static_cast<Id>(action->combat_action_id), Id::RpgSwordSlashLeft);
  finish(*rival);
  EXPECT_EQ(action->hit_target_count, 1U);
  EXPECT_TRUE(enemy->has_combo_contact());
  EXPECT_LT(hp(player), 3600);
  EXPECT_GT(hp(player), 3300);
  Combat::begin_rts_melee_action(world, rival, player, 70);
  EXPECT_EQ(static_cast<Id>(action->combat_action_id), Id::CommanderSwordLauncher);
  EXPECT_EQ(enemy->combo_step, 1);
  int const before = hp(player);
  player->get_component<RpgHealthComponent>()->dodge_grace_remaining = 0.5F;
  finish(*rival);
  EXPECT_EQ(hp(player), before);
  EXPECT_FALSE(enemy->has_combo_contact());
  EXPECT_FALSE(player->has_component<CombatLaunchComponent>());
  EXPECT_FALSE(player->get_component<CommanderComponent>()->jump_active);
  Combat::begin_rts_melee_action(world, rival, player, 70);
  EXPECT_FALSE(enemy->jump_active);
  EXPECT_EQ(enemy->combo_step, 0);
}

TEST_F(CommanderComboTest, CleanLauncherUsesOneFlightForEitherCommander) {
  for (bool player_attacks : {true, false}) {
    SCOPED_TRACE(player_attacks);
    auto* player = hero(1, 1.0F, Type::RomanVeteranConsul);
    auto* rival = hero(2, 0.0F);
    auto* attacker = player_attacks ? player : rival;
    auto* victim = player_attacks ? rival : player;
    auto* launched = victim->get_component<CommanderComponent>();
    auto swing = [&](Intent intent, Id expected) {
      if (player_attacks) {
        auto const attack = Actions::CombatActionService::request_attack(
            world,
            {.attacker_id = attacker->get_id(),
             .target_hint_id = victim->get_id(),
             .intent_type = intent});
        ASSERT_EQ(attack.action_id, expected);
      } else {
        Combat::begin_rts_melee_action(world, attacker, victim, 70);
      }
      auto* action = attacker->get_component<Action>();
      ASSERT_NE(action, nullptr);
      ASSERT_EQ(static_cast<Id>(action->combat_action_id), expected);
      finish(*attacker);
      ASSERT_EQ(action->hit_target_count, 1U);
    };
    swing(Intent::Light, Id::RpgSwordSlashLeft);
    EXPECT_FALSE(launched->jump_active);
    swing(Intent::Heavy, Id::CommanderSwordLauncher);
    ASSERT_TRUE(launched->jump_active);
    EXPECT_FALSE(victim->has_component<CombatLaunchComponent>());
    auto* stagger = victim->get_component<StaggerComponent>();
    ASSERT_NE(stagger, nullptr);
    EXPECT_EQ(stagger->tier, StaggerTier::Knockback);
    EXPECT_FLOAT_EQ(stagger->remaining, 0.65F);
    float apex = 0.0F;
    for (int tick = 0; launched->jump_active && tick < 60; ++tick) {
      launched->jump_height_offset = Game::Commander::advance_flight(
          *launched, launched->jump_height_offset, 1.0F / 60.0F);
      apex = std::max(apex, launched->jump_height_offset);
      auto const& transform = *victim->get_component<TransformComponent>();
      EXPECT_FLOAT_EQ(Game::Commander::feet_height(launched, transform),
                      launched->jump_height_offset);
    }
    EXPECT_GT(apex, 0.5F);
    EXPECT_LE(apex, k_commander_jump_height);
    EXPECT_FALSE(launched->jump_active);
    EXPECT_FLOAT_EQ(launched->jump_height_offset, 0.0F);
    if (!player_attacks) {
      swing(Intent::Jump, Id::CommanderSwordAirLight);
      EXPECT_TRUE(attacker->get_component<CommanderComponent>()->jump_active);
      swing(Intent::Heavy, Id::CommanderSwordDive);
      EXPECT_TRUE(attacker->get_component<CommanderComponent>()->dive_attack_active);
    }
    world.destroy_entity(player->get_id());
    world.destroy_entity(rival->get_id());
  }
}

TEST_F(CommanderComboTest,
       ArmyCommanderSweepsAPressAndCarriesTheEarnedRankIntoTheTrail) {
  auto* hero_ai = hero(2, 0.0F);
  auto* front = fighter(1, 0.0F, 1.0F);
  auto* side = fighter(1, -1.0F, 0.1F);
  auto* rear = fighter(1, 0.0F, -1.0F);
  auto* ally = fighter(2, 0.4F, 0.4F);
  auto* far = fighter(1, 0.0F, 5.0F);
  auto* commander = hero_ai->get_component<CommanderComponent>();
  Combat::begin_rts_melee_action(world, hero_ai, front, 70);
  finish(*hero_ai);
  ASSERT_TRUE(commander->has_combo_contact());
  Combat::begin_rts_melee_action(world, hero_ai, front, 70);
  auto* action = hero_ai->get_component<Action>();
  ASSERT_EQ(static_cast<Id>(action->combat_action_id), Id::CommanderSwordSpin);
  EXPECT_EQ(commander->combo_step, 1);
  finish(*hero_ai);
  EXPECT_EQ(action->hit_target_count, 3U);
  EXPECT_LT(hp(side), 3600);
  EXPECT_LT(hp(rear), 3600);
  EXPECT_EQ(hp(ally), 3600);
  EXPECT_EQ(hp(far), 3600);
  EXPECT_EQ(Actions::confirmed_hits(*commander), 2);
  auto* fx = hero_ai->get_component<CommanderSignaturePresentationComponent>();
  ASSERT_NE(fx, nullptr);
  auto const sweep = [&] {
    return std::ranges::find(fx->entries,
                             CommanderSignatureForm::Sweep,
                             &CommanderSignaturePresentationComponent::Entry::form);
  };
  ASSERT_NE(sweep(), fx->entries.end());
  float const as_it_landed = sweep()->intensity;
  Combat::begin_rts_melee_action(world, hero_ai, front, 70);
  EXPECT_EQ(static_cast<Id>(action->combat_action_id), Id::RpgSwordFinisher);
  EXPECT_EQ(commander->combo_step, 2);
  EXPECT_FLOAT_EQ(sweep()->intensity, as_it_landed)
      << "a new link must not recolour the burst of the one before it";
}

TEST_F(CommanderComboTest, ADefendedContactCannotDetonateOrEarnTheNextStep) {
  auto* rival = hero(2, 0.0F);
  auto* player = hero(1, 1.0F, Type::RomanVeteranConsul);
  auto* nearby = fighter(1, -0.5F, 1.0F);
  auto* shield = player->add_component<CommanderGuardComponent>();
  auto* enemy = rival->get_component<CommanderComponent>();
  auto* action = rival->add_component<Action>();
  auto const* sweep = Actions::find_combat_action_definition(Id::CommanderSwordSpin);
  for (auto outcome : {RpgContactOutcome::Block,
                       RpgContactOutcome::PerfectGuard,
                       RpgContactOutcome::Dodge}) {
    SCOPED_TRACE(static_cast<int>(outcome));
    rival->remove_component<StaggerComponent>();
    shield->active = true;
    shield->perfect_guard_remaining =
        outcome == RpgContactOutcome::PerfectGuard ? 0.12F : 0.0F;
    player->get_component<RpgHealthComponent>()->dodge_grace_remaining =
        outcome == RpgContactOutcome::Dodge ? 0.2F : 0.0F;
    action->combat_action_id = static_cast<std::uint8_t>(sweep->id);
    action->active_target_id = player->get_id();
    Actions::reset_combat_action_event_runtime(*action);
    Actions::commit_commander_blow(*enemy, {.id = sweep->id, .step = 2}, *sweep);
    Combat::land_weapon_contact(world,
                                *rival,
                                *action,
                                *sweep,
                                {.attacker_id = rival->get_id(),
                                 .target_id = player->get_id(),
                                 .contact_point = {0.0F, 1.05F, 0.75F},
                                 .distance = 1.0F,
                                 .contact_speed = 9.0F});
    EXPECT_EQ(hp(nearby), 3600);
    EXPECT_EQ(action->hit_target_count, 1U);
    EXPECT_FALSE(enemy->has_combo_contact());
    EXPECT_EQ(Actions::combo_source(*enemy, action), nullptr);
    EXPECT_FALSE(player->has_component<CombatLaunchComponent>());
    if (outcome == RpgContactOutcome::PerfectGuard) {
      Combat::process_authored_combat_action(&world, *rival, 0.016F);
      EXPECT_FALSE(action->action_running);
      EXPECT_EQ(enemy->combo_step, 0);
      EXPECT_EQ(player->get_component<CommanderComponent>()->riposte_target_id,
                rival->get_id());
    }
  }
}

} // namespace
