#include <QVector3D>

#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>

#include "game/audio/cue_ids.h"
#include "game/core/component.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_rules.h"
#include "game/systems/combat_system/combat_hit_resolver.h"
#include "game/systems/combat_system/rts_commander_attack.h"
#include "game/systems/movement/route_follow_system_gate.h"
#include "game/systems/rpg_combat_system/body_wounds.h"
#include "game/systems/rpg_combat_system/rpg_commander_damage.h"
#include "game/systems/rpg_combat_system/rpg_damage_resolver.h"

namespace {

using Engine::Core::BodyRegion;
using Engine::Core::RpgContactOutcome;
using namespace Game::Systems::RpgCombat;

class RpgBlowRulesTest : public ::testing::Test {
protected:
  static auto make_unit(Engine::Core::World& world,
                        float x,
                        float z,
                        int owner,
                        Game::Units::SpawnType type) -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    unit->health = 1200;
    unit->max_health = 1200;
    unit->owner_id = owner;
    unit->spawn_type = type;
    return entity;
  }

  // A single body fighting under RPG rules, facing +z.
  static auto make_fighter(Engine::Core::World& world) -> Engine::Core::Entity* {
    auto* entity =
        make_unit(world, 0.0F, 0.0F, 1, Game::Units::SpawnType::RomanVeteranConsul);
    entity->add_component<Engine::Core::CommanderComponent>();
    entity->add_component<Engine::Core::RpgHealthComponent>()->active = true;
    return entity;
  }

  static auto at_height(float height, float across = 0.0F) -> QVector3D {
    return {across, height, 0.2F};
  }
};

TEST_F(RpgBlowRulesTest, TheWayABlowIsSwungDecidesHowHighItLands) {
  using Engine::Core::AttackDirection;
  QVector3D const body(0.0F, 0.0F, 0.0F);
  // The weapon trace sweeps the ground plane, so the height a swung blade
  // reports is where it first overlapped the body, not where it landed.
  QVector3D const high = at_height(1.70F);
  EXPECT_EQ(struck_region(body, 0.0F, high, AttackDirection::Overhead),
            BodyRegion::Head);
  EXPECT_EQ(struck_region(body, 0.0F, high, AttackDirection::HeavyOverhead),
            BodyRegion::Head);
  EXPECT_EQ(struck_region(body, 0.0F, high, AttackDirection::LeftSlash),
            BodyRegion::Torso)
      << "a slash crosses the body whatever height its blade was traced at";
  EXPECT_EQ(struck_region(body, 0.0F, at_height(0.40F), AttackDirection::RightSlash),
            BodyRegion::Torso);
  EXPECT_EQ(struck_region(body, 0.0F, std::nullopt, AttackDirection::Overhead),
            BodyRegion::Torso)
      << "a blow with no contact point is taken on the torso";
  EXPECT_EQ(struck_region(body, 0.0F, at_height(1.05F)), BodyRegion::Torso)
      << "a blow nobody swung is taken on the torso";
}

TEST_F(RpgBlowRulesTest, AThrustLandsAtTheHeightItsPointArrivedAt) {
  using Engine::Core::AttackDirection;
  QVector3D const body(0.0F, 0.0F, 0.0F);
  EXPECT_EQ(struck_region(body, 0.0F, at_height(1.60F), AttackDirection::Thrust),
            BodyRegion::Head);
  EXPECT_EQ(struck_region(body, 0.0F, at_height(1.05F), AttackDirection::Thrust),
            BodyRegion::Torso);
  EXPECT_EQ(struck_region(body, 0.0F, at_height(0.40F), AttackDirection::Thrust),
            BodyRegion::Legs);
}

