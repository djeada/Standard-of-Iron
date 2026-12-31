#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>

#include "core/component_combat.h"
#include "core/duellist.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/duel/duel_tactics.h"
#include "game/util/planar_math.h"

namespace {

namespace Duel = Game::Systems::Duel;
using Engine::Core::CombatAttackFamily;
using Engine::Core::DuelAnswer;
using Engine::Core::DuellistComponent;
using Engine::Core::DuelStance;
using Game::Systems::PlanarPoint;

constexpr std::array k_weapons{
    CombatAttackFamily::Spear, CombatAttackFamily::Sword, CombatAttackFamily::Bow};
constexpr std::uint32_t k_beats = 400U;

auto dice(std::uint32_t beat = 0U) -> Duel::Dice {
  return {7U, beat};
}

// How many of so many strokes he does something about, when each is the `pressed`th
// running.
auto answered(CombatAttackFamily weapon, int pressed) -> int {
  int answers = 0;
  for (std::uint32_t beat = 0; beat < k_beats; ++beat) {
    answers += Duel::answer_to_blow(
                   Duel::style_of(weapon, false), true, pressed, dice(beat)) !=
                       DuelAnswer::None
                   ? 1
                   : 0;
  }
  return answers;
}

} // namespace

TEST(DuelTacticsTest, SalutesAManWhoKeepsHisDistanceAndFightsOneWhoComesAtHim) {
  auto const& style = Duel::style_of(CombatAttackFamily::Sword, false);
  DuellistComponent at_his_mark{.stance = DuelStance::Entrance, .stance_left = 0.0F};
  DuellistComponent on_his_way{.stance = DuelStance::Entrance, .stance_left = 4.0F};
  DuellistComponent saluting{.stance = DuelStance::Salute, .stance_left = 1.0F};

  EXPECT_EQ(Duel::next_stance(style, on_his_way, {.distance = 18.0F}, dice()),
            std::nullopt);
  EXPECT_EQ(Duel::next_stance(style, at_his_mark, {.distance = 14.0F}, dice()),
            DuelStance::Salute);
  EXPECT_EQ(Duel::next_stance(style, saluting, {.distance = 14.0F}, dice()),
            std::nullopt);
  for (auto const& taken_by_surprise : {on_his_way, at_his_mark, saluting}) {
    EXPECT_EQ(Duel::next_stance(style, taken_by_surprise, {.distance = 1.5F}, dice()),
              DuelStance::Measure);
  }
}

TEST(DuelTacticsTest, ShutUpInAGateHeComesOutOfItBeforeHeFights) {
  auto const& style = Duel::style_of(CombatAttackFamily::Sword, false);
  Duel::Sight const in_the_gate{.distance = 1.5F, .reach = 1.2F, .hemmed_in = true};
  Duel::Sight const on_the_sand{.distance = 1.5F, .reach = 1.2F};
  DuellistComponent const coming_in{.stance = DuelStance::Entrance,
                                    .stance_left = 4.0F};
  EXPECT_EQ(Duel::next_stance(style, coming_in, in_the_gate, dice()), std::nullopt);
  EXPECT_EQ(Duel::next_stance(style, coming_in, on_the_sand, dice()),
            DuelStance::Measure);

  for (auto const stance :
       {DuelStance::Measure, DuelStance::Press, DuelStance::Recover}) {
    DuellistComponent const driven_back{
        .stance = stance, .stance_left = 1.0F, .beat = 9U};
    EXPECT_EQ(Duel::next_stance(style, driven_back, in_the_gate, dice()),
              DuelStance::Entrance);
    auto finishes_his_blow = in_the_gate;
    finishes_his_blow.striking = true;
    EXPECT_NE(Duel::next_stance(style, driven_back, finishes_his_blow, dice()),
              DuelStance::Entrance);
  }
  DuellistComponent const back_at_his_mark{
      .stance = DuelStance::Entrance, .stance_left = 0.0F, .beat = 9U};
  EXPECT_EQ(Duel::next_stance(style, back_at_his_mark, {.distance = 14.0F}, dice()),
            DuelStance::Measure)
      << "he salutes only once";
  DuellistComponent const out_of_the_gate{
      .stance = DuelStance::Entrance, .stance_left = 12.0F, .beat = 9U};
  EXPECT_EQ(Duel::next_stance(style, out_of_the_gate, {.distance = 14.0F}, dice()),
            DuelStance::Measure)
      << "out in the open again there is nothing to wait for";
}

