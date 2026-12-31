#include <QVector3D>

#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>

#include "game/core/commander_climb.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_system/action_contact_damage.h"
#include "game/systems/combat_system/authored_action_reaction.h"
#include "game/systems/combat_system/combat_action_predicates.h"
#include "game/systems/combat_system/combat_hit_resolver.h"
#include "game/systems/combat_system/damage_application.h"

namespace {

namespace CA = Game::Systems::CombatActions;
namespace Combat = Game::Systems::Combat;
using CA::CombatActionId;
using Engine::Core::CombatStateComponent;
using Engine::Core::CommanderComponent;
using Engine::Core::Entity;
using Engine::Core::RpgCommanderActionComponent;
using Engine::Core::StaggerComponent;
using Engine::Core::StaggerTier;

constexpr auto k_light = CombatActionId::RpgSwordSlashLeft;
constexpr auto k_heavy = CombatActionId::RpgSwordFinisher;

auto definition_of(CombatActionId id) -> const CA::CombatActionDefinition& {
  return *CA::find_combat_action_definition(id);
}

// What a commander's blow does to the man it lands on, beside the wound.
class CommanderBlowTest : public ::testing::Test {
protected:
  Engine::Core::World world;
  Entity& player = commander(0.0F, 1);
  Entity& rival = commander(1.0F, 2);

  void SetUp() override {
    player.get_component<CommanderComponent>()->fpv_controlled = true;
  }

  auto commander(float z, int owner) -> Entity& {
    auto& man = body(z, owner, Game::Units::SpawnType::RomanVeteranConsul);
    man.add_component<CommanderComponent>();
    return man;
  }

  auto body(float z, int owner, Game::Units::SpawnType type) -> Entity& {
    auto* man = world.create_entity();
    man->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, z);
    auto* unit = man->add_component<Engine::Core::UnitComponent>();
    unit->health = unit->max_health = 3000;
    unit->owner_id = owner;
    unit->spawn_type = type;
    man->add_component<CombatStateComponent>();
    man->add_component<RpgCommanderActionComponent>();
    return *man;
  }

  // He is this far through a blow of his own.
  static void in_the_middle_of(Entity& fighter, CombatActionId id, float at) {
    auto* action = fighter.get_component<RpgCommanderActionComponent>();
    action->combat_action_id = static_cast<std::uint8_t>(id);
    action->action_running = true;
    action->action_duration = definition_of(id).duration_seconds;
    action->normalized_action_time = at;
  }

  static auto gathering(CombatActionId id) -> float {
    return CA::action_timing(definition_of(id)).strike * 0.6F;
  }

  void lands(Entity& attacker, Entity& struck, CombatActionId id, int damage = 100) {
    Combat::CombatHitResult result;
    result.contact = {.attacker_id = attacker.get_id(),
                      .target_id = struck.get_id(),
                      .action_id = id,
                      .contact_point = {0.0F, 1.0F, 0.8F},
                      .travel = {1.0F, 0.0F, 0.0F}};
    result.damage.effective_damage = damage;
    Combat::apply_authored_action_reaction(
        world, attacker, struck, definition_of(id), result);
  }

  // His rival stands behind his shield, and this is the blow that meets it.
  void meets_his_shield(CombatActionId id) {
    using namespace Engine::Core;
    get_or_add_component<RpgHealthComponent>(&rival)->active = true;
    rival.get_component<Engine::Core::TransformComponent>()->rotation.y = 180.0F;
    auto* shield = get_or_add_component<CommanderGuardComponent>(&rival);
    shield->active = true;
    shield->damage_multiplier = 0.12F;
    auto* sword = get_or_add_component<AttackComponent>(&player);
    sword->melee_damage = 120;
    sword->current_mode = AttackComponent::CombatMode::Melee;
    in_the_middle_of(player, id, CA::action_timing(definition_of(id)).strike + 0.02F);
    auto* action = player.get_component<RpgCommanderActionComponent>();
    Combat::land_weapon_contact(world,
                                player,
                                *action,
                                definition_of(id),
                                {.attacker_id = player.get_id(),
                                 .target_id = rival.get_id(),
                                 .contact_point = {0.0F, 1.0F, 0.7F},
                                 .distance = 0.7F,
                                 .contact_speed = 5.0F,
                                 .travel = {1.0F, 0.0F, 0.0F}});
  }

  static auto still_swings(const Entity& fighter) -> bool {
    return fighter.get_component<RpgCommanderActionComponent>()->action_running;
  }

  static auto held_for(const Entity& fighter) -> float {
    return fighter.get_component<CombatStateComponent>()->hit_pause_remaining;
  }
};

TEST_F(CommanderBlowTest, ACutStopsTheManWhoWasGatheringHisOwn) {
  in_the_middle_of(rival, k_light, gathering(k_light));
  lands(player, rival, k_light);

  EXPECT_FALSE(still_swings(rival));
  auto const* stagger = rival.get_component<StaggerComponent>();
  ASSERT_NE(stagger, nullptr);
  EXPECT_EQ(stagger->tier, StaggerTier::LightFlinch);
}

TEST_F(CommanderBlowTest, TheSameHoldsForThePlayer) {
  in_the_middle_of(player, k_light, gathering(k_light));
  lands(rival, player, k_light);
  EXPECT_FALSE(still_swings(player));
}

