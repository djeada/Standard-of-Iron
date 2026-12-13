#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <numbers>

#include "core/component.h"
#include "core/entity.h"
#include "core/world.h"
#include "systems/building_collision_registry.h"
#include "systems/combat_actions/combat_action_definition.h"
#include "systems/combat_actions/weapon_trace.h"
#include "systems/combat_actions/weapon_trace_sampling.h"
#include "systems/navigation/nav_grid.h"
#include "systems/owner_registry.h"
#include "systems/rpg_combat_system/rpg_targeting.h"

namespace {

using Engine::Core::AttackComponent;
using Engine::Core::CommanderComponent;
using Engine::Core::Entity;
using Engine::Core::EntityID;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Engine::Core::World;
using namespace Game::Systems::CombatActions;
using Game::Systems::NavGrid;
using Game::Systems::OwnerRegistry;

class WeaponTraceTest : public ::testing::Test {
protected:
  void SetUp() override {
    world = std::make_unique<World>();
    OwnerRegistry::instance().clear();
    NavGrid::initialize(64, 64);
  }

  void TearDown() override { world.reset(); }

  auto make_commander(float x, float z) -> Entity* {
    auto* commander = world->create_entity();
    commander->add_component<TransformComponent>(x, 0.0F, z);
    auto* unit = commander->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
    unit->owner_id = 1;
    unit->render_individuals_per_unit_override = 1;
    commander->add_component<CommanderComponent>()->fpv_controlled = true;
    auto* attack = commander->add_component<AttackComponent>();
    attack->can_melee = true;
    attack->can_ranged = false;
    attack->preferred_mode = AttackComponent::CombatMode::Melee;
    attack->current_mode = AttackComponent::CombatMode::Melee;
    attack->melee_range = 1.8F;
    attack->melee_damage = 10;
    return commander;
  }

  auto make_enemy(float x, float z) -> Entity* {
    auto* enemy = world->create_entity();
    enemy->add_component<TransformComponent>(x, 0.0F, z);
    auto* unit = enemy->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
    unit->render_individuals_per_unit_override = 1;
    unit->owner_id = 2;
    return enemy;
  }

  static auto sword() -> const CombatActionDefinition& {
    return *find_combat_action_definition(CombatActionId::RpgSwordSlashLeft);
  }

  static auto spear() -> const CombatActionDefinition& {
    return *find_combat_action_definition(CombatActionId::RpgSpearThrust);
  }

  // The size the game draws its people at: well under the 1.8 m figure every
  // pose and weapon is authored for.
  static constexpr float k_drawn_scale = 0.62F;

  static void draw_at(Entity* body, float scale) {
    body->get_component<TransformComponent>()->scale = {scale, scale, scale};
  }

  struct SpearPoint {
    float forward{0.0F};
    float across{0.0F};
    float thickness{0.0F};
    // The furthest to the right any part of the weapon gets during the thrust.
    float widest{-1000.0F};
    // The stretch of the action in which the weapon can wound.
    WeaponTraceTimeSpan live{.previous_normalized_time = 1.0F,
                             .current_normalized_time = 0.0F};
  };

  // Where the point of a thrust gets to at its furthest, for a spearman
  // standing at the origin and facing down +z.
  static auto furthest_point_of_a_thrust(Entity& spearman) -> SpearPoint {
    SpearPoint point;
    for (float at = 0.0F; at < 1.0F; at += 0.02F) {
      auto const segment = sample_authored_weapon_trace_segment(
          spearman,
          spear(),
          {.previous_normalized_time = at, .current_normalized_time = at + 0.02F});
      if (!segment.valid) {
        continue;
      }
      point.live.previous_normalized_time =
          std::min(point.live.previous_normalized_time, at);
      point.live.current_normalized_time = at + 0.02F;
      point.widest = std::max({point.widest,
                               segment.previous_base.x(),
                               segment.previous_tip.x(),
                               segment.current_base.x(),
                               segment.current_tip.x()});
      if (segment.current_tip.z() > point.forward) {
        point.forward = segment.current_tip.z();
        point.across = segment.current_tip.x();
        point.thickness = segment.radius;
      }
    }
    return point;
  }

