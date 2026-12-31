#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <numbers>
#include <vector>

#include "core/component.h"
#include "core/world.h"
#include "formation/army_formation_planner.h"
#include "formation/army_formation_registry.h"
#include "systems/arrow_projectile.h"
#include "systems/combat_actions/combat_action_definition.h"
#include "systems/combat_system/attack_processor.h"
#include "systems/combat_system/combat_action_processor.h"
#include "systems/combat_system/combat_state_processor.h"
#include "systems/combat_system/combat_types.h"
#include "systems/combat_system/combat_utils.h"
#include "systems/combat_system/damage_processor.h"
#include "systems/movement/movement_pipeline.h"
#include "systems/projectile_system.h"
#include "tests/systems/combat_mode/fixture.h"
#include "units/spawn_type.h"
#include "units/troop_config.h"

namespace Tests::CombatMode {

using namespace Engine::Core;
using namespace Game::Systems;

TEST_F(CombatModeTest, RtsMeleeDamageComesFromVisibleActionContact) {
  auto* attacker = world->create_entity();
  auto* attacker_transform =
      attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  attacker_transform->rotation.y = 90.0F;
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->melee_range = 2.0F;
  attack->damage = 10;
  attack->melee_damage = 10;
  attack->melee_cooldown = 1.0F;
  attack->time_since_last = 1.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  use_single_body_combat_geometry({attacker, enemy});

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = false;

  Game::Systems::Combat::process_attacks(
      world.get(),
      Game::Systems::Combat::build_combat_query_context(world.get()),
      0.016F);
  auto* action = attacker->get_component<RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  EXPECT_TRUE(action->action_running);
  EXPECT_EQ(enemy_unit->health, 100);
  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.39F);
  EXPECT_EQ(enemy_unit->health, 100);
  EXPECT_EQ(attacker_unit->combat_xp, 0);
  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.02F);
  EXPECT_LT(enemy_unit->health, 100);
  EXPECT_EQ(attacker_unit->combat_xp, 100 - enemy_unit->health);
  EXPECT_EQ(action->last_hit_target_id, enemy->get_id());
}

TEST_F(CombatModeTest, SiegeEnginesDealDamageOnlyThroughWhatTheyLoose) {
  for (auto const siege_type :
       {Game::Units::SpawnType::Catapult, Game::Units::SpawnType::Ballista}) {
    auto* siege = world->create_entity();
    siege->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
    auto* siege_unit = siege->add_component<UnitComponent>(150, 150, 0.0F, 40.0F);
    siege_unit->owner_id = 1;
    siege_unit->spawn_type = siege_type;
    auto* attack = siege->add_component<AttackComponent>();
    attack->can_melee = false;
    attack->can_ranged = true;
    attack->preferred_mode = AttackComponent::CombatMode::Ranged;
    attack->current_mode = AttackComponent::CombatMode::Ranged;
    attack->range = 40.0F;
    attack->damage = 60;
    attack->cooldown = 1.0F;
    attack->time_since_last = 5.0F;

    auto* enemy = world->create_entity();
    enemy->add_component<TransformComponent>(12.0F, 0.0F, 0.0F);
    auto* enemy_unit = enemy->add_component<UnitComponent>(500, 500, 1.0F, 12.0F);
    enemy_unit->owner_id = 2;
    enemy_unit->spawn_type = Game::Units::SpawnType::Swordsman;
    use_single_body_combat_geometry({siege, enemy});

    auto* attack_target = siege->add_component<AttackTargetComponent>();
    attack_target->target_id = enemy->get_id();
    attack_target->should_chase = false;

    for (int tick = 0; tick < 5; ++tick) {
      Game::Systems::Combat::process_attacks(
          world.get(),
          Game::Systems::Combat::build_combat_query_context(world.get()),
          0.1F);
    }
    EXPECT_EQ(enemy_unit->health, 500)
        << "a siege engine's stone or bolt deals its damage where it lands, never on "
           "the attack tick";
  }
}