TEST(DuelTacticsTest, GoesInFromHisMeasureAndNeverBreaksOffInTheMiddleOfABlow) {
  auto const& style = Duel::style_of(CombatAttackFamily::Spear, false);
  float const reach = 1.4F;
  float const measure = reach + style.measure;
  DuellistComponent const waited{.stance = DuelStance::Measure, .stance_left = 0.0F};
  EXPECT_EQ(
      Duel::next_stance(style, waited, {.distance = measure, .reach = reach}, dice()),
      DuelStance::Press);
  EXPECT_EQ(Duel::next_stance(
                style, waited, {.distance = measure + 5.0F, .reach = reach}, dice()),
            std::nullopt);

  DuellistComponent const has_struck{.stance = DuelStance::Press, .stance_left = 0.0F};
  EXPECT_EQ(Duel::next_stance(style,
                              has_struck,
                              {.distance = 1.0F, .reach = reach, .striking = true},
                              dice()),
            std::nullopt);
  EXPECT_EQ(
      Duel::next_stance(style, has_struck, {.distance = 1.0F, .reach = reach}, dice()),
      DuelStance::Recover);
}

TEST(DuelTacticsTest, HisShieldThrowsAStrokeBackAndTheTurnIsHis) {
  auto const& style = Duel::style_of(CombatAttackFamily::Spear, false);
  Duel::Sight const sight{.distance = 1.2F, .reach = 1.4F, .threw_him_back = true};
  for (auto const stance : {DuelStance::Measure, DuelStance::Recover}) {
    DuellistComponent const he{.stance = stance, .stance_left = 1.0F};
    EXPECT_EQ(Duel::next_stance(style, he, sight, dice()), DuelStance::Press);
  }
  DuellistComponent const at_it{.stance = DuelStance::Press, .stance_left = 1.0F};
  EXPECT_EQ(Duel::next_stance(style, at_it, sight, dice()), std::nullopt);
}

TEST(DuelTacticsTest, ThroughAManWhoNeverLetsUpHeBreaksWithAHeavyBlow) {
  using Intent = Engine::Core::CommanderCombatIntentType;
  Duel::Sight const sight{.distance = 1.0F, .reach = 1.4F};
  for (auto const weapon : {CombatAttackFamily::Spear, CombatAttackFamily::Sword}) {
    auto const& style = Duel::style_of(weapon, false);
    int heavies = 0;
    for (std::uint32_t beat = 0; beat < k_beats; ++beat) {
      DuellistComponent const at_peace{};
      DuellistComponent const hammered{.pressed = Duel::k_fed_up};
      heavies += Duel::next_blow(style, at_peace, sight, nullptr, false, dice(beat)) ==
                         Intent::Heavy
                     ? 1
                     : 0;
      ASSERT_EQ(Duel::next_blow(style, hammered, sight, nullptr, false, dice(beat)),
                Intent::Heavy);
    }
    EXPECT_GT(heavies, 0);
    EXPECT_LT(heavies, static_cast<int>(k_beats) / 2);
  }
}

TEST(DuelTacticsTest, AnArcherWhoIsCaughtDrawsHisBladeUntilHeHasRoomForTheBow) {
  EXPECT_FALSE(Duel::takes_to_the_blade(false, 4.0F));
  EXPECT_TRUE(Duel::takes_to_the_blade(false, 1.2F));
  bool const between = Duel::takes_to_the_blade(false, 2.5F);
  EXPECT_FALSE(between);
  EXPECT_TRUE(Duel::takes_to_the_blade(true, 2.5F))
      << "he would change weapons with every step his man takes";
  EXPECT_FALSE(Duel::takes_to_the_blade(true, 4.0F));

  auto const& at_range = Duel::style_of(CombatAttackFamily::Bow, true);
  auto const& up_close = Duel::style_of(CombatAttackFamily::Sword, true);
  EXPECT_GT(at_range.measure, up_close.measure);
  EXPECT_TRUE(up_close.cuts_and_leaps);
  EXPECT_FALSE(Duel::style_of(CombatAttackFamily::Sword, false).cuts_and_leaps);
}