  std::unique_ptr<World> world;
};

TEST_F(WeaponTraceTest, TheAttackerFrameFollowsTheEntityYaw) {
  auto* commander = make_commander(2.0F, 3.0F);
  commander->get_component<TransformComponent>()->rotation.y = 90.0F;

  auto const frame = attacker_frame(*commander);
  ASSERT_TRUE(frame.valid);
  auto const ahead = to_world(frame, {0.0F, 0.5F, 1.0F});
  EXPECT_NEAR(ahead.x(), 3.0F, 1.0e-4F);
  EXPECT_NEAR(ahead.y(), 0.5F, 1.0e-4F);
  EXPECT_NEAR(ahead.z(), 3.0F, 1.0e-4F);
}

TEST_F(WeaponTraceTest, NormalizedOrFallsBackForDegenerateVectors) {
  auto const fallback = normalized_or({0.0F, 0.0F, 0.0F}, {0.0F, 2.0F, 0.0F});
  EXPECT_NEAR(fallback.y(), 1.0F, 1.0e-5F);
  auto const both_zero = normalized_or({0.0F, 0.0F, 0.0F}, {0.0F, 0.0F, 0.0F});
  EXPECT_NEAR(both_zero.z(), 1.0F, 1.0e-5F);
  EXPECT_NEAR(
      normalized_or({3.0F, 0.0F, 4.0F}, {0.0F, 1.0F, 0.0F}).length(), 1.0F, 1.0e-5F);
}

TEST_F(WeaponTraceTest, NoSegmentBeforeOrAfterTheTraceWindow) {
  auto* commander = make_commander(0.0F, 0.0F);
  EXPECT_FALSE(sample_authored_weapon_trace_segment(
                   *commander,
                   sword(),
                   {.previous_normalized_time = 0.0F, .current_normalized_time = 0.05F})
                   .valid);
  EXPECT_FALSE(sample_authored_weapon_trace_segment(
                   *commander,
                   sword(),
                   {.previous_normalized_time = 0.98F, .current_normalized_time = 1.0F})
                   .valid);
}

TEST_F(WeaponTraceTest, SegmentInsideTheWindowSitsInFrontOfTheAttacker) {
  auto* commander = make_commander(0.0F, 0.0F);
  auto const segment = sample_authored_weapon_trace_segment(
      *commander,
      sword(),
      {.previous_normalized_time = 0.44F, .current_normalized_time = 0.52F});
  ASSERT_TRUE(segment.valid);
  EXPECT_NE(segment.source, WeaponTraceSegmentSource::None);
  EXPECT_GE(segment.radius, 0.04F);
  EXPECT_GT((segment.current_tip - segment.current_base).length(), 0.1F);
}

TEST_F(WeaponTraceTest, SamplingTheSameSpanTwiceIsIdentical) {
  auto* commander = make_commander(0.0F, 0.0F);
  WeaponTraceTimeSpan const span{.previous_normalized_time = 0.44F,
                                 .current_normalized_time = 0.52F};
  auto const a = sample_authored_weapon_trace_segment(*commander, sword(), span);
  auto const b = sample_authored_weapon_trace_segment(*commander, sword(), span);
  ASSERT_TRUE(a.valid);
  EXPECT_EQ(a.current_tip, b.current_tip);
  EXPECT_EQ(a.previous_base, b.previous_base);
}

TEST_F(WeaponTraceTest, AnInvertedSpanCollapsesToTheCurrentInstant) {
  auto* commander = make_commander(0.0F, 0.0F);
  auto const segment = sample_authored_weapon_trace_segment(
      *commander,
      sword(),
      {.previous_normalized_time = 0.52F, .current_normalized_time = 0.44F});
  ASSERT_TRUE(segment.valid);
  EXPECT_EQ(segment.previous_tip, segment.current_tip);
  EXPECT_EQ(segment.previous_base, segment.current_base);
}

TEST_F(WeaponTraceTest, StaticContactFindsAnEnemyInFrontOnly) {
  auto* commander = make_commander(0.0F, 0.0F);
  auto* front = make_enemy(0.0F, 1.2F);
  auto* behind = make_enemy(0.0F, -1.2F);

  auto const contact = find_weapon_trace_contact(*world, *commander, sword());
  EXPECT_EQ(contact.attacker_id, commander->get_id());
  EXPECT_EQ(contact.target_id, front->get_id());
  EXPECT_GT(contact.local_forward, 0.0F);

  std::array<EntityID, 1> const ignored{front->get_id()};
  auto const rest =
      find_weapon_trace_contact(*world, *commander, sword(), behind->get_id(), ignored);
  EXPECT_EQ(rest.target_id, 0U);
}

TEST_F(WeaponTraceTest, TheNearerEnemyWinsAndAHintCanOverrideIt) {
  auto* commander = make_commander(0.0F, 0.0F);
  auto* near_enemy = make_enemy(0.0F, 1.0F);
  auto* far_enemy = make_enemy(0.0F, 1.03F);

  auto const plain = find_weapon_trace_contact(*world, *commander, sword());
  EXPECT_EQ(plain.target_id, near_enemy->get_id());

  auto const hinted =
      find_weapon_trace_contact(*world, *commander, sword(), far_enemy->get_id());
  EXPECT_EQ(hinted.target_id, far_enemy->get_id());
}

TEST_F(WeaponTraceTest, IgnoredSoldierSlotsAreSkipped) {
  auto* commander = make_commander(0.0F, 0.0F);
  auto* enemy = make_enemy(0.0F, 1.2F);

  auto const first = find_weapon_trace_contact(*world, *commander, sword());
  ASSERT_EQ(first.target_id, enemy->get_id());

  std::array<WeaponTraceIgnoredTarget, 1> const ignored_slots{
      WeaponTraceIgnoredTarget{first.target_id, first.target_soldier_slot}};
  auto const second = find_weapon_trace_contact(
      *world,
      *commander,
      sword(),
      0,
      {},
      std::span<const WeaponTraceIgnoredTarget>{ignored_slots});
  EXPECT_EQ(second.target_id, 0U);
}

TEST_F(WeaponTraceTest, AnAttackerWithoutAUnitFindsNothing) {
  auto* bare = world->create_entity();
  bare->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  make_enemy(0.0F, 1.0F);

  auto const contact = find_weapon_trace_contact(*world, *bare, sword());
  EXPECT_EQ(contact.attacker_id, bare->get_id());
  EXPECT_EQ(contact.target_id, 0U);
}

TEST_F(WeaponTraceTest, TheSweptSearchAgreesWithTheStaticOneOutsideTheWindow) {
  auto* commander = make_commander(0.0F, 0.0F);
  auto* enemy = make_enemy(0.0F, 1.2F);

  auto const swept = find_weapon_trace_contact(
      *world,
      *commander,
      sword(),
      {.previous_normalized_time = 0.0F, .current_normalized_time = 0.02F});
  EXPECT_EQ(swept.target_id, enemy->get_id());
}

TEST_F(WeaponTraceTest, ALongSweptSpanIsSlicedAndStillFindsTheEnemy) {
  auto* commander = make_commander(0.0F, 0.0F);
  auto* enemy = make_enemy(0.0F, 1.2F);

  auto const contact = find_weapon_trace_contact(
      *world,
      *commander,
      sword(),
      {.previous_normalized_time = 0.0F, .current_normalized_time = 0.5F});
  EXPECT_EQ(contact.target_id, enemy->get_id());
}

TEST_F(WeaponTraceTest, TheSweptContactReportsTipSpeedInsideTheWindow) {
  auto* commander = make_commander(0.0F, 0.0F);
  auto* enemy = make_enemy(0.0F, 1.2F);
  WeaponTraceTimeSpan const span{.previous_normalized_time = 0.44F,
                                 .current_normalized_time = 0.46F};

  auto const segment = sample_authored_weapon_trace_segment(*commander, sword(), span);
  ASSERT_TRUE(segment.valid);
  auto const contact = find_weapon_trace_contact(*world, *commander, sword(), span);
  if (contact.target_id != 0) {
    EXPECT_EQ(contact.target_id, enemy->get_id());
    EXPECT_GE(contact.contact_speed, 0.0F);
    EXPECT_TRUE(std::isfinite(contact.contact_speed));
  }
}

// What the player sees is a small figure with a small spear. A blow that is
// traced with the full-size weapon lands on men the drawn point never reached.
TEST_F(WeaponTraceTest, TheTracedWeaponIsTheSizeTheBodyIsDrawn) {
  auto* authored = make_commander(0.0F, 0.0F);
  auto* drawn = make_commander(0.0F, 0.0F);
  draw_at(drawn, k_drawn_scale);

  auto const full = furthest_point_of_a_thrust(*authored);
  auto const small = furthest_point_of_a_thrust(*drawn);
  ASSERT_GT(full.forward, 0.5F) << "the thrust has to go somewhere";
  EXPECT_NEAR(small.forward, full.forward * k_drawn_scale, 1.0e-3F);
  EXPECT_NEAR(small.across, full.across * k_drawn_scale, 1.0e-3F);
  EXPECT_NEAR(small.thickness, full.thickness * k_drawn_scale, 1.0e-4F);
}

TEST_F(WeaponTraceTest, ASpearThatStopsShortOfAManMissesHim) {
  auto* commander = make_commander(0.0F, 0.0F);
  draw_at(commander, k_drawn_scale);
  auto const point = furthest_point_of_a_thrust(*commander);
  float const mans_width = Game::Systems::RpgCombat::k_hurt_body_radius * k_drawn_scale;

  auto* out_of_reach =
      make_enemy(point.across, point.forward + point.thickness + mans_width + 0.15F);
  draw_at(out_of_reach, k_drawn_scale);
  EXPECT_EQ(
      find_weapon_trace_contact(*world, *commander, spear(), point.live).target_id, 0U)
      << "a hand's breadth of air between the point and the man is a miss";

  auto* in_reach = make_enemy(point.across, point.forward - 0.05F);
  draw_at(in_reach, k_drawn_scale);
  EXPECT_EQ(
      find_weapon_trace_contact(*world, *commander, spear(), point.live).target_id,
      in_reach->get_id());
}

TEST_F(WeaponTraceTest, AThrustPastAMansShoulderMissesHim) {
  auto* commander = make_commander(0.0F, 0.0F);
  draw_at(commander, k_drawn_scale);
  auto const point = furthest_point_of_a_thrust(*commander);
  float const mans_width = Game::Systems::RpgCombat::k_hurt_body_radius * k_drawn_scale;

  auto* beside = make_enemy(point.widest + point.thickness + mans_width + 0.12F,
                            point.forward * 0.85F);
  draw_at(beside, k_drawn_scale);
  EXPECT_EQ(
      find_weapon_trace_contact(*world, *commander, spear(), point.live).target_id, 0U)
      << "the point went by beside him";

  auto* in_the_way = make_enemy(point.across, point.forward - 0.05F);
  draw_at(in_the_way, k_drawn_scale);
  EXPECT_EQ(
      find_weapon_trace_contact(*world, *commander, spear(), point.live).target_id,
      in_the_way->get_id());
}

// Where a fighter has to stand, how far he lunges and how long an arc is drawn
// for his swing all ask how far his blow reaches. The answer is read off the
// same sweep that decides the blow, so none of them can drift from it.
TEST_F(WeaponTraceTest, AFightersReachIsHowFarHisBlowCarriesHisPoint) {
  auto* spearman = make_commander(0.0F, 0.0F);
  draw_at(spearman, k_drawn_scale);
  auto const point = furthest_point_of_a_thrust(*spearman);

  EXPECT_NEAR(drawn_reach(attacker_frame(*spearman), spear()), point.forward, 0.06F);
}

TEST_F(WeaponTraceTest, ReachFollowsTheSizeOfTheManAndTheLengthOfHisWeapon) {
  AttackerFrame man;
  man.valid = true;
  AttackerFrame small = man;
  small.scale = 0.5F;
  AttackerFrame long_spear = man;
  long_spear.weapon_longer = 0.40F;

  float const reach = drawn_reach(man, spear());
  ASSERT_GT(reach, 1.0F) << "a spear thrust reaches past arm's length";
  EXPECT_NEAR(drawn_reach(small, spear()), reach * 0.5F, 1.0e-4F);
  EXPECT_GT(drawn_reach(long_spear, spear()), reach + 0.25F);
  EXPECT_GT(reach, drawn_reach(man, sword())) << "a spear outreaches a sword";
}

TEST_F(WeaponTraceTest, AnActionThatSwingsNoWeaponReachesWhatItsCatalogueSays) {
  auto const* stomp = find_combat_action_definition(CombatActionId::RtsElephantStomp);
  ASSERT_NE(stomp, nullptr);
  AttackerFrame beast;
  beast.valid = true;
  beast.scale = 2.0F;
  EXPECT_FLOAT_EQ(drawn_reach(beast, *stomp), stomp->hit_shape.reach * 2.0F);
}

// The picture and the trace each used to keep a table of which clip goes with
// which action, and the tables disagreed. There is one answer now.
TEST(DrawnClipTest, EveryBlowWithASwordOrASpearIsDrawnWithAClip) {
  for (auto const& definition : all_combat_action_definitions()) {
    if (definition.weapon_family != WeaponFamily::Sword &&
        definition.weapon_family != WeaponFamily::Spear) {
      continue;
    }
    EXPECT_NE(drawn_clip(definition), Animation::k_unmapped_clip)
        << "action " << static_cast<int>(definition.id);
  }
}

TEST(DrawnClipTest, CommanderFollowUpsUseTheirOwnBakedMotion) {
  auto check = [](CombatActionId id, std::uint16_t clip) {
    auto const* definition = find_combat_action_definition(id);
    ASSERT_NE(definition, nullptr);
    EXPECT_EQ(drawn_clip(*definition), clip);
  };
  check(CombatActionId::CommanderSwordSpin, Animation::k_humanoid_rpg_sword_spin_clip);
  check(CombatActionId::CommanderSpearStepThrust,
        Animation::k_humanoid_rpg_spear_step_clip);
  check(CombatActionId::CommanderBowPowerShot,
        Animation::k_humanoid_rpg_bow_power_clip);
}

TEST(DrawnClipTest, AnActionsOwnClipWinsOverItsWeaponsDefault) {
  auto const* thrust = find_combat_action_definition(CombatActionId::RpgSpearThrust);
  auto const* routine = find_combat_action_definition(CombatActionId::RtsSpearThrust);
  auto const* cut = find_combat_action_definition(CombatActionId::RtsCommanderCut);
  ASSERT_NE(thrust, nullptr);
  ASSERT_NE(routine, nullptr);
  ASSERT_NE(cut, nullptr);

  EXPECT_EQ(drawn_clip(*thrust), Animation::k_humanoid_rpg_spear_thrust_clip);
  EXPECT_EQ(drawn_clip(*routine), Animation::k_humanoid_attack_spear_a_clip);
  EXPECT_EQ(drawn_clip(*cut), Animation::humanoid_sword_attack_clip(cut->sword_clip));
}

TEST(OpeningBlowTest, ACommanderOpensWithHisLightAttackAndASoldierWithHisRoutineOne) {
  EXPECT_EQ(opening_blow(WeaponFamily::Sword, true), CombatActionId::RpgSwordSlashLeft);
  EXPECT_EQ(opening_blow(WeaponFamily::Spear, true), CombatActionId::RpgSpearThrust);
  EXPECT_EQ(opening_blow(WeaponFamily::Sword, false), CombatActionId::RtsSwordStrike);
  EXPECT_EQ(opening_blow(WeaponFamily::Spear, false), CombatActionId::RtsSpearThrust);
}

} // namespace