TEST_F(CombatModeTest, InfantryMeleeQuicklyDestroysExposedSiegeEngines) {
  for (auto const siege_type :
       {Game::Units::SpawnType::Catapult, Game::Units::SpawnType::Ballista}) {
    auto* attacker = world->create_entity();
    auto* attacker_transform =
        attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
    attacker_transform->rotation.y = 90.0F;
    auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
    attacker_unit->owner_id = 1;
    attacker_unit->spawn_type = Game::Units::SpawnType::Swordsman;
    auto* attack = attacker->add_component<AttackComponent>();
    attack->can_melee = true;
    attack->can_ranged = false;
    attack->preferred_mode = AttackComponent::CombatMode::Melee;
    attack->current_mode = AttackComponent::CombatMode::Melee;
    attack->melee_range = 2.0F;
    attack->damage = 18;
    attack->melee_damage = 18;
    attack->melee_cooldown = 1.0F;
    attack->time_since_last = 1.0F;

    auto* siege = world->create_entity();
    siege->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
    auto* siege_unit = siege->add_component<UnitComponent>(150, 150, 0.0F, 20.0F);
    siege_unit->owner_id = 2;
    siege_unit->spawn_type = siege_type;
    use_single_body_combat_geometry({attacker, siege});

    auto* attack_target = attacker->add_component<AttackTargetComponent>();
    attack_target->target_id = siege->get_id();
    attack_target->should_chase = false;

    Game::Systems::Combat::process_attacks(
        world.get(),
        Game::Systems::Combat::build_combat_query_context(world.get()),
        0.016F);
    auto* action = attacker->get_component<RpgCommanderActionComponent>();
    ASSERT_NE(action, nullptr);
    EXPECT_EQ(action->requested_damage, 54);

    Game::Systems::Combat::process_authored_combat_action(
        world.get(), *attacker, 0.42F);
    EXPECT_EQ(siege_unit->health, 96);
  }
}

TEST_F(CombatModeTest, DeferredMeleeStrikeCancelsWhenAttackerFacesAway) {
  auto* attacker = world->create_entity();
  auto* attacker_transform =
      attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  attacker_transform->rotation.y = -90.0F;
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->melee_range = 2.0F;
  attack->melee_damage = 10;
  attack->melee_cooldown = 1.0F;
  attack->time_since_last = 1.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  use_single_body_combat_geometry({attacker, enemy});
  auto* target = attacker->add_component<AttackTargetComponent>();
  target->target_id = enemy->get_id();
  target->should_chase = false;

  Game::Systems::Combat::process_attacks(
      world.get(),
      Game::Systems::Combat::build_combat_query_context(world.get()),
      0.016F);
  auto* action = attacker->get_component<RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  attacker_transform->rotation.y = -90.0F;
  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.45F);

  EXPECT_TRUE(action->action_completed);
  EXPECT_EQ(enemy_unit->health, 100);
}

TEST_F(CombatModeTest, DeferredMeleeStrikeCancelsWhenTargetDies) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->melee_range = 2.0F;
  attack->damage = 10;
  attack->melee_damage = 10;
  attack->melee_cooldown = 1.0F;
  attack->time_since_last = 1.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  use_single_body_combat_geometry({attacker, enemy});

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = false;

  Game::Systems::Combat::process_attacks(
      world.get(),
      Game::Systems::Combat::build_combat_query_context(world.get()),
      0.016F);
  auto* action = attacker->get_component<RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);

  enemy_unit->health = 0;
  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.45F);
  EXPECT_TRUE(action->action_completed);
}

TEST_F(CombatModeTest, RtsMeleeActionInterruptionPreventsContactDamage) {
  auto* attacker = world->create_entity();
  auto* transform = attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  transform->rotation.y = 90.0F;
  auto* unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  unit->owner_id = 1;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_ranged = false;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->time_since_last = 2.0F;
  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  use_single_body_combat_geometry({attacker, enemy});
  auto* target = attacker->add_component<AttackTargetComponent>();
  target->target_id = enemy->get_id();

  Game::Systems::Combat::process_attacks(
      world.get(),
      Game::Systems::Combat::build_combat_query_context(world.get()),
      0.016F);
  auto* action = attacker->get_component<RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  attacker->add_component<StaggerComponent>(0.5F);
  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.5F);

  EXPECT_TRUE(action->action_completed);
  EXPECT_EQ(enemy_unit->health, 100);
}

