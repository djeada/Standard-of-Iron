#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <set>

#include "game/wildlife/wildlife_species.h"
#include "render/creature/wildlife/wildlife_breed.h"
#include "render/entity/wildlife/sheep_slapstick.h"
#include "render/entity/wildlife/wildlife_draw_state.h"
#include "render/entity/wildlife/wildlife_renderer.h"

namespace {

using Render::Creature::AnimationStateId;
using Render::GL::Wildlife::DrawState;
using Render::GL::Wildlife::GaitThresholds;
using Render::GL::Wildlife::GaitTier;
using Render::GL::Wildlife::resolve_wildlife_clip;

constexpr auto k_sheep = Render::Creature::Pipeline::CreatureKind::Sheep;
constexpr auto k_wolf = Render::Creature::Pipeline::CreatureKind::Wolf;
constexpr auto k_monkey = Render::Creature::Pipeline::CreatureKind::Monkey;

TEST(WildlifeClipSelection, ABitingWolfThatIsStillRunningKeepsRunning) {
  DrawState state;
  state.behavior = Game::Wildlife::Behavior::Stalk;
  state.bite_progress = 0.2F;

  EXPECT_EQ(resolve_wildlife_clip(k_wolf, state, GaitTier::Run), AnimationStateId::Run);
  EXPECT_EQ(resolve_wildlife_clip(k_wolf, state, GaitTier::Stand),
            AnimationStateId::AttackMelee);
}

TEST(WildlifeClipSelection, AStartledSheepThatIsBoltingKeepsRunning) {
  DrawState state;
  state.behavior = Game::Wildlife::Behavior::Flee;
  state.alert = true;
  state.flinch_progress = 0.3F;

  EXPECT_EQ(resolve_wildlife_clip(k_sheep, state, GaitTier::Run),
            AnimationStateId::Run);
  EXPECT_EQ(resolve_wildlife_clip(k_sheep, state, GaitTier::Walk),
            AnimationStateId::Walk);
  EXPECT_EQ(resolve_wildlife_clip(k_sheep, state, GaitTier::Stand),
            AnimationStateId::WildlifeStartle);
}

TEST(WildlifeClipSelection, DeathOutranksEverySpeed) {
  DrawState wolf;
  wolf.bite_progress = 0.5F;
  wolf.death_progress = 0.1F;
  EXPECT_EQ(resolve_wildlife_clip(k_wolf, wolf, GaitTier::Run), AnimationStateId::Die);
  wolf.dead = true;
  EXPECT_EQ(resolve_wildlife_clip(k_wolf, wolf, GaitTier::Run), AnimationStateId::Dead);

  DrawState sheep;
  sheep.flinch_progress = 0.5F;
  sheep.death_progress = 0.1F;
  EXPECT_EQ(resolve_wildlife_clip(k_sheep, sheep, GaitTier::Run),
            AnimationStateId::Die);
  sheep.dead = true;
  EXPECT_EQ(resolve_wildlife_clip(k_sheep, sheep, GaitTier::Run),
            AnimationStateId::Dead);
}

TEST(WildlifeClipSelection, WolfReactsWithoutInterruptingACommittedBite) {
  DrawState state;
  state.flinch_progress = 0.1F;
  EXPECT_EQ(resolve_wildlife_clip(k_wolf, state, GaitTier::Stand),
            AnimationStateId::WildlifeStartle);
  state.bite_progress = 0.2F;
  EXPECT_EQ(resolve_wildlife_clip(k_wolf, state, GaitTier::Stand),
            AnimationStateId::AttackMelee);
}

TEST(WildlifeClipSelection, AGrazingSheepStillHoldsItsGrazePose) {
  DrawState state;
  state.grazing = true;
  EXPECT_EQ(resolve_wildlife_clip(k_sheep, state, GaitTier::Stand),
            AnimationStateId::Hold);
}

TEST(WildlifeLocomotion, FeetTrackDistanceDuringAccelerationAndStop) {
  using namespace Render::GL::Wildlife;
  DrawState state;
  state.seed = 0xA17001U;
  (void)gait_speed(state);
  float const first = gait_phase(state, 1.0F);
  state.time = 0.1F;
  state.distance = 0.2F;
  (void)gait_speed(state);
  float const moved = gait_phase(state, 1.0F);
  float const expected = first + 0.2F < 1.0F ? first + 0.2F : first - 0.8F;
  EXPECT_NEAR(moved, expected, 1.0e-5F);

  EXPECT_FLOAT_EQ(gait_phase(state, 1.0F), moved);
  state.time = 0.2F;
  EXPECT_GT(gait_speed(state), 0.0F);
  EXPECT_FLOAT_EQ(gait_phase(state, 1.0F), moved);
}

TEST(WildlifeLocomotion, LongFrameDoesNotInventRunningSpeed) {
  using namespace Render::GL::Wildlife;
  DrawState state;
  state.seed = 0xA17002U;
  (void)gait_speed(state);
  state.time = 1.0F;
  state.distance = 1.0F;
  EXPECT_LE(gait_speed(state), 1.0F);
}

TEST(WildlifeLocomotion, PruningKeepsTheNewestAnimalInALargeHerd) {
  using namespace Render::GL::Wildlife;
  DrawState state;
  state.time = 100.0F;
  for (std::uint32_t i = 0; i < 513U; ++i) {
    state.seed = 0xA18000U + i;
    (void)gait_speed(state);
  }
  auto const start = gait_phase(state, 1.0F);
  state.time += 0.1F;
  state.distance = 0.25F;
  EXPECT_GT(gait_speed(state), 0.0F);
  EXPECT_NEAR(gait_phase(state, 1.0F), std::fmod(start + 0.25F, 1.0F), 1.0e-5F);
}

TEST(WildlifeLocomotion, ReplayingResetsTheStrideLeanAndGrazingTimers) {
  using namespace Render::GL::Wildlife;
  DrawState state;
  state.seed = 0xA17004U;
  state.time = 10.0F;
  (void)gait_speed(state);
  (void)turn_lean(state);
  auto const start = gait_phase(state, 1.0F);
  state.time += 0.1F;
  state.distance = 0.4F;
  state.heading = 45.0F;
  (void)gait_speed(state);
  ASSERT_NE(gait_phase(state, 1.0F), start);
  ASSERT_NE(turn_lean(state), 0.0F);
  state.grazing = true;
  ASSERT_TRUE(grazing_latched(state, false));

  state.time = 0.0F;
  state.distance = 0.0F;
  state.heading = 0.0F;
  state.grazing = false;
  EXPECT_FLOAT_EQ(gait_speed(state), 0.0F);
  EXPECT_FLOAT_EQ(gait_phase(state, 1.0F), start);
  EXPECT_FLOAT_EQ(turn_lean(state), 0.0F);
  EXPECT_FALSE(grazing_latched(state, false));
}

TEST(WildlifeLocomotion, AStoppedWolfShowsItsBiteWindupImmediately) {
  using namespace Render::GL::Wildlife;
  DrawState state;
  state.seed = 0xA17003U;
  (void)gait_speed(state);
  state.time = 0.1F;
  state.distance = 0.4F;
  EXPECT_GT(gait_speed(state), 0.5F);
  (void)gait_phase(state, 1.0F);
  state.time = 0.2F;
  state.bite_progress = 0.01F;
  float const speed = gait_speed(state);
  auto const tier = resolve_gait_tier(state, speed / 4.6F, GaitThresholds{});
  EXPECT_EQ(tier, GaitTier::Stand);
  EXPECT_EQ(resolve_wildlife_clip(k_wolf, state, tier), AnimationStateId::AttackMelee);
}

TEST(WildlifeClipSelection, SettledAnimalsRestCallAndForage) {
  using Game::Wildlife::Behavior;
  DrawState state;
  state.behavior = Behavior::Rest;
  for (auto const kind : {k_sheep, k_wolf, k_monkey}) {
    EXPECT_EQ(resolve_wildlife_clip(kind, state, GaitTier::Stand),
              AnimationStateId::WildlifeRest);
    EXPECT_EQ(resolve_wildlife_clip(kind, state, GaitTier::Run), AnimationStateId::Run)
        << "legs that are moving win over an order to lie down";
  }
  state.behavior = Behavior::Call;
  EXPECT_EQ(resolve_wildlife_clip(k_wolf, state, GaitTier::Stand),
            AnimationStateId::WildlifeCall);
  EXPECT_EQ(resolve_wildlife_clip(k_monkey, state, GaitTier::Stand),
            AnimationStateId::WildlifeCall);
  state.behavior = Behavior::Graze;
  state.grazing = true;
  EXPECT_EQ(resolve_wildlife_clip(k_monkey, state, GaitTier::Stand),
            AnimationStateId::Hold);
}

TEST(WildlifeClipSelection, MonkeysSettlingTogetherKeepDifferentRhythms) {
  using namespace Render::GL::Wildlife;
  auto const& breed = Render::Wildlife::k_monkey_breed;
  auto const* feed = breed.clip(AnimationStateId::Hold);
  auto const* idle = breed.clip(AnimationStateId::Idle);
  auto const* startled = breed.clip(AnimationStateId::WildlifeStartle);
  ASSERT_NE(feed, nullptr);
  ASSERT_NE(idle, nullptr);
  ASSERT_NE(startled, nullptr);
  std::set<int> starts;
  std::set<int> speeds;
  std::set<float> hands;
  for (std::uint32_t i = 0; i < 10; ++i) {
    DrawState state;
    state.seed = 0xA17700U + i;
    (void)gait_speed(state);
    (void)resolve_wildlife_phase(k_monkey, state, *idle);
    auto const first = resolve_wildlife_phase(k_monkey, state, *feed);
    EXPECT_TRUE(first == 0.0F || first == 0.5F);
    hands.insert(first);
    state.time += 0.10F;
    (void)gait_speed(state);
    float const advance = resolve_wildlife_phase(k_monkey, state, *feed) - first;
    speeds.insert(static_cast<int>(advance * 10000.0F));
    starts.insert(
        static_cast<int>(resolve_wildlife_phase(k_monkey, state, *idle) * 100.0F));
    state.flinch_progress = 0.41F;
    EXPECT_FLOAT_EQ(resolve_wildlife_phase(k_monkey, state, *startled), 0.41F);
  }
  EXPECT_EQ(hands.size(), 2U);
  EXPECT_GE(speeds.size(), 5U);
  EXPECT_GE(starts.size(), 7U);
}

TEST(WildlifeLocomotion, SmallerAnimalsNeedMoreStepsToCoverTheSameGround) {
  using namespace Render::GL::Wildlife;
  auto const check = [](const Render::Wildlife::Breed& breed, float size_spread) {
    auto const* walk = breed.clip(AnimationStateId::Walk);
    ASSERT_NE(walk, nullptr);
    ASSERT_NE(walk->gait, nullptr);
    float shortest = 1.0F;
    float longest = 0.0F;
    for (std::uint32_t i = 0; i < 10; ++i) {
      DrawState state;
      state.seed = 0xA17800U + i;
      (void)gait_speed(state);
      float const start = resolve_wildlife_phase(breed.kind, state, *walk);
      state.time += 0.1F;
      state.distance = 0.25F * Render::Wildlife::gait_advance(*walk->gait);
      (void)gait_speed(state);
      float const finish = resolve_wildlife_phase(breed.kind, state, *walk);
      float const progress = finish - start + (finish < start ? 1.0F : 0.0F);
      float const size = 1.0F + size_spread * (hash_unit_float(state.seed, 5U) - 0.5F);
      EXPECT_NEAR(progress * size, 0.25F, 1.0e-5F);
      shortest = std::min(shortest, progress);
      longest = std::max(longest, progress);
    }
    EXPECT_GT(longest - shortest, 0.1F * size_spread);
  };
  check(Render::Wildlife::k_monkey_breed, 0.26F);
  check(Render::Wildlife::k_sheep_breed, 0.10F);
  check(Render::Wildlife::k_wolf_breed, 0.08F);
}

TEST(WildlifeClipSelection, AMonkeyBoundsWhereASheepTrots) {
  DrawState const state;
  EXPECT_EQ(resolve_wildlife_clip(k_sheep, state, GaitTier::Trot),
            AnimationStateId::WildlifeTrot);
  EXPECT_EQ(resolve_wildlife_clip(k_monkey, state, GaitTier::Trot),
            AnimationStateId::Run);
}

TEST(WildlifeLocomotion, ARunningAnimalLeansIntoItsTurn) {
  using namespace Render::GL::Wildlife;
  auto const lean_after =
      [](std::uint32_t seed, float degrees_per_second, float speed) {
        DrawState state;
        state.seed = seed;
        float lean = 0.0F;
        for (int frame = 0; frame < 60; ++frame) {
          state.time = static_cast<float>(frame) / 60.0F;
          state.distance = speed * state.time;
          state.heading = degrees_per_second * state.time;
          (void)gait_speed(state);
          lean = turn_lean(state);
        }
        return lean;
      };
  float const left = lean_after(0xA17010U, 90.0F, 4.0F);
  float const right = lean_after(0xA17011U, -90.0F, 4.0F);
  EXPECT_GT(std::abs(left), 3.0F);
  EXPECT_NEAR(left, -right, 0.01F);
  EXPECT_LT(std::abs(lean_after(0xA17012U, 90.0F, 0.0F)), 0.01F)
      << "nothing to balance against when it pivots on the spot";
}

TEST(WildlifeLocomotion, ChangingGaitsKeepsBothStridesInStepAcrossWrapAndReversal) {
  using namespace Render::GL::Wildlife;
  auto const& wolf = Render::Wildlife::k_wolf_breed;
  auto const* stalk = wolf.clip(AnimationStateId::Hold);
  auto const* trot = wolf.clip(AnimationStateId::WildlifeTrot);
  ASSERT_NE(stalk, nullptr);
  ASSERT_NE(trot, nullptr);
  DrawState state;
  state.seed = 0xA17007U;
  (void)resolve_clip_transition(state, *stalk, 0.9F);
  state.time = 0.01F;
  auto const first = resolve_clip_transition(state, *trot, 0.95F);
  EXPECT_EQ(first.outgoing, AnimationStateId::Hold);
  EXPECT_FLOAT_EQ(first.phase, 0.95F);
  EXPECT_FLOAT_EQ(first.weight, 1.0F);
  state.time += 0.06F;
  auto const fading = resolve_clip_transition(state, *trot, 0.1F);
  EXPECT_FLOAT_EQ(fading.phase, 0.1F);
  EXPECT_GT(fading.weight, 0.5F);
  EXPECT_LT(fading.weight, 1.0F);
  auto const back = resolve_clip_transition(state, *stalk, 0.1F);
  EXPECT_EQ(back.outgoing, AnimationStateId::WildlifeTrot);
  EXPECT_FLOAT_EQ(back.phase, 0.1F);
  EXPECT_NEAR(back.weight + fading.weight, 1.0F, 1.0e-5F);
  state.time += 0.07F;
  EXPECT_FLOAT_EQ(resolve_clip_transition(state, *stalk, 0.2F).weight, 0.0F);
}

TEST(WildlifeLocomotion, SheepGrazeDoesNotFollowTheStrideClock) {
  using namespace Render::GL::Wildlife;
  auto const& sheep = Render::Wildlife::k_sheep_breed;
  auto const* graze = sheep.clip(AnimationStateId::Hold);
  auto const* walk = sheep.clip(AnimationStateId::Walk);
  ASSERT_NE(graze, nullptr);
  ASSERT_NE(walk, nullptr);
  DrawState state;
  state.seed = 0xA17008U;
  (void)resolve_clip_transition(state, *graze, 0.35F);
  state.time += 0.05F;
  auto const transition = resolve_clip_transition(state, *walk, 0.8F);
  EXPECT_EQ(transition.outgoing, AnimationStateId::Hold);
  EXPECT_FLOAT_EQ(transition.phase, 0.35F);

  auto const* trot = sheep.clip(AnimationStateId::WildlifeTrot);
  ASSERT_NE(trot, nullptr);
  state.time += 0.05F;
  auto const before = resolve_clip_transition(state, *walk, 0.9F);
  auto const faster = resolve_clip_transition(state, *trot, 0.9F);
  EXPECT_EQ(faster.outgoing, AnimationStateId::Hold);
  EXPECT_FLOAT_EQ(faster.phase, 0.35F);
  EXPECT_FLOAT_EQ(faster.weight, before.weight);
  state.time += 0.18F;
  EXPECT_FLOAT_EQ(resolve_clip_transition(state, *trot, 0.2F).weight, 0.0F);
}

TEST(WildlifeClipSelection, FlinchIsFullyVisibleBeforeItsPeak) {
  using namespace Render::GL::Wildlife;
  auto const& sheep = Render::Wildlife::k_sheep_breed;
  auto const* run = sheep.clip(AnimationStateId::Run);
  auto const* flinch = sheep.clip(AnimationStateId::WildlifeStartle);
  ASSERT_NE(run, nullptr);
  ASSERT_NE(flinch, nullptr);
  DrawState state;
  state.seed = 0xA17005U;
  (void)resolve_clip_transition(state, *run, 0.4F);
  state.time = 1.0F;
  auto transition = resolve_clip_transition(state, *flinch, 0.0F);
  EXPECT_FLOAT_EQ(transition.weight, 1.0F);
  EXPECT_FLOAT_EQ(transition.phase, 0.4F);
  state.time += 0.075F;
  transition = resolve_clip_transition(state, *flinch, 0.14F);
  EXPECT_FLOAT_EQ(transition.weight, 0.0F);
}

TEST(WildlifeClipSelection, ReplayingAScenarioDoesNotBlendFromItsPreviousDeath) {
  using namespace Render::GL::Wildlife;
  auto const& wolf = Render::Wildlife::k_wolf_breed;
  auto const* dead = wolf.clip(AnimationStateId::Dead);
  auto const* run = wolf.clip(AnimationStateId::Run);
  ASSERT_NE(dead, nullptr);
  ASSERT_NE(run, nullptr);
  DrawState state;
  state.seed = 0xA17006U;
  state.time = 10.0F;
  (void)resolve_clip_transition(state, *dead, 1.0F);
  state.time = 0.0F;
  EXPECT_FLOAT_EQ(resolve_clip_transition(state, *run, 0.0F).weight, 0.0F);
}

} // namespace