TEST_F(RpgBlowRulesTest, ABlowOffTheCentreLineTakesAnArmWhicheverWayTheBodyFaces) {
  using Engine::Core::AttackDirection;
  QVector3D const body(0.0F, 0.0F, 0.0F);
  EXPECT_EQ(
      struck_region(body, 0.0F, at_height(1.05F, 0.30F), AttackDirection::LeftSlash),
      BodyRegion::Arms);
  EXPECT_EQ(
      struck_region(body, 0.0F, at_height(1.05F, -0.30F), AttackDirection::Thrust),
      BodyRegion::Arms);
  // Facing +x, the body's side is along z.
  EXPECT_EQ(struck_region(
                body, 90.0F, QVector3D(0.2F, 1.05F, 0.30F), AttackDirection::LeftSlash),
            BodyRegion::Arms);
  EXPECT_EQ(struck_region(
                body, 90.0F, QVector3D(0.30F, 1.05F, 0.0F), AttackDirection::LeftSlash),
            BodyRegion::Torso);
  // The side is measured from the struck body itself, wherever it stands.
  EXPECT_EQ(struck_region(QVector3D(5.0F, 0.0F, 5.0F),
                          0.0F,
                          QVector3D(5.05F, 1.05F, 5.2F),
                          AttackDirection::LeftSlash),
            BodyRegion::Torso);
}

TEST_F(RpgBlowRulesTest, ABearingIsMeasuredFromTheWayTheBodyFaces) {
  Engine::Core::TransformComponent const body(0.0F, 0.0F, 0.0F);
  EXPECT_NEAR(blow_bearing_degrees(body, 0.0F, 2.0F), 0.0F, 0.01F);
  EXPECT_NEAR(blow_bearing_degrees(body, 2.0F, 0.0F), 90.0F, 0.01F);
  EXPECT_NEAR(blow_bearing_degrees(body, -2.0F, 0.0F), -90.0F, 0.01F);
  EXPECT_NEAR(std::abs(blow_bearing_degrees(body, 0.0F, -2.0F)), 180.0F, 0.01F);

  Engine::Core::TransformComponent turned(0.0F, 0.0F, 0.0F);
  turned.rotation.y = 90.0F;
  EXPECT_NEAR(blow_bearing_degrees(turned, 2.0F, 0.0F), 0.0F, 0.01F)
      << "what was on the right hand is dead ahead once the body turns to it";
}

TEST_F(RpgBlowRulesTest, AHeadPaysMoreForTheSameBlowAndALimbLess) {
  auto damage_to = [](BodyRegion struck) {
    Engine::Core::World world;
    auto* fighter = make_fighter(world);
    return resolve_rpg_damage(&world, fighter, 100, 0, struck).effective_damage;
  };
  int const torso = damage_to(BodyRegion::Torso);
  EXPECT_EQ(torso, 100);
  EXPECT_GT(damage_to(BodyRegion::Head), torso);
  EXPECT_LT(damage_to(BodyRegion::Arms), torso);
  EXPECT_LT(damage_to(BodyRegion::Legs), torso);
}

TEST_F(RpgBlowRulesTest, TheSameBlowAlwaysCostsTheSame) {
  // There is no dice roll in a blow: what it costs follows from where it
  // lands, so the player can read it.
  Engine::Core::World world;
  auto* fighter = make_fighter(world);
  int const first =
      resolve_rpg_damage(&world, fighter, 50, 0, BodyRegion::Torso).effective_damage;
  for (int blow = 0; blow < 20; ++blow) {
    EXPECT_EQ(
        resolve_rpg_damage(&world, fighter, 50, 0, BodyRegion::Torso).effective_damage,
        first);
  }
}

