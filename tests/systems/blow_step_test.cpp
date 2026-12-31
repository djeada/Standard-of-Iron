#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

#include "game/core/component_combat.h"
#include "game/systems/combat_actions/blow_step.h"
#include "game/systems/combat_actions/combat_action_events.h"

namespace {

namespace CA = Game::Systems::CombatActions;

struct Stepped {
  std::vector<float> ticks;
  float gap_left{0.0F};
  // Where in the blow the last bit of way was covered.
  float arrived_at{0.0F};

  [[nodiscard]] auto length() const -> float {
    float sum = 0.0F;
    for (float const tick : ticks) {
      sum += tick;
    }
    return sum;
  }
  [[nodiscard]] auto fastest() const -> float {
    return *std::max_element(ticks.begin(), ticks.end());
  }
};

// Throws the blow once at a man `gap` beyond its reach, who gives ground at
// `retreating` metres a second.
auto throw_at(const CA::CombatActionDefinition& blow,
              float gap,
              float hertz = 60.0F,
              float retreating = 0.0F,
              float stretch = 0.0F) -> Stepped {
  Engine::Core::RpgCommanderActionComponent action;
  action.combat_action_id = static_cast<std::uint32_t>(blow.id);
  Stepped stepped{.ticks = {}, .gap_left = gap};
  float const dt = 1.0F / hertz;
  do {
    (void)CA::advance_combat_action_events(action, dt, blow);
    stepped.gap_left += retreating * dt;
    float const step = CA::step_into_blow(action, blow, stepped.gap_left, stretch);
    stepped.gap_left -= step;
    stepped.ticks.push_back(step);
    if (step > 1.0e-4F) {
      stepped.arrived_at = action.normalized_action_time;
    }
  } while (action.action_running);
  return stepped;
}

auto blows_that_close_in() -> std::vector<const CA::CombatActionDefinition*> {
  std::vector<const CA::CombatActionDefinition*> blows;
  for (auto const& blow : CA::all_combat_action_definitions()) {
    if (blow.step > 0.0F) {
      blows.push_back(&blow);
    }
  }
  return blows;
}

} // namespace

TEST(BlowStep, HeSetsOffFromRestAndIsThereAsTheWeaponComesThrough) {
  auto const blows = blows_that_close_in();
  ASSERT_GE(blows.size(), 15U);
  for (auto const* blow : blows) {
    SCOPED_TRACE(static_cast<int>(blow->id));
    auto const timing = CA::action_timing(*blow);
    auto const run = throw_at(*blow, blow->step);

    EXPECT_NEAR(run.gap_left, 0.0F, 1.0e-3F);
    EXPECT_LT(run.ticks.front(), run.fastest() * 0.35F) << "he shot off from a stand";
    EXPECT_GT(run.arrived_at, timing.strike);
    EXPECT_LT(run.arrived_at, timing.strike_end);
    // No tick is much faster than the one before: that is what reads as a jerk.
    for (std::size_t i = 1; i < run.ticks.size(); ++i) {
      EXPECT_LT(run.ticks[i] - run.ticks[i - 1], run.fastest() * 0.40F) << "tick " << i;
    }
  }
}

TEST(BlowStep, AManWhoGivesGroundIsStillReached) {
  for (auto const* blow : blows_that_close_in()) {
    SCOPED_TRACE(static_cast<int>(blow->id));
    auto const run = throw_at(*blow, blow->step * 0.5F, 60.0F, 0.6F, 1.2F);
    float const after = (blow->duration_seconds * (1.0F - run.arrived_at)) + 0.02F;
    EXPECT_LT(run.gap_left, 0.6F * after + 0.03F)
        << "only the ground he gives once the step is over is out of reach";
  }
}

TEST(BlowStep, AManInReachIsStruckFromWhereHeStands) {
  for (auto const* blow : blows_that_close_in()) {
    SCOPED_TRACE(static_cast<int>(blow->id));
    EXPECT_FLOAT_EQ(throw_at(*blow, 0.0F).length(), 0.0F);
    EXPECT_FLOAT_EQ(throw_at(*blow, -0.3F).length(), 0.0F);
  }
}

TEST(BlowStep, ItReachesOutNoFurtherThanItsLengthAndTheStretchForAMan) {
  for (auto const* blow : blows_that_close_in()) {
    SCOPED_TRACE(static_cast<int>(blow->id));
    EXPECT_NEAR(throw_at(*blow, CA::k_open_ground).length(), blow->step, 1.0e-3F);
    EXPECT_NEAR(
        throw_at(*blow, 20.0F, 60.0F, 0.0F, 1.2F).length(), blow->step + 1.2F, 1.0e-3F);
  }
}

TEST(BlowStep, HisFeetArePlantedWhileTheWeaponComesThroughAndFreeAfterwards) {
  auto const* cut =
      CA::find_combat_action_definition(CA::CombatActionId::RpgSwordSlashLeft);
  ASSERT_NE(cut, nullptr);
  auto const timing = CA::action_timing(*cut);
  Engine::Core::RpgCommanderActionComponent action;
  action.combat_action_id = static_cast<std::uint32_t>(cut->id);
  auto const at = [&action](float phase) {
    action.normalized_action_time = phase;
    return CA::planted_in_blow(&action);
  };
  EXPECT_FLOAT_EQ(CA::planted_in_blow(nullptr), 0.0F);
  EXPECT_FLOAT_EQ(at(0.5F), 0.0F) << "nothing is being struck";

  action.action_running = true;
  EXPECT_FLOAT_EQ(at(0.0F), 0.0F) << "he can still walk into the wind-up";
  EXPECT_FLOAT_EQ(at(0.5F * (timing.strike + timing.strike_end)), 1.0F);
  EXPECT_FLOAT_EQ(at(timing.recovery), 1.0F);
  EXPECT_FLOAT_EQ(at(timing.exit_safe), 0.0F);
}

TEST(BlowStep, ItIsTheSameStepAtEveryTickRate) {
  auto const* cut =
      CA::find_combat_action_definition(CA::CombatActionId::RpgSwordSlashLeft);
  ASSERT_NE(cut, nullptr);
  float const at_sixty = throw_at(*cut, CA::k_open_ground, 60.0F).length();
  for (float const hertz : {30.0F, 120.0F, 144.0F}) {
    EXPECT_NEAR(throw_at(*cut, CA::k_open_ground, hertz).length(), at_sixty, 1.0e-3F)
        << hertz;
  }
}