TEST_F(CombatModeTest, RtsSpearMeleeUsesAuthoredContactAction) {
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
  attack->melee_range = 2.0F;
  attack->damage = 10;
  attack->melee_damage = 10;
  attack->melee_cooldown = 1.25F;
  attack->time_since_last = 1.25F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  use_single_body_combat_geometry({attacker, enemy});

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = false;

  Game::Systems::Combat::process_attacks(
      world.get(),
      Game::Systems::Combat::build_combat_query_context(world.get()),
      0.016F);

  auto* action = attacker->get_component<RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->combat_action_id,
            static_cast<std::uint8_t>(
                Game::Systems::CombatActions::CombatActionId::RtsSpearThrust));
  auto const* combat_state = attacker->get_component<CombatStateComponent>();
  ASSERT_NE(combat_state, nullptr);
  EXPECT_EQ(combat_state->attack_family, CombatAttackFamily::Spear);

  auto const* definition = Game::Systems::CombatActions::find_combat_action_definition(
      Game::Systems::CombatActions::CombatActionId::RtsSpearThrust);
  ASSERT_NE(definition, nullptr);
  EXPECT_TRUE(std::any_of(
      definition->events.begin(), definition->events.end(), [](auto const& event) {
        return event.type ==
               Game::Systems::CombatActions::CombatActionEventType::ActiveStart;
      }));
}