TEST_F(RpgBlowRulesTest, WoundsAreSharesOfMissingHealthAndCloseAsItReturns) {
  Engine::Core::World world;
  auto* fighter = make_fighter(world);
  auto* unit = fighter->get_component<Engine::Core::UnitComponent>();

  (void)resolve_rpg_damage(&world, fighter, 300, 0, BodyRegion::Legs);
  (void)resolve_rpg_damage(&world, fighter, 100, 0, BodyRegion::Torso);
  float const missing =
      1.0F - static_cast<float>(unit->health) / static_cast<float>(unit->max_health);
  float total = 0.0F;
  for (std::size_t region = 0; region < Engine::Core::k_body_region_count; ++region) {
    total += wound_share(*fighter, static_cast<BodyRegion>(region));
  }
  EXPECT_NEAR(total, missing, 0.0001F) << "wounds account for exactly what is missing";
  EXPECT_GT(wound_share(*fighter, BodyRegion::Legs),
            wound_share(*fighter, BodyRegion::Torso));
  EXPECT_LT(wound_penalty(*fighter, BodyRegion::Legs), 1.0F)
      << "legs that took a fifth of his health slow him";
  EXPECT_FLOAT_EQ(wound_penalty(*fighter, BodyRegion::Torso), 1.0F)
      << "a bruise below the threshold costs nothing";
  EXPECT_FLOAT_EQ(wound_penalty(*fighter, BodyRegion::Head), 1.0F);

  unit->health = unit->max_health - 60;
  EXPECT_FLOAT_EQ(wound_penalty(*fighter, BodyRegion::Legs), 1.0F)
      << "healing closes the wound without anything else being told";

  unit->health = unit->max_health;
  (void)resolve_rpg_damage(&world, fighter, 250, 0, BodyRegion::Head);
  EXPECT_FLOAT_EQ(wound_share(*fighter, BodyRegion::Legs), 0.0F)
      << "a body healed whole starts its next fight with no old wounds";
  EXPECT_GT(wound_share(*fighter, BodyRegion::Head), 0.0F);
}