TEST_F(CommanderBlowTest, AWeaponAlreadyOnItsWayLandsWhateverHappensToTheMan) {
  auto const timing = CA::action_timing(definition_of(k_light));
  in_the_middle_of(rival, k_light, (timing.strike + timing.recovery) * 0.5F);
  lands(player, rival, k_light);
  EXPECT_TRUE(still_swings(rival));
}

TEST_F(CommanderBlowTest, NobodyGivesUpAHeavyBlowForALightOne) {
  ASSERT_GT(CA::blow_weight(definition_of(k_heavy)),
            CA::blow_weight(definition_of(k_light)));
  in_the_middle_of(rival, k_heavy, gathering(k_heavy));
  lands(player, rival, k_light);
  EXPECT_TRUE(still_swings(rival));

  lands(player, rival, k_heavy);
  EXPECT_FALSE(still_swings(rival)) << "one as heavy as his own does stop him";
}

TEST_F(CommanderBlowTest, ABlowOnAShieldOrPastHimStopsNobody) {
  in_the_middle_of(rival, k_light, gathering(k_light));
  lands(player, rival, k_light, 0);
  EXPECT_TRUE(still_swings(rival));
  EXPECT_FLOAT_EQ(held_for(rival), 0.0F);
}

TEST_F(CommanderBlowTest, AShieldThrowsALightStrokeBackAndHandsTheTurnOver) {
  meets_his_shield(k_light);

  auto const* action = player.get_component<RpgCommanderActionComponent>();
  ASSERT_TRUE(action->turned_aside());
  EXPECT_TRUE(Combat::is_thrown_back(player));
  EXPECT_TRUE(Combat::lies_open(player));
  EXPECT_FALSE(Combat::is_off_balance(player));

  auto const free = CA::interruption_now(action);
  EXPECT_TRUE(free.accepts_guard) << "the counter would find him without a defence";
  EXPECT_TRUE(free.accepts_dodge);
  EXPECT_FALSE(free.accepts_attack);
}

TEST_F(CommanderBlowTest, AHeavyBlowGoesIntoTheShieldAndKeepsTheTurn) {
  meets_his_shield(k_heavy);

  EXPECT_TRUE(player.get_component<RpgCommanderActionComponent>()->turned_aside());
  EXPECT_FALSE(Combat::is_thrown_back(player));
  EXPECT_GT(rival.get_component<CommanderComponent>()->posture, 0.0F);
}

TEST_F(CommanderBlowTest, TheHeavierTheBlowTheFurtherItDrivesAManBehindHisShield) {
  auto const driven_by = [this](CombatActionId id) {
    meets_his_shield(id);
    return *rival.get_component<Engine::Core::HitFeedbackComponent>();
  };
  auto const light = driven_by(k_light);
  auto const heavy = driven_by(k_heavy);

  EXPECT_EQ(heavy.reaction_kind, Engine::Core::HitReactionKind::Block);
  EXPECT_GT(std::hypot(heavy.knockback_x, heavy.knockback_z),
            1.4F * std::hypot(light.knockback_x, light.knockback_z));
  EXPECT_GT(heavy.reaction_duration, 1.4F * light.reaction_duration);

  auto const* dust =
      rival.get_component<Engine::Core::CommanderSignaturePresentationComponent>();
  ASSERT_NE(dust, nullptr) << "his heels plough up the ground";
  EXPECT_EQ(dust->entries.back().form, Engine::Core::CommanderSignatureForm::Landing);
}

TEST_F(CommanderBlowTest, HeLiesOpenOnlyWhenHeHasNothingToCoverHimselfWith) {
  EXPECT_FALSE(Combat::lies_open(rival));
  auto const timing = CA::action_timing(definition_of(k_light));
  in_the_middle_of(rival, k_light, gathering(k_light));
  EXPECT_FALSE(Combat::lies_open(rival)) << "he is about to strike";
  in_the_middle_of(rival, k_light, (timing.strike_end + timing.exit_safe) * 0.5F);
  EXPECT_TRUE(Combat::lies_open(rival)) << "his stroke is spent";

  rival.get_component<RpgCommanderActionComponent>()->action_running = false;
  auto* stagger = rival.add_component<StaggerComponent>(0.5F);
  EXPECT_FALSE(Combat::lies_open(rival)) << "a flinch is over before anybody sees it";
  stagger->tier = StaggerTier::HeavyStagger;
  EXPECT_TRUE(Combat::lies_open(rival));
}

TEST_F(CommanderBlowTest, TheHeavierTheBlowTheLongerItHoldsHim) {
  lands(player, rival, k_light);
  float const light = held_for(rival);
  EXPECT_GT(light, 0.05F);
  lands(player, rival, k_heavy);
  EXPECT_GT(held_for(rival), light);
}

TEST_F(CommanderBlowTest, OnlyARivalCanHoldThePlayerWhereHeStands) {
  auto& soldier = body(1.0F, 2, Game::Units::SpawnType::Swordsman);
  Combat::hold_at_contact(player, &soldier, 0.1F);
  EXPECT_FLOAT_EQ(held_for(player), 0.0F) << "a crowd could keep him from moving";
  Combat::hold_at_contact(player, &rival, 0.1F);
  EXPECT_FLOAT_EQ(held_for(player), 0.1F);
}

TEST_F(CommanderBlowTest, AManOnAWallKeepsHisGripUnderABlow) {
  EXPECT_TRUE(Combat::gives_to_a_blow(rival));
  rival.add_component<Engine::Core::CommanderClimbComponent>();
  EXPECT_FALSE(Combat::gives_to_a_blow(rival));
}

} // namespace