TEST_F(CombatModeTest, FormationRearRankDoesNotJoinContactBeforeVacancy) {
  std::vector<Game::Formation::FormationSlot> places;
  auto make_member = [&](float z, int rank) {
    auto* entity = world->create_entity();
    entity->add_component<TransformComponent>(0.0F, 0.0F, z);
    auto* unit = entity->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
    unit->owner_id = 1;
    unit->render_individuals_per_unit_override = 1;
    auto* attack = entity->add_component<AttackComponent>();
    attack->can_ranged = false;
    attack->current_mode = AttackComponent::CombatMode::Melee;
    attack->time_since_last = 2.0F;
    auto* mode = entity->add_component<FormationModeComponent>();
    mode->active = true;
    places.push_back({.rank = rank, .occupant = entity->get_id()});
    return entity;
  };
  auto* front = make_member(0.0F, 0);
  auto* rear = make_member(-1.0F, 1);
  auto& armies = Game::Formation::ArmyFormationRegistry::for_world(*world);
  armies.clear();
  auto const army = armies.create_group("rome",
                                        Game::Formation::ArmyFormationIntent::Line,
                                        {front->get_id(), rear->get_id()});
  armies.find(army)->slot_list = places;
  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(0.0F, 0.0F, 1.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  enemy_unit->render_individuals_per_unit_override = 1;
  for (auto* member : {front, rear}) {
    auto* target = member->add_component<AttackTargetComponent>();
    target->target_id = enemy->get_id();
    target->should_chase = true;
  }

  Game::Systems::Combat::process_attacks(
      world.get(),
      Game::Systems::Combat::build_combat_query_context(world.get()),
      0.016F);

  EXPECT_NE(front->get_component<RpgCommanderActionComponent>(), nullptr);
  EXPECT_EQ(rear->get_component<RpgCommanderActionComponent>(), nullptr);
  EXPECT_EQ(rear->get_component<AttackTargetComponent>(), nullptr);
}

TEST_F(CombatModeTest, TheNearestManBehindStepsUpWhenTheFrontRankFalls) {
  using Game::Formation::ArmyFormationRegistry;
  auto make_troop = [&](float x, float z) {
    auto* entity = world->create_entity();
    entity->add_component<TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<UnitComponent>(20, 20, 1.0F, 12.0F);
    unit->owner_id = 1;
    entity->add_component<MovementComponent>();
    return entity;
  };
  auto* falls = make_troop(0.0F, 0.0F);
  auto* fights = make_troop(4.0F, 0.0F);
  auto* behind = make_troop(0.0F, -3.0F);
  auto* further = make_troop(4.0F, -3.0F);
  auto* lock = fights->add_component<AttackComponent>();
  lock->in_melee_lock = true;

  auto& armies = ArmyFormationRegistry::for_world(*world);
  armies.clear();
  auto const id = armies.create_group(
      "rome",
      Game::Formation::ArmyFormationIntent::Line,
      {falls->get_id(), fights->get_id(), behind->get_id(), further->get_id()});
  armies.find(id)->slot_list = {{.id = 0,
                                 .local_offset = {0.0F, 0.0F, 0.0F},
                                 .rank = 0,
                                 .occupant = falls->get_id()},
                                {.id = 1,
                                 .local_offset = {4.0F, 0.0F, 0.0F},
                                 .rank = 0,
                                 .occupant = fights->get_id()},
                                {.id = 2,
                                 .local_offset = {0.0F, 0.0F, -3.0F},
                                 .rank = 1,
                                 .occupant = behind->get_id()},
                                {.id = 3,
                                 .local_offset = {4.0F, 0.0F, -3.0F},
                                 .rank = 1,
                                 .occupant = further->get_id()}};

  Game::Systems::Combat::deal_damage(world.get(), falls, 20, 0);
  Game::Formation::ArmyFormationRuntime runtime;
  runtime.update(world.get(), 0.1F);

  const auto* army = armies.find(id);
  ASSERT_NE(army, nullptr);
  ASSERT_NE(army->find_slot_for(behind->get_id()), nullptr);
  EXPECT_EQ(army->find_slot_for(behind->get_id())->id, 0);
  EXPECT_EQ(army->find_slot_for(further->get_id())->id, 3)
      << "only one man is needed to fill one gap";
  EXPECT_FALSE(army->has_member(falls->get_id()));
}

TEST_F(CombatModeTest, RepeatedMeleeLockRestartsAttackCycleWithoutResettingSeed) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Spearman;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = true;
  attacker_attack->can_ranged = false;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attacker_attack->current_mode = AttackComponent::CombatMode::Melee;
  attacker_attack->cooldown = 0.0F;
  attacker_attack->melee_cooldown = 0.0F;
  attacker_attack->time_since_last = 1.0F;
  attacker_attack->in_melee_lock = true;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(0.5F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  auto* enemy_attack = enemy->add_component<AttackComponent>();
  enemy_attack->in_melee_lock = true;
  enemy_attack->melee_lock_target_id = attacker->get_id();

  attacker_attack->melee_lock_target_id = enemy->get_id();

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = false;

  auto* combat_state = attacker->add_component<CombatStateComponent>();
  combat_state->animation_state = CombatAnimationState::Idle;
  combat_state->attack_offset = 0.123F;
  combat_state->attack_family = CombatAttackFamily::Spear;
  combat_state->attack_variant = 2;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_EQ(combat_state->animation_state, CombatAnimationState::Advance);
  EXPECT_FLOAT_EQ(combat_state->state_time, 0.0F);
  EXPECT_FLOAT_EQ(combat_state->state_duration,
                  CombatStateComponent::k_advance_duration);
  EXPECT_FLOAT_EQ(combat_state->attack_offset, 0.123F);
  EXPECT_EQ(combat_state->attack_family, CombatAttackFamily::Spear);
  EXPECT_EQ(combat_state->attack_variant, 2);
}

TEST_F(CombatModeTest, RtsAttackProcessorDoesNotDriveCommanderFpvAttacks) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Swordsman;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = true;
  attacker_attack->can_ranged = false;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attacker_attack->current_mode = AttackComponent::CombatMode::Melee;
  attacker_attack->cooldown = 0.0F;
  attacker_attack->melee_cooldown = 0.0F;
  attacker_attack->time_since_last = 1.0F;
  attacker_attack->in_melee_lock = true;
  auto* commander = attacker->add_component<CommanderComponent>();
  commander->fpv_controlled = true;
  commander->combo_step = 3;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(0.8F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  auto* enemy_attack = enemy->add_component<AttackComponent>();
  enemy_attack->in_melee_lock = true;
  enemy_attack->melee_lock_target_id = attacker->get_id();

  attacker_attack->melee_lock_target_id = enemy->get_id();

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();
  attack_target->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_EQ(attacker->get_component<CombatStateComponent>(), nullptr);
  EXPECT_TRUE(attacker->has_component<AttackTargetComponent>());
  EXPECT_EQ(enemy_unit->health, 100);
}

TEST_F(CombatModeTest, RtsCommanderUsesTheSameAdvancedActionCatalog) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Swordsman;
  attacker_unit->render_individuals_per_unit_override = 1;
  auto* attack = attacker->add_component<AttackComponent>();
  attack->can_melee = true;
  attack->current_mode = AttackComponent::CombatMode::Melee;
  attack->cooldown = 0.0F;
  attack->melee_cooldown = 1.0F;
  attack->time_since_last = 1.0F;
  attack->in_melee_lock = true;
  auto* commander = attacker->add_component<CommanderComponent>();
  commander->fpv_controlled = false;
  commander->advanced_combat_enabled = true;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(0.0F, 0.0F, 1.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  enemy_unit->render_individuals_per_unit_override = 1;
  auto* enemy_attack = enemy->add_component<AttackComponent>();
  enemy_attack->in_melee_lock = true;
  enemy_attack->melee_lock_target_id = attacker->get_id();
  attack->melee_lock_target_id = enemy->get_id();
  auto* target = attacker->add_component<AttackTargetComponent>();
  target->target_id = enemy->get_id();
  target->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  auto const* action = attacker->get_component<RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  auto const id = static_cast<Game::Systems::CombatActions::CombatActionId>(
      action->combat_action_id);
  auto const* definition =
      Game::Systems::CombatActions::find_combat_action_definition(id);
  ASSERT_NE(definition, nullptr);
  EXPECT_TRUE(definition->commander_only);
  EXPECT_EQ(id, Game::Systems::CombatActions::CombatActionId::RpgSwordSlashLeft);
  EXPECT_FALSE(commander->has_combo_contact());

  attack->melee_range = 0.25F;
  enemy->get_component<TransformComponent>()->position.z = 1.8F;
  complete_authored_action(*world, *attacker);
  EXPECT_LT(enemy_unit->health, 100);
  EXPECT_GT(action->hit_target_count, 0U);
}

TEST_F(CombatModeTest, CommanderFinisherFlagControlsFollowupPhaseDurations) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(attacker_unit, nullptr);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Swordsman;
  auto* commander = attacker->add_component<CommanderComponent>();
  ASSERT_NE(commander, nullptr);
  commander->fpv_controlled = true;

  auto* normal_state = attacker->add_component<CombatStateComponent>();
  ASSERT_NE(normal_state, nullptr);
  normal_state->animation_state = CombatAnimationState::Advance;
  normal_state->state_duration = CombatStateComponent::k_advance_duration;
  normal_state->state_time = normal_state->state_duration;
  normal_state->finisher_attack = false;

  Game::Systems::Combat::process_combat_state(world.get(), 0.0F);

  EXPECT_EQ(normal_state->animation_state, CombatAnimationState::WindUp);
  EXPECT_FLOAT_EQ(normal_state->state_duration,
                  CombatStateComponent::k_wind_up_duration * 1.65F);

  auto* finisher = world->create_entity();
  finisher->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
  auto* finisher_unit = finisher->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  ASSERT_NE(finisher_unit, nullptr);
  finisher_unit->owner_id = 1;
  finisher_unit->spawn_type = Game::Units::SpawnType::Swordsman;
  auto* finisher_commander = finisher->add_component<CommanderComponent>();
  ASSERT_NE(finisher_commander, nullptr);
  finisher_commander->fpv_controlled = true;

  auto* finisher_state = finisher->add_component<CombatStateComponent>();
  ASSERT_NE(finisher_state, nullptr);
  finisher_state->animation_state = CombatAnimationState::Advance;
  finisher_state->state_duration = CombatStateComponent::k_advance_duration;
  finisher_state->state_time = finisher_state->state_duration;
  finisher_state->finisher_attack = true;

  Game::Systems::Combat::process_combat_state(world.get(), 0.0F);

  EXPECT_EQ(finisher_state->animation_state, CombatAnimationState::WindUp);
  EXPECT_FLOAT_EQ(finisher_state->state_duration,
                  CombatStateComponent::k_wind_up_duration * 2.10F);
}