namespace {

using Render::GL::Wildlife::plan_sheep_slapstick;
using Render::GL::Wildlife::sheep_wool_tuft;

TEST(SheepSlapstick, AGrazingSheepIsLeftAlone) {
  DrawState state;
  state.time = 3.0F;
  auto const gag = plan_sheep_slapstick(state);
  EXPECT_EQ(gag.stars, 0.0F);
  EXPECT_EQ(gag.sway_roll, 0.0F);
  EXPECT_LT(gag.poof_time, 0.0F);
}

TEST(SheepSlapstick, ASheepUnderTheMalletSwaysAndSeesStars) {
  DrawState state;
  state.dazed = 0.7F;
  float widest = 0.0F;
  for (int frame = 0; frame < 60; ++frame) {
    state.time = static_cast<float>(frame) / 30.0F;
    auto const gag = plan_sheep_slapstick(state);
    EXPECT_GT(gag.stars, 0.99F);
    widest = std::max(widest, std::abs(gag.sway_roll));
  }
  EXPECT_GT(widest, 5.0F) << "a dazed sheep should wobble visibly";
}

TEST(SheepSlapstick, TheStarsOutstayTheFallThenFade) {
  DrawState state;
  state.death_progress = 1.0F;
  state.dead = true;
  state.death_elapsed = 2.0F;
  auto const lying = plan_sheep_slapstick(state);
  EXPECT_GT(lying.stars, 0.99F);
  EXPECT_LT(lying.star_centre.y(), 0.5F) << "the halo follows the head down";

  state.death_elapsed = Render::GL::Wildlife::k_sheep_star_linger_seconds +
                        Render::GL::Wildlife::k_sheep_star_fade_seconds + 0.1F;
  EXPECT_EQ(plan_sheep_slapstick(state).stars, 0.0F);

  state.death_elapsed = 2.0F;
  state.sink_progress = 0.3F;
  EXPECT_EQ(plan_sheep_slapstick(state).stars, 0.0F) << "nothing over a sinking corpse";
}

TEST(SheepSlapstick, TheWoolBurstsOutAndFloatsAway) {
  DrawState state;
  state.death_progress = 0.1F;
  state.death_elapsed = 0.12F;
  auto const gag = plan_sheep_slapstick(state);
  ASSERT_GE(gag.poof_time, 0.0F);

  float spread = 0.0F;
  for (int i = 0; i < Render::GL::Wildlife::k_sheep_wool_tuft_count; ++i) {
    auto const early = sheep_wool_tuft(17U, i, 0.1F);
    auto const later = sheep_wool_tuft(17U, i, 0.8F);
    EXPECT_GT(later.radius, 0.0F);
    spread = std::max(spread, (later.position - early.position).length());
    EXPECT_EQ(
        sheep_wool_tuft(17U, i, Render::GL::Wildlife::k_sheep_wool_poof_seconds).radius,
        0.0F);
  }
  EXPECT_GT(spread, 0.15F);
}

} // namespace