TEST_F(RpgBlowRulesTest, ASoldierWithoutRpgHealthCarriesNoWounds) {
  Engine::Core::World world;
  auto* soldier = make_unit(world, 0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  soldier->get_component<Engine::Core::UnitComponent>()->health = 100;
  EXPECT_FLOAT_EQ(wound_share(*soldier, BodyRegion::Legs), 0.0F);
  EXPECT_FLOAT_EQ(wound_penalty(*soldier, BodyRegion::Legs), 1.0F);
}

TEST_F(RpgBlowRulesTest, EveryResolvedBlowLeavesOneRecordOfHowItEnded) {
  Engine::Core::World world;
  auto* fighter = make_fighter(world);
  auto* behind = make_unit(world, 0.0F, -1.5F, 2, Game::Units::SpawnType::Swordsman);
  auto* right = make_unit(world, 1.5F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
  auto const* rpg = fighter->get_component<Engine::Core::RpgHealthComponent>();
  ASSERT_EQ(rpg->last_blow.sequence, 0U);

  auto const hurt =
      deal_damage_to_rpg_commander(&world,
                                   fighter,
                                   30,
                                   behind->get_id(),
                                   {.swing = Engine::Core::AttackDirection::Overhead},
                                   at_height(1.60F));
  EXPECT_GT(hurt.effective_damage, 0);
  EXPECT_EQ(rpg->last_blow.sequence, 1U);
  EXPECT_EQ(rpg->last_blow.outcome, RpgContactOutcome::Damage);
  EXPECT_EQ(rpg->last_blow.region, BodyRegion::Head);
  EXPECT_NEAR(std::abs(rpg->last_blow.bearing_degrees), 180.0F, 0.5F);
  EXPECT_NEAR(rpg->last_blow.severity,
              static_cast<float>(hurt.effective_damage) / 1200.0F,
              0.0001F);

  fighter->get_component<Engine::Core::RpgHealthComponent>()->dodge_grace_remaining =
      0.2F;
  auto const dodged = deal_damage_to_rpg_commander(
      &world, fighter, 30, right->get_id(), {}, at_height(1.05F));
  EXPECT_TRUE(dodged.dodged());
  EXPECT_EQ(rpg->last_blow.sequence, 2U);
  EXPECT_EQ(rpg->last_blow.outcome, RpgContactOutcome::Dodge);
  EXPECT_NEAR(rpg->last_blow.bearing_degrees, 90.0F, 0.5F);
  EXPECT_EQ(rpg->taken(RpgContactOutcome::Damage), 1U);
  EXPECT_EQ(rpg->taken(RpgContactOutcome::Dodge), 1U);
}

TEST_F(RpgBlowRulesTest, ABrokenGuardIsItsOwnOutcomeAndLetsTheBlowThrough) {
  Engine::Core::World world;
  auto* fighter = make_fighter(world);
  auto* attacker = make_unit(world, 0.0F, 1.5F, 2, Game::Units::SpawnType::Swordsman);
  auto* guard = fighter->add_component<Engine::Core::CommanderGuardComponent>();
  guard->active = true;
  auto* commander = fighter->get_component<Engine::Core::CommanderComponent>();
  commander->posture = commander->posture_max - 1.0F;

  auto const result =
      deal_damage_to_rpg_commander(&world, fighter, 30, attacker->get_id());
  EXPECT_TRUE(result.guard_broken());
  EXPECT_FALSE(result.blocked());
  EXPECT_GT(result.effective_damage, 0);
  auto const* rpg = fighter->get_component<Engine::Core::RpgHealthComponent>();
  EXPECT_EQ(rpg->last_blow.outcome, RpgContactOutcome::GuardBreak);
  EXPECT_EQ(rpg->taken(RpgContactOutcome::GuardBreak), 1U);
  EXPECT_EQ(rpg->taken(RpgContactOutcome::Block), 0U);
  EXPECT_FALSE(guard->active);
  EXPECT_TRUE(guard->rearm_requires_release);
}

TEST_F(RpgBlowRulesTest, RivalsAreWonAgainstByTheirOpenings) {
  using Game::Units::SpawnType;
  auto const wound = [](SpawnType type, bool rival, bool reels) {
    Engine::Core::World world;
    auto* hero = make_fighter(world);
    auto* struck = make_unit(world, 0.0F, 1.5F, 2, type);
    if (rival) {
      struck->add_component<Engine::Core::CommanderComponent>();
      struck->add_component<Engine::Core::RpgHealthComponent>()->active = true;
    }
    if (reels) {
      struck->add_component<Engine::Core::StaggerComponent>(0.5F)->tier =
          Engine::Core::StaggerTier::HeavyStagger;
    }
    return deal_commander_attack_damage(
               &world,
               struck,
               100,
               hero->get_id(),
               {.swing = Engine::Core::AttackDirection::LeftSlash})
        .effective_damage;
  };
  EXPECT_GT(wound(SpawnType::RomanVeteranConsul, true, true),
            wound(SpawnType::RomanVeteranConsul, true, false) * 3 / 2)
      << "it does not pay to wait for him to lose his balance";
  EXPECT_EQ(wound(SpawnType::Archer, false, true),
            wound(SpawnType::Archer, false, false))
      << "a crowd falls as fast as it always did";
}

TEST_F(RpgBlowRulesTest, OrdinaryBlowsCannotHoldAFighterStaggered) {
  Engine::Core::World world;
  auto* fighter = make_fighter(world);
  auto* attacker = make_unit(world, 0.0F, 1.5F, 2, Game::Units::SpawnType::Swordsman);
  auto* commander = fighter->get_component<Engine::Core::CommanderComponent>();

  int staggers = 0;
  for (int blow = 0; blow < 6; ++blow) {
    // Caught open every time, as a man who keeps swinging into a crowd is.
    commander->punish_window_remaining = 1.0F;
    (void)deal_damage_to_rpg_commander(&world, fighter, 30, attacker->get_id());
    if (fighter->has_component<Engine::Core::StaggerComponent>()) {
      ++staggers;
      fighter->remove_component<Engine::Core::StaggerComponent>();
    }
    if (blow < 2) {
      EXPECT_EQ(staggers, 0) << "the first blows of an exchange are traded through";
    }
  }
  EXPECT_GE(staggers, 1) << "poise does run out";
  EXPECT_LE(staggers, 3) << "but every blow breaking the swing is a stun-lock";
}

TEST_F(RpgBlowRulesTest, TrainingRewardsOnlyTheControlledCommanderAgainstEnemies) {
  using Game::Units::SpawnType;
  Engine::Core::World world;
  auto* hero = make_fighter(world);
  auto* enemy = make_unit(world, 0.0F, 1.5F, 2, SpawnType::Archer);
  auto* friendly = make_unit(world, 0.0F, 1.5F, 1, SpawnType::Archer);
  auto* civilian = make_unit(world, 0.0F, 1.5F, 2, SpawnType::Civilian);
  auto* healer = make_unit(world, 0.0F, 1.5F, 2, SpawnType::Healer);
  auto* data = hero->get_component<Engine::Core::CommanderComponent>();
  const auto strike = [&](Engine::Core::Entity* target) {
    return deal_commander_attack_damage(
        &world,
        target,
        100,
        hero->get_id(),
        {.swing = Engine::Core::AttackDirection::LeftSlash});
  };
  EXPECT_EQ(strike(enemy).effective_damage, 100);
  data->fpv_controlled = true;
  (void)strike(friendly);
  (void)strike(civilian);
  (void)strike(healer);
  EXPECT_EQ(data->progression.experience(), 0);
  EXPECT_EQ(strike(enemy).effective_damage, 100);
  EXPECT_GT(data->progression.experience(), 0);
  data->progression.earn(40);
  ASSERT_TRUE(data->progression.learn("blade"));
  EXPECT_EQ(strike(enemy).effective_damage, 110);
  EXPECT_EQ(
      deal_commander_attack_damage(&world, enemy, 100, hero->get_id()).effective_damage,
      100);
  data->fpv_controlled = false;
  EXPECT_EQ(strike(enemy).effective_damage, 100);
}

TEST_F(RpgBlowRulesTest, BurnsAndGuardedChipDamageDoNotEarnExperience) {
  Engine::Core::World world;
  auto* hero = make_fighter(world);
  hero->get_component<Engine::Core::TransformComponent>()->position.z = 1.5F;
  auto* data = hero->get_component<Engine::Core::CommanderComponent>();
  data->fpv_controlled = true;
  auto* rival = make_fighter(world);
  rival->get_component<Engine::Core::UnitComponent>()->owner_id = 2;
  auto* soldier = make_unit(world, 1.0F, 0.0F, 2, Game::Units::SpawnType::Archer);
  for (auto* enemy : {rival, soldier}) {
    const auto tick = Game::Systems::Combat::resolve_projectile_impact_hit(
        &world,
        {.contact = {.attacker_id = hero->get_id(),
                     .target_id = enemy->get_id(),
                     .from_projectile = true,
                     .unaimed = true},
         .explicit_raw_damage = 10});
    EXPECT_TRUE(tick.applied());
    EXPECT_EQ(data->progression.experience(), 0);
  }
  auto* guard = rival->add_component<Engine::Core::CommanderGuardComponent>();
  guard->active = true;
  guard->damage_multiplier = 0.25F;
  const auto strike = [&] {
    return deal_commander_attack_damage(&world, rival, 20, hero->get_id());
  };
  const auto blocked = strike();
  ASSERT_TRUE(blocked.blocked());
  EXPECT_GT(blocked.effective_damage, 0);
  EXPECT_EQ(data->progression.experience(), 0);
  guard->active = false;
  EXPECT_GT(strike().effective_damage, 0);
  EXPECT_EQ(data->progression.experience(), 4);
}

TEST_F(RpgBlowRulesTest, AHarmlessActionCannotEarnExperience) {
  Engine::Core::World world;
  auto* hero = make_fighter(world);
  auto* enemy = make_unit(world, 0.0F, 1.5F, 2, Game::Units::SpawnType::Archer);
  auto* data = hero->get_component<Engine::Core::CommanderComponent>();
  data->fpv_controlled = true;
  auto* attack = hero->add_component<Engine::Core::AttackComponent>();
  attack->can_melee = true;
  const auto strike = [&](float multiplier) {
    return Game::Systems::Combat::resolve_commander_action_hit(
        &world,
        {.contact = {.attacker_id = hero->get_id(),
                     .target_id = enemy->get_id(),
                     .weapon_family =
                         Game::Systems::CombatActions::WeaponFamily::Sword},
         .damage_profile = {.base_multiplier = multiplier}});
  };
  attack->melee_damage = 0;
  EXPECT_FALSE(strike(1.0F).applied());
  attack->melee_damage = 20;
  EXPECT_FALSE(strike(0.0F).applied());
  EXPECT_EQ(data->progression.experience(), 0);
  EXPECT_TRUE(strike(1.0F).applied());
  EXPECT_GT(data->progression.experience(), 0);
}

TEST_F(RpgBlowRulesTest, ShieldDrillLetsThePlayerHoldAgainstMorePressure) {
  Engine::Core::World world;
  auto* hero = make_fighter(world);
  auto* enemy = make_unit(world, 0.0F, 1.5F, 2, Game::Units::SpawnType::Swordsman);
  auto* data = hero->get_component<Engine::Core::CommanderComponent>();
  data->fpv_controlled = true;
  data->progression.earn(40);
  ASSERT_TRUE(data->progression.learn("guard"));
  hero->add_component<Engine::Core::CommanderGuardComponent>()->active = true;
  const auto hit = deal_damage_to_rpg_commander(
      &world, hero, 30, enemy->get_id(), {.guard_pressure = 25.0F});
  EXPECT_TRUE(hit.blocked());
  EXPECT_FLOAT_EQ(data->posture, 20.0F);
  data->fpv_controlled = false;
  (void)deal_damage_to_rpg_commander(
      &world, hero, 30, enemy->get_id(), {.guard_pressure = 25.0F});
  EXPECT_FLOAT_EQ(data->posture, 45.0F);
}

TEST_F(RpgBlowRulesTest, AShieldTurnsAnOrdinaryBlowFromTheFront) {
  struct Case {
    const char* name;
    Game::Units::SpawnType target;
    float attacker_z;
    float guard_pressure;
    bool target_open;
    bool expect_turned;
  };
  const Case cases[] = {
      {"light blow, front, shield",
       Game::Units::SpawnType::Swordsman,
       1.5F,
       12.0F,
       false,
       true},
      {"light blow from behind",
       Game::Units::SpawnType::Swordsman,
       -1.5F,
       12.0F,
       false,
       false},
      {"heavy blow, front",
       Game::Units::SpawnType::Swordsman,
       1.5F,
       28.0F,
       false,
       false},
      {"light blow, man caught open",
       Game::Units::SpawnType::Swordsman,
       1.5F,
       12.0F,
       true,
       false},
      {"light blow, no shield",
       Game::Units::SpawnType::Archer,
       1.5F,
       12.0F,
       false,
       false},
  };
  for (auto const& scenario : cases) {
    Engine::Core::World world;
    auto* target = make_unit(world, 0.0F, 0.0F, 2, scenario.target);
    auto* striker = make_unit(world,
                              0.0F,
                              scenario.attacker_z,
                              1,
                              Game::Units::SpawnType::RomanVeteranConsul);
    auto* commander = striker->add_component<Engine::Core::CommanderComponent>();
    commander->combo_window_remaining = 0.0F;
    if (scenario.target_open) {
      target->add_component<Engine::Core::CommanderComponent>()
          ->punish_window_remaining = 1.0F;
    }
    auto const result =
        deal_commander_attack_damage(&world,
                                     target,
                                     100,
                                     striker->get_id(),
                                     {.guard_pressure = scenario.guard_pressure});
    EXPECT_EQ(result.blocked(), scenario.expect_turned) << scenario.name;
    auto const* feedback =
        striker->get_component<Engine::Core::RpgCommanderTargetComponent>();
    ASSERT_NE(feedback, nullptr);
    EXPECT_EQ(feedback->recent_hit_blocked, scenario.expect_turned) << scenario.name;
    EXPECT_EQ(result.critical, scenario.target_open) << scenario.name;
    EXPECT_EQ(feedback->recent_hit_critical, scenario.target_open) << scenario.name;
    if (scenario.expect_turned) {
      EXPECT_EQ(result.effective_damage, 40) << scenario.name;
    } else {
      EXPECT_GE(result.effective_damage, 100) << scenario.name;
    }
  }
}

TEST_F(RpgBlowRulesTest, AFrontFacingShieldCannotTurnACutBehindTheBody) {
  for (float const side : {1.0F, -1.0F}) {
    Engine::Core::World world;
    auto* target = make_unit(world, 0.0F, 0.0F, 2, Game::Units::SpawnType::Swordsman);
    auto* striker = make_fighter(world);
    striker->get_component<Engine::Core::TransformComponent>()->position.z = 1.5F;
    auto const result =
        deal_commander_attack_damage(&world,
                                     target,
                                     100,
                                     striker->get_id(),
                                     {.guard_pressure = 12.0F},
                                     std::nullopt,
                                     QVector3D(0.10F, 1.15F, side * 0.22F));
    EXPECT_EQ(result.blocked(), side > 0.0F);
  }
}

TEST_F(RpgBlowRulesTest, ShieldAndKillConfirmContactButADodgeDoesNot) {
  using namespace Engine::Core;
  World world;
  auto* target = make_fighter(world);
  auto* striker =
      make_unit(world, 0.0F, 1.5F, 2, Game::Units::SpawnType::CarthageSwordCommander);
  auto* player = striker->add_component<CommanderComponent>();
  player->fpv_controlled = true;
  auto* guard = target->add_component<CommanderGuardComponent>();
  guard->active = true;
  guard->damage_multiplier = 0.0F;
  auto strike = [&] {
    return deal_commander_attack_damage(&world, target, 12, striker->get_id());
  };
  auto const blocked = strike();
  EXPECT_TRUE(blocked.blocked());
  EXPECT_EQ(blocked.effective_damage, 0);
  auto const* feedback = striker->get_component<RpgCommanderTargetComponent>();
  ASSERT_NE(feedback, nullptr);
  EXPECT_EQ(feedback->hit_confirm_sequence, 1U);
  EXPECT_TRUE(feedback->recent_hit_blocked);
  EXPECT_FALSE(feedback->recent_hit_killed);
  EXPECT_FALSE(player->has_combo_contact());

  auto* health = target->get_component<RpgHealthComponent>();
  health->dodge_grace_remaining = 0.1F;
  EXPECT_TRUE(strike().dodged());
  EXPECT_EQ(feedback->hit_confirm_sequence, 1U);
  EXPECT_EQ(player->progression.experience(), 0);
  guard->active = false;
  health->dodge_grace_remaining = 0.0F;
  target->get_component<UnitComponent>()->health = 1;
  int bells = 0;
  Engine::Core::ScopedEventSubscription<Engine::Core::AudioCueEvent> const listener(
      [&bells](const Engine::Core::AudioCueEvent& event) {
        bells += event.cue_id == Game::Audio::Cue::k_build_unit_ready ? 1 : 0;
      });
  EXPECT_TRUE(strike().killed);
  EXPECT_EQ(bells, 1) << "a new level is heard once";

  EXPECT_EQ(feedback->hit_confirm_sequence, 2U);
  EXPECT_FALSE(feedback->recent_hit_blocked);
  EXPECT_TRUE(feedback->recent_hit_killed);
  EXPECT_EQ(player->progression.experience(), 40);
  EXPECT_EQ(player->progression.points(), 1);
  EXPECT_EQ(strike().effective_damage, 0);
  EXPECT_EQ(player->progression.experience(), 40);
}

TEST_F(RpgBlowRulesTest, ACrowdSwingsAtTheCommanderOneBeatAtATime) {
  Engine::Core::RpgEngagementComponent ring;
  ring.engagement_slots = {{.entity_id = 7, .pressing = true},
                           {.entity_id = 8, .pressing = true},
                           {.entity_id = 9, .pressing = false}};
  constexpr float k_beat = 0.75F;
  EXPECT_FALSE(ring.claim_swing(9, k_beat))
      << "a man the ring holds back does not swing";
  EXPECT_TRUE(ring.claim_swing(7, k_beat));
  EXPECT_FALSE(ring.claim_swing(8, k_beat)) << "two blows must not land as one";
  ring.pressure_clock += k_beat;
  EXPECT_TRUE(ring.claim_swing(8, k_beat));
  EXPECT_FALSE(ring.claim_swing(7, k_beat));

  EXPECT_TRUE(ring.holds_back(9));
  EXPECT_FALSE(ring.holds_back(7));
  EXPECT_FALSE(ring.holds_back(42))
      << "a fighter outside the ring is not the ring's to place";
}

// A blow is traced from the clip its thrower is drawn with. A man who walked
// through his own swing would be drawn walking while the blow landed.
TEST_F(RpgBlowRulesTest, ALoneManStandsThroughABlowThePlayerCanSee) {
  using Game::Systems::classify_movement_gate;
  using Game::Systems::MovementGate;
  Engine::Core::World world;
  auto* player = make_fighter(world);
  player->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
  auto* bystander = make_unit(world, 3.0F, 0.0F, 1, Game::Units::SpawnType::Swordsman);
  auto* soldier = make_unit(world, 0.0F, 1.0F, 2, Game::Units::SpawnType::Swordsman);
  soldier->get_component<Engine::Core::UnitComponent>()
      ->render_individuals_per_unit_override = 1;

  auto* action = soldier->add_component<Engine::Core::RpgCommanderActionComponent>();
  action->combat_action_id = static_cast<std::uint8_t>(
      Game::Systems::CombatActions::CombatActionId::RtsSwordStrike);
  action->action_running = true;
  action->active_target_id = player->get_id();
  EXPECT_EQ(classify_movement_gate(*soldier), MovementGate::MidBlow);

  action->active_target_id = bystander->get_id();
  EXPECT_EQ(classify_movement_gate(*soldier), MovementGate::RouteFollowing)
      << "a fight nobody watches from the ground keeps its own footwork";

  action->active_target_id = player->get_id();
  action->action_running = false;
  EXPECT_EQ(classify_movement_gate(*soldier), MovementGate::RouteFollowing)
      << "once the blow is over he is free to walk";

  action->action_running = true;
  soldier->get_component<Engine::Core::UnitComponent>()
      ->render_individuals_per_unit_override = 0;
  EXPECT_EQ(classify_movement_gate(*soldier), MovementGate::RouteFollowing)
      << "a troop is many men, and they do not all swing at once";
}

TEST_F(RpgBlowRulesTest, ABlowThatHasBegunIsThrownBeforeTheNextOneStarts) {
  using Game::Systems::CombatActions::CombatActionEventType;
  using Game::Systems::CombatActions::CombatActionId;
  Engine::Core::World world;
  auto* player = make_fighter(world);
  player->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
  auto* soldier = make_unit(world, 0.0F, 1.0F, 2, Game::Units::SpawnType::Swordsman);

  // Quicker than any overhead: the hands are ready again before the blade has
  // come down.
  constexpr float k_cooldown = 0.6F;
  bool threw_an_overhead = false;
  for (int blow = 0; blow < 4; ++blow) {
    Game::Systems::Combat::begin_rts_melee_action(world, soldier, player, 100);
    auto const* action =
        soldier->get_component<Engine::Core::RpgCommanderActionComponent>();
    ASSERT_NE(action, nullptr);
    auto const id = static_cast<CombatActionId>(action->combat_action_id);
    auto const* definition =
        Game::Systems::CombatActions::find_combat_action_definition(id);
    ASSERT_NE(definition, nullptr);
    threw_an_overhead = threw_an_overhead || id == CombatActionId::RtsHeavyOverhead;

    float const until_next =
        k_cooldown -
        Game::Systems::Combat::resolve_melee_swing_cadence(soldier, player, k_cooldown);
    float const weapon_has_passed =
        action->action_duration *
        Game::Systems::CombatActions::action_event_normalized_time(
            *definition, CombatActionEventType::WeaponTraceEnd, 0.0F);
    EXPECT_GE(until_next, weapon_has_passed)
        << "blow " << blow << " would be started again before it landed";
    EXPECT_GE(until_next, k_cooldown) << "nobody swings faster than his cooldown";
  }
  EXPECT_TRUE(threw_an_overhead)
      << "a swordsman throws an overhead once in four blows at a commander";
}

TEST_F(RpgBlowRulesTest, ABlowIsSeenFromTheGroundWhenThePlayerThrowsOrTakesIt) {
  using Game::Systems::CombatRules::blow_is_seen_from_the_ground;
  Engine::Core::World world;
  auto* player = make_fighter(world);
  player->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
  auto* rival = make_fighter(world);
  auto* soldier = make_unit(world, 0.0F, 1.0F, 2, Game::Units::SpawnType::Swordsman);

  EXPECT_TRUE(blow_is_seen_from_the_ground(player, soldier));
  EXPECT_TRUE(blow_is_seen_from_the_ground(soldier, player));
  EXPECT_FALSE(blow_is_seen_from_the_ground(rival, soldier))
      << "a commander the army view is running fights by the army's rules";
  EXPECT_FALSE(blow_is_seen_from_the_ground(soldier, nullptr));
}

} // namespace