TEST_F(CombatModeTest, MeleeLockKeepsCurrentTargetEvenWhenCloserEnemyExists) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = true;
  attacker_attack->can_ranged = false;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attacker_attack->current_mode = AttackComponent::CombatMode::Melee;
  attacker_attack->melee_cooldown = 0.0F;
  attacker_attack->time_since_last = 1.0F;

  auto* locked_enemy = world->create_entity();
  locked_enemy->add_component<TransformComponent>(0.7F, 0.0F, 0.0F);
  auto* locked_enemy_unit =
      locked_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  locked_enemy_unit->owner_id = 2;
  auto* locked_enemy_attack = locked_enemy->add_component<AttackComponent>();

  auto* closer_enemy = world->create_entity();
  closer_enemy->add_component<TransformComponent>(0.35F, 0.0F, 0.0F);
  auto* closer_enemy_unit =
      closer_enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  closer_enemy_unit->owner_id = 2;

  attacker_attack->in_melee_lock = true;
  attacker_attack->melee_lock_target_id = locked_enemy->get_id();
  locked_enemy_attack->in_melee_lock = true;
  locked_enemy_attack->melee_lock_target_id = attacker->get_id();

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = closer_enemy->get_id();
  attack_target->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_EQ(attack_target->target_id, locked_enemy->get_id());
  EXPECT_LT(locked_enemy_unit->health, 100);
  EXPECT_EQ(closer_enemy_unit->health, 100);
}