TEST(DuelTacticsTest, SomeBlowsFindHimAndTheLongerHeIsPressedTheFewer) {
  for (auto const weapon : k_weapons) {
    SCOPED_TRACE(static_cast<int>(weapon));
    int const at_first = answered(weapon, 0);
    EXPECT_GT(at_first, static_cast<int>(k_beats) / 4)
        << "he stands there and lets himself be cut down";
    EXPECT_LT(at_first, static_cast<int>(k_beats) * 3 / 4)
        << "nothing the player does gets through";
    EXPECT_GT(answered(weapon, 3), at_first);
    EXPECT_GE(answered(weapon, 6), answered(weapon, 3));
  }
}

TEST(DuelTacticsTest, NobodyPutsAShieldInTheWayOfABlowNoShieldStops) {
  for (auto const weapon : k_weapons) {
    int leaps = 0;
    for (std::uint32_t beat = 0; beat < k_beats; ++beat) {
      auto const answer =
          Duel::answer_to_blow(Duel::style_of(weapon, false), false, 1, dice(beat));
      ASSERT_NE(answer, DuelAnswer::Guard);
      ASSERT_NE(answer, DuelAnswer::Parry);
      leaps += answer == DuelAnswer::Leap ? 1 : 0;
    }
    EXPECT_GT(leaps, 0);
  }
}

TEST(DuelTacticsTest, AManNearHisEndStopsBidingHisTime) {
  for (auto const weapon : k_weapons) {
    auto const& style = Duel::style_of(weapon, false);
    for (auto const stance : {DuelStance::Measure, DuelStance::Recover}) {
      EXPECT_LT(Duel::seconds_in(stance, style, 0.1F, dice(3)),
                Duel::seconds_in(stance, style, 1.0F, dice(3)));
    }
  }
}

TEST(DuelTacticsTest, HisFirstBlowCanBeReadAndTheNextOnesComeAtTheirOwnPace) {
  namespace CA = Game::Systems::CombatActions;
  auto const& style = Duel::style_of(CombatAttackFamily::Sword, false);
  for (auto const id : {CA::CombatActionId::RpgSwordSlashLeft,
                        CA::CombatActionId::RpgSwordOverhead,
                        CA::CombatActionId::RpgSpearThrust,
                        CA::CombatActionId::CommanderSpearGapCloser}) {
    auto const* blow = CA::find_combat_action_definition(id);
    ASSERT_NE(blow, nullptr);
    auto const timing = CA::action_timing(*blow);
    float const pace = Duel::windup_pace(style, *blow, 0.0F, 0);
    float const told = timing.strike * blow->duration_seconds / pace;
    EXPECT_GE(told, 0.45F) << "nobody can answer a blow he has not seen coming";
    EXPECT_LE(told, 1.3F);
    EXPECT_FLOAT_EQ(Duel::windup_pace(style, *blow, timing.strike, 0), 1.0F);
    EXPECT_FLOAT_EQ(Duel::windup_pace(style, *blow, 0.0F, 2), 1.0F);
  }
}

TEST(DuelTacticsTest, OnFootHeKeepsHisMeasureCirclesAndComesOffTheWall) {
  constexpr float k_pace = 2.0F;
  for (auto const weapon : k_weapons) {
    SCOPED_TRACE(static_cast<int>(weapon));
    auto const& style = Duel::style_of(weapon, false);
    DuellistComponent const circling{.stance = DuelStance::Measure};
    PlanarPoint const ahead{.x = 0.0F, .z = 1.0F};
    float const keeps = 1.2F + style.measure;
    auto const at = [&](float distance, PlanarPoint room = {}) {
      return Duel::footwork(
          style,
          circling,
          {.way = ahead, .distance = distance, .reach = 1.2F, .room = room},
          k_pace);
    };
    EXPECT_GT(at(keeps + 6.0F).z, 0.5F * k_pace);
    EXPECT_LT(at(keeps - 0.8F).z, 0.0F);
    EXPECT_GT(std::abs(at(keeps).x), 0.3F * k_pace);
    EXPECT_GT(at(keeps, {.x = 0.0F, .z = 1.0F}).z, at(keeps).z + (0.5F * k_pace));

    auto const leap = Duel::leap_direction(
        circling, {.way = ahead, .distance = 1.0F, .room = {.x = 0.0F, .z = 1.0F}});
    EXPECT_GT(leap.z, 0.0F) << "with a wall at his back he leaps along it, not into it";
    EXPECT_LT(Duel::leap_direction(circling, {.way = ahead, .distance = 1.0F}).z, 0.0F);
  }
}