TEST_F(CombatModeTest, AdditionalAttackerDoesNotStealDefenderMeleeLock) {
  auto* primary = world->create_entity();
  primary->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* primary_unit = primary->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  primary_unit->owner_id = 1;
  auto* primary_attack = primary->add_component<AttackComponent>();
  primary_attack->can_melee = true;
  primary_attack->can_ranged = false;
  primary_attack->current_mode = AttackComponent::CombatMode::Melee;

  auto* defender = world->create_entity();
  defender->add_component<TransformComponent>(0.55F, 0.0F, 0.0F);
  auto* defender_unit = defender->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  defender_unit->owner_id = 2;
  auto* defender_attack = defender->add_component<AttackComponent>();
  defender_attack->can_melee = true;
  defender_attack->can_ranged = false;
  defender_attack->current_mode = AttackComponent::CombatMode::Melee;

  primary_attack->in_melee_lock = true;
  primary_attack->melee_lock_target_id = defender->get_id();
  defender_attack->in_melee_lock = true;
  defender_attack->melee_lock_target_id = primary->get_id();

  auto* second_attacker = world->create_entity();
  second_attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.55F);
  auto* second_unit =
      second_attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  second_unit->owner_id = 1;
  use_single_body_combat_geometry({primary, defender, second_attacker});
  auto* second_attack = second_attacker->add_component<AttackComponent>();
  second_attack->can_melee = true;
  second_attack->can_ranged = false;
  second_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  second_attack->current_mode = AttackComponent::CombatMode::Melee;
  second_attack->melee_cooldown = 0.0F;
  second_attack->time_since_last = 1.0F;
  auto* second_target = second_attacker->add_component<AttackTargetComponent>();
  second_target->target_id = defender->get_id();

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_TRUE(second_attack->in_melee_lock);
  EXPECT_EQ(second_attack->melee_lock_target_id, defender->get_id());
  EXPECT_EQ(defender_attack->melee_lock_target_id, primary->get_id());
}

TEST_F(CombatModeTest, RepeatedMeleeAttacksUsePerPairCooldownStagger) {
  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = true;
  attacker_attack->can_ranged = false;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Melee;
  attacker_attack->current_mode = AttackComponent::CombatMode::Melee;
  attacker_attack->melee_cooldown = 1.0F;
  attacker_attack->time_since_last = 1.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(0.5F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  use_single_body_combat_geometry({attacker, enemy});

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_LT(attacker_attack->time_since_last, 0.0F);
  EXPECT_GT(attacker_attack->time_since_last, -0.29F);
}

TEST_F(CombatModeTest, SingleBodyMeleeLockedUnitsTurnToFaceWhileStopped) {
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
  auto* enemy_transform = enemy->add_component<TransformComponent>(1.0F, 0.0F, 0.0F);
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
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  EXPECT_FALSE(attacker_transform->has_desired_yaw);
  EXPECT_FALSE(enemy_transform->has_desired_yaw);

  MovementPipeline movement_system;
  movement_system.update(world.get(), 0.25F);

  EXPECT_NEAR(attacker_transform->rotation.y, 90.0F, 3.0F);
  EXPECT_NEAR(enemy_transform->rotation.y, -90.0F, 3.0F);
  float const dx = enemy_transform->position.x - attacker_transform->position.x;
  float const dz = enemy_transform->position.z - attacker_transform->position.z;
  float const facing_yaw = std::atan2(dx, dz) * 180.0F / std::numbers::pi_v<float>;
  EXPECT_NEAR(attacker_transform->rotation.y, facing_yaw, 1.5F)
      << "a locked body faces the opponent it is circling";
  EXPECT_FALSE(attacker_transform->has_desired_yaw);
  EXPECT_FALSE(enemy_transform->has_desired_yaw);
}

TEST_F(CombatModeTest, AttackAnimationFamilyFollowsUnitTypeAndMode) {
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
  spearman_attack->cooldown = 0.0F;
  spearman_attack->melee_cooldown = 0.0F;
  spearman_attack->time_since_last = 1.0F;

  auto* spearman_target = world->create_entity();
  spearman_target->add_component<TransformComponent>(0.5F, 0.0F, 0.0F);
  auto* spearman_target_unit =
      spearman_target->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  spearman_target_unit->owner_id = 2;
  use_single_body_combat_geometry({spearman, spearman_target});

  auto* spearman_target_sel = spearman->add_component<AttackTargetComponent>();
  spearman_target_sel->target_id = spearman_target->get_id();
  spearman_target_sel->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);

  auto* spearman_state = spearman->get_component<CombatStateComponent>();
  ASSERT_NE(spearman_state, nullptr);
  EXPECT_EQ(spearman_state->attack_family, CombatAttackFamily::Spear);

  auto* horse_archer = world->create_entity();
  horse_archer->add_component<TransformComponent>(3.0F, 0.0F, 0.0F);
  auto* horse_archer_unit =
      horse_archer->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  horse_archer_unit->owner_id = 1;
  horse_archer_unit->spawn_type = Game::Units::SpawnType::HorseArcher;
  auto* horse_archer_attack = horse_archer->add_component<AttackComponent>();
  horse_archer_attack->can_melee = true;
  horse_archer_attack->can_ranged = true;
  horse_archer_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  horse_archer_attack->current_mode = AttackComponent::CombatMode::Ranged;
  horse_archer_attack->range = 10.0F;
  horse_archer_attack->cooldown = 0.0F;
  horse_archer_attack->time_since_last = 1.0F;

  auto* horse_archer_target = world->create_entity();
  horse_archer_target->add_component<TransformComponent>(6.0F, 0.0F, 0.0F);
  auto* horse_archer_target_unit =
      horse_archer_target->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  horse_archer_target_unit->owner_id = 2;

  auto* horse_archer_target_sel = horse_archer->add_component<AttackTargetComponent>();
  horse_archer_target_sel->target_id = horse_archer_target->get_id();
  horse_archer_target_sel->should_chase = false;

  auto const query_context_ranged =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context_ranged, 0.016F);

  auto* horse_archer_state = horse_archer->get_component<CombatStateComponent>();
  ASSERT_NE(horse_archer_state, nullptr);
  EXPECT_EQ(horse_archer_state->attack_family, CombatAttackFamily::Bow);
}

TEST_F(CombatModeTest, RangedVolleySpawnsOnlyAtAuthoredBowRelease) {
  struct RefreshTroopConfigOnExit {
    ~RefreshTroopConfigOnExit() {
      Game::Units::TroopConfig::instance().refresh_from_catalog();
    }
  } refresh_guard;

  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());
  Game::Units::TroopConfig::instance().register_troop_type(
      Game::Units::TroopType::Archer, 60);

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Archer;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = false;
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->current_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->range = 10.0F;
  attacker_attack->damage = 17;
  attacker_attack->cooldown = 1.0F;
  attacker_attack->time_since_last = 1.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(3.0F, 0.0F, 0.0F);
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
  auto* action = attacker->get_component<RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->combat_action_id,
            static_cast<std::uint8_t>(
                Game::Systems::CombatActions::CombatActionId::RtsBowShot));

  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.45F);
  EXPECT_TRUE(projectile_system->projectiles().empty());
  EXPECT_EQ(enemy_unit->health, 100);

  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.02F);
  EXPECT_EQ(projectile_system->projectiles().size(),
            static_cast<std::size_t>(
                Game::Systems::Combat::Constants::k_max_visual_arrows_per_volley));
  EXPECT_EQ(enemy_unit->health, 100);
  EXPECT_EQ(action->last_hit_target_id, enemy->get_id());
  advance_projectiles(*world, 0.60F, 0.05F);
  EXPECT_EQ(enemy_unit->health, 83);
  ASSERT_FALSE(projectile_system->impacts().empty());
  EXPECT_TRUE(std::any_of(projectile_system->impacts().begin(),
                          projectile_system->impacts().end(),
                          [](auto const& impact) { return impact.damage_applied; }));
}

TEST_F(CombatModeTest, RangedAttackAgainstRpgCommanderSpawnsOneFocusedArrow) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 6.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 2;
  attacker_unit->spawn_type = Game::Units::SpawnType::Archer;
  attacker_unit->render_individuals_per_unit_override = 1;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = false;
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->current_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->range = 10.0F;
  attacker_attack->damage = 17;
  attacker_attack->cooldown = 1.0F;
  attacker_attack->time_since_last = 1.0F;

  auto* commander = world->create_entity();
  commander->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* commander_unit = commander->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  commander_unit->owner_id = 1;
  commander_unit->render_individuals_per_unit_override = 1;
  auto* commander_data = commander->add_component<CommanderComponent>();
  commander_data->fpv_controlled = true;
  auto* commander_rpg = commander->add_component<RpgHealthComponent>();
  commander_rpg->active = true;

  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = commander->get_id();
  attack_target->should_chase = false;

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);
  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.50F);

  auto* projectile_system = world->get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectile_system, nullptr);
  ASSERT_EQ(projectile_system->projectiles().size(), 1U);
  auto const* arrow = dynamic_cast<Game::Systems::ArrowProjectile const*>(
      projectile_system->projectiles().front().get());
  ASSERT_NE(arrow, nullptr);
  EXPECT_EQ(arrow->visual_style(), Game::Systems::ArrowVisualStyle::Focused);
  EXPECT_TRUE(arrow->should_apply_damage());
  EXPECT_EQ(arrow->get_target_id(), commander->get_id());
  EXPECT_LT(arrow->get_damage(), 17)
      << "a squad's whole volley used to land on one man; two skeleton archer "
         "squads did three quarters of a dead commander's damage";
  EXPECT_GT(arrow->get_damage(), 0);
}

TEST_F(CombatModeTest, InterruptedBowActionCreatesNoProjectileOrDamage) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* attacker = world->create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Archer;
  auto* attacker_attack = attacker->add_component<AttackComponent>();
  attacker_attack->can_melee = false;
  attacker_attack->can_ranged = true;
  attacker_attack->preferred_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->current_mode = AttackComponent::CombatMode::Ranged;
  attacker_attack->range = 10.0F;
  attacker_attack->damage = 17;
  attacker_attack->cooldown = 1.0F;
  attacker_attack->time_since_last = 1.0F;

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(3.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;
  auto* attack_target = attacker->add_component<AttackTargetComponent>();
  attack_target->target_id = enemy->get_id();

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);
  attacker->add_component<StaggerComponent>();
  Game::Systems::Combat::process_authored_combat_action(world.get(), *attacker, 0.5F);

  auto* projectile_system = world->get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectile_system, nullptr);
  EXPECT_TRUE(projectile_system->projectiles().empty());
  EXPECT_EQ(enemy_unit->health, 100);
  auto* action = attacker->get_component<RpgCommanderActionComponent>();
  ASSERT_NE(action, nullptr);
  EXPECT_TRUE(action->action_completed);
}

TEST_F(CombatModeTest, MultipleArchersReleaseFromTheirOwnVisibleActions) {
  world->add_system(std::make_unique<Game::Systems::ProjectileSystem>());

  auto* enemy = world->create_entity();
  enemy->add_component<TransformComponent>(6.0F, 0.0F, 0.0F);
  auto* enemy_unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  enemy_unit->owner_id = 2;

  std::array<Entity*, 3> archers{};
  for (std::size_t i = 0; i < archers.size(); ++i) {
    auto* archer = world->create_entity();
    archer->add_component<TransformComponent>(0.0F, 0.0F, static_cast<float>(i));
    auto* unit = archer->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
    unit->owner_id = 1;
    unit->spawn_type = Game::Units::SpawnType::Archer;
    auto* attack = archer->add_component<AttackComponent>();
    attack->can_melee = false;
    attack->can_ranged = true;
    attack->preferred_mode = AttackComponent::CombatMode::Ranged;
    attack->current_mode = AttackComponent::CombatMode::Ranged;
    attack->range = 10.0F;
    attack->damage = 10;
    attack->cooldown = 1.0F;
    attack->time_since_last = 1.0F;
    auto* target = archer->add_component<AttackTargetComponent>();
    target->target_id = enemy->get_id();
    archers[i] = archer;
  }

  auto const query_context =
      Game::Systems::Combat::build_combat_query_context(world.get());
  Game::Systems::Combat::process_attacks(world.get(), query_context, 0.016F);
  auto* projectile_system = world->get_system<Game::Systems::ProjectileSystem>();
  ASSERT_NE(projectile_system, nullptr);
  EXPECT_TRUE(projectile_system->projectiles().empty());

  for (auto* archer : archers) {
    auto* action = archer->get_component<RpgCommanderActionComponent>();
    ASSERT_NE(action, nullptr);
    EXPECT_EQ(action->combat_action_id,
              static_cast<std::uint8_t>(
                  Game::Systems::CombatActions::CombatActionId::RtsBowShot));
    Game::Systems::Combat::process_authored_combat_action(world.get(), *archer, 0.47F);
    EXPECT_EQ(action->last_hit_target_id, enemy->get_id());
  }

  EXPECT_FALSE(projectile_system->projectiles().empty());
  EXPECT_EQ(enemy_unit->health, 100);
  advance_projectiles(*world);
  EXPECT_EQ(enemy_unit->health, 70);
}

} // namespace Tests::CombatMode
