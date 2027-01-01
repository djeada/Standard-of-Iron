#include <cmath>
#include <gtest/gtest.h>

#include "animation/clip_manifest.h"
#include "animation/transition_manifest.h"
#include "render/creature/pipeline/humanoid_transition_continuity.h"

namespace {

using Render::Creature::AnimationStateId;
using Render::Creature::Pipeline::apply_humanoid_transition_continuity;
using Render::Creature::Pipeline::HumanoidAnimationSelection;
using Render::Creature::Pipeline::HumanoidTransitionFrame;
using Render::Creature::Pipeline::HumanoidTransitionMemory;

constexpr Render::Creature::ArchetypeId k_archetype = 1U;
constexpr float k_frame = 1.0F / 60.0F;

TEST(ClipFade, ReversingAnAsymmetricFadeSwapsItsVisibleWeights) {
  Animation::ClipFade fade;
  EXPECT_FALSE(fade.active());
  fade.start(0.4F);
  fade.advance(0.1F);
  float const before = fade.outgoing_weight();
  EXPECT_NEAR(before, 0.84375F, 1.0e-6F);
  fade.start(0.8F, true);
  EXPECT_NEAR(before + fade.outgoing_weight(), 1.0F, 1.0e-6F);
  fade.advance(0.1F);
  EXPECT_NEAR(fade.outgoing_weight(), 0.04296875F, 1.0e-6F);
  fade.advance(0.11F);
  EXPECT_FALSE(fade.active());
  fade.start(0.2F, true);
  EXPECT_FLOAT_EQ(fade.outgoing_weight(), 1.0F);
  fade.start(0.0F);
  EXPECT_FLOAT_EQ(fade.outgoing_weight(), 0.0F);
}

auto single_clip(AnimationStateId state,
                 std::uint16_t clip,
                 float phase) -> HumanoidAnimationSelection {
  HumanoidAnimationSelection selection{};
  selection.requested_archetype = k_archetype;
  selection.resolved_archetype = k_archetype;
  selection.state = state;
  selection.clip_id = clip;
  selection.phase = phase;
  return selection;
}

void blend_onto(HumanoidAnimationSelection& selection,
                AnimationStateId state,
                std::uint16_t clip,
                float phase,
                float weight) {
  selection.full_body_blend.archetype = k_archetype;
  selection.full_body_blend.state = state;
  selection.full_body_blend.clip_id = clip;
  selection.full_body_blend.phase = phase;
  selection.full_body_blend.weight = weight;
  selection.full_body_blend.mode = Render::Creature::PlaybackLayerMode::FullBodyBlend;
}

auto step(HumanoidAnimationSelection selection,
          HumanoidTransitionMemory& memory,
          float time,
          bool hit_reaction = false) -> HumanoidAnimationSelection {
  HumanoidTransitionFrame frame{};
  frame.time = time;
  frame.hit_reaction = hit_reaction;
  (void)apply_humanoid_transition_continuity(selection, memory, frame);
  return selection;
}

TEST(TransitionManifest, EveryTransitionIsBoundedAndABlowReadsBeforeAnAnswer) {
  using Animation::StateId;
  for (auto const from :
       {StateId::Idle, StateId::Run, StateId::Hold, StateId::AttackSword}) {
    for (auto const to :
         {StateId::Idle, StateId::Walk, StateId::Hold, StateId::AttackBow}) {
      auto const timing =
          Animation::humanoid_transition_timing({.from_state = from, .to_state = to});
      EXPECT_GE(timing.upper_body_seconds,
                Animation::k_humanoid_transition_min_seconds);
      EXPECT_LE(timing.upper_body_seconds,
                Animation::k_humanoid_transition_max_seconds);
      EXPECT_GE(timing.lower_body_seconds,
                Animation::k_humanoid_transition_min_seconds);
      EXPECT_LE(timing.lower_body_seconds,
                Animation::k_humanoid_transition_max_seconds);
    }
  }
  auto const reaction =
      Animation::humanoid_transition_timing({.from_state = StateId::AttackSword,
                                             .to_state = StateId::Idle,
                                             .to_hit_reaction = true});
  auto const guard = Animation::humanoid_transition_timing(
      {.from_state = StateId::Run, .to_state = StateId::Hold});
  auto const answer = Animation::humanoid_transition_timing(
      {.from_state = StateId::Idle, .to_state = StateId::AttackSword});
  EXPECT_LT(reaction.upper_body_seconds, answer.upper_body_seconds);
  EXPECT_LE(guard.upper_body_seconds, reaction.upper_body_seconds)
      << "a shield has to be up before the blow it is meant for";
  EXPECT_GT(reaction.lower_body_seconds, reaction.upper_body_seconds)
      << "planted feet must not be dragged at the speed the flinch reads";
}

TEST(TransitionManifest, TheHarderTheBlowTheSoonerItShows) {
  using Animation::StateId;
  auto const struck = [](float strength) {
    return Animation::humanoid_transition_timing({.from_state = StateId::AttackSword,
                                                  .to_state = StateId::Idle,
                                                  .to_hit_reaction = true,
                                                  .hit_strength = strength});
  };
  auto const scratch = struck(0.8F);
  auto const wound = struck(1.6F);
  EXPECT_LE(wound.upper_body_seconds, 0.08F) << "a sword in his chest has to be seen";
  EXPECT_LT(wound.upper_body_seconds, 0.5F * scratch.upper_body_seconds);
  EXPECT_LT(wound.lower_body_seconds, scratch.lower_body_seconds);
  EXPECT_GT(wound.lower_body_seconds, wound.upper_body_seconds);
}

TEST(TransitionManifest, SmoothCrossfadesNeverCountAsSnaps) {
  float const dt = k_frame;
  float const smooth_step = dt / 0.12F;
  Animation::ClipMix const before{{{.clip = 0U, .phase = 0.2F, .weight = 0.5F},
                                   {.clip = 6U, .phase = 0.4F, .weight = 0.5F},
                                   {}}};
  Animation::ClipMix const after{
      {{.clip = 0U, .phase = 0.21F, .weight = 0.5F - smooth_step},
       {.clip = 6U, .phase = 0.42F, .weight = 0.5F + smooth_step},
       {}}};
  EXPECT_LT(Animation::clip_mix_discontinuity(before, after),
            Animation::humanoid_transition_snap_threshold(dt));
}

TEST(TransitionManifest, AClipSwapAndAOneShotRewindAreSnaps) {
  float const dt = k_frame;
  Animation::ClipMix const running{
      {{.clip = 7U, .phase = 0.9F, .weight = 1.0F}, {}, {}}};
  Animation::ClipMix const guarding{
      {{.clip = 8U, .phase = 0.0F, .weight = 1.0F}, {}, {}}};
  EXPECT_GT(Animation::clip_mix_discontinuity(running, guarding),
            Animation::humanoid_transition_snap_threshold(dt));

  Animation::ClipMix const reacting{
      {{.clip = 69U, .phase = 0.14F, .weight = 1.0F, .loops = false}, {}, {}}};
  Animation::ClipMix const restarted{
      {{.clip = 69U, .phase = 0.05F, .weight = 1.0F, .loops = false}, {}, {}}};
  EXPECT_GT(Animation::clip_mix_discontinuity(reacting, restarted),
            Animation::humanoid_transition_snap_threshold(dt));

  Animation::ClipMix const walking_back{
      {{.clip = 6U, .phase = 0.14F, .weight = 1.0F, .loops = true}, {}, {}}};
  Animation::ClipMix const stepped_back{
      {{.clip = 6U, .phase = 0.11F, .weight = 1.0F, .loops = true}, {}, {}}};
  EXPECT_LT(Animation::clip_mix_discontinuity(walking_back, stepped_back),
            Animation::humanoid_transition_snap_threshold(dt))
      << "a reverse gait plays its loop backwards every frame";
}

TEST(TransitionManifest, OnlyLoopsJoinTheirEndpoints) {
  Animation::ClipMixEntry start{.clip = 69U, .phase = 0.01F, .loops = false};
  Animation::ClipMixEntry end{.clip = 69U, .phase = 0.99F, .loops = false};
  EXPECT_FALSE(Animation::same_clip_instance(end, start));
  EXPECT_FALSE(Animation::same_clip_instance(start, end));
  EXPECT_FALSE(Animation::same_clip_instance(end, start, 0.25F));
  EXPECT_TRUE(Animation::same_clip_instance(start, end, 0.25F));
  auto jitter = end;
  jitter.phase -= 0.02F;
  EXPECT_TRUE(Animation::same_clip_instance(end, jitter));

  start.loops = end.loops = true;
  EXPECT_TRUE(Animation::same_clip_instance(end, start));
  EXPECT_TRUE(Animation::same_clip_instance(start, end));
}

TEST(HumanoidTransitionContinuity, ALongFrameStillBlendsACutButKeepsAStrideMoving) {
  for (float dt : {0.08F, 0.10F, 0.125F, 0.25F}) {
    SCOPED_TRACE(dt);
    for (float direction : {-1.0F, 1.0F}) {
      HumanoidTransitionMemory memory{};
      auto run =
          single_clip(AnimationStateId::Run, Animation::k_humanoid_run_clip, 0.8F);
      (void)step(run, memory, 0.0F);
      run.phase += direction * dt * 4.0F;
      run.phase -= std::floor(run.phase);
      EXPECT_FALSE(step(run, memory, dt).transition.active());

      auto const guard =
          single_clip(AnimationStateId::Hold, Animation::k_humanoid_hold_clip, 0.0F);
      auto const shown = step(guard, memory, 2.0F * dt);
      ASSERT_TRUE(shown.transition.active());
      EXPECT_EQ(shown.transition.sources[0].clip_id, Animation::k_humanoid_run_clip);
      EXPECT_FLOAT_EQ(shown.transition.sources[0].phase, run.phase);
    }
  }
}

TEST(HumanoidTransitionContinuity, ALongFrameLeavesAnEasedStopAlone) {
  for (float dt : {0.08F, 0.10F, 0.125F, 0.25F}) {
    SCOPED_TRACE(dt);
    HumanoidTransitionMemory memory{};
    (void)step(single_clip(AnimationStateId::Run, Animation::k_humanoid_run_clip, 0.1F),
               memory,
               0.0F);
    auto stop =
        single_clip(AnimationStateId::Idle, Animation::k_humanoid_idle_clip, 0.2F);
    blend_onto(stop,
               AnimationStateId::Run,
               Animation::k_humanoid_run_clip,
               0.1F + dt * 4.0F,
               std::exp(-dt / 0.12F));
    EXPECT_FALSE(step(stop, memory, dt).transition.active());
  }
}

TEST(HumanoidTransitionContinuity, ACutBetweenClipsStartsFromWhatWasOnScreen) {
  HumanoidTransitionMemory memory{};
  float time = 1.0F;
  auto run = single_clip(AnimationStateId::Run, Animation::k_humanoid_run_clip, 0.80F);
  (void)step(run, memory, time);

  time += k_frame;
  auto guard =
      single_clip(AnimationStateId::Run, Animation::k_humanoid_run_clip, 0.83F);
  blend_onto(
      guard, AnimationStateId::Hold, Animation::k_humanoid_hold_clip, 0.0F, 1.0F);
  auto const shown = step(guard, memory, time);

  ASSERT_TRUE(shown.transition.active());
  EXPECT_EQ(shown.transition.sources[0].clip_id, Animation::k_humanoid_run_clip);
  EXPECT_FLOAT_EQ(shown.transition.sources[0].phase, 0.80F);
  EXPECT_FLOAT_EQ(shown.transition.upper_body_weight, 1.0F);
  EXPECT_FLOAT_EQ(shown.transition.lower_body_weight, 1.0F);
  EXPECT_EQ(shown.full_body_blend.clip_id, Animation::k_humanoid_hold_clip)
      << "the selection's own layers are untouched";

  float previous = shown.transition.upper_body_weight;
  bool finished = false;
  for (int frame = 0; frame < 30; ++frame) {
    time += k_frame;
    auto const later = step(guard, memory, time);
    if (!later.transition.active()) {
      finished = true;
      break;
    }
    EXPECT_LE(later.transition.upper_body_weight, previous);
    previous = later.transition.upper_body_weight;
  }
  EXPECT_TRUE(finished) << "the outgoing pose must be gone within the bounded duration";
}

TEST(HumanoidTransitionContinuity, ASmoothCrossfadeIsLeftAlone) {
  HumanoidTransitionMemory memory{};
  float time = 2.0F;
  float presence = 1.0F;
  for (int frame = 0; frame < 40; ++frame) {
    auto stopping = single_clip(AnimationStateId::Idle,
                                Animation::k_humanoid_idle_clip,
                                0.1F + 0.01F * static_cast<float>(frame));
    blend_onto(stopping,
               AnimationStateId::Walk,
               Animation::k_humanoid_walk_clip,
               0.3F + 0.02F * static_cast<float>(frame),
               presence);
    auto const shown = step(stopping, memory, time);
    EXPECT_FALSE(shown.transition.active()) << "frame " << frame;
    presence *= std::exp(-k_frame / 0.12F);
    time += k_frame;
  }
}

TEST(HumanoidTransitionContinuity, AnInterruptedTransitionBlendsFromTheWholeMix) {
  HumanoidTransitionMemory memory{};
  float time = 3.0F;
  (void)step(single_clip(AnimationStateId::Hold, Animation::k_humanoid_hold_clip, 0.5F),
             memory,
             time);
  time += k_frame;
  auto reacting = single_clip(
      AnimationStateId::Idle, Animation::k_humanoid_react_flinch_clip, 0.0F);
  ASSERT_TRUE(step(reacting, memory, time, true).transition.active());

  for (int frame = 0; frame < 3; ++frame) {
    time += k_frame;
    reacting.phase += 0.05F;
    (void)step(reacting, memory, time, true);
  }

  time += k_frame;
  auto restarted =
      single_clip(AnimationStateId::Idle, Animation::k_humanoid_react_block_clip, 0.0F);
  auto const second = step(restarted, memory, time, true);
  ASSERT_TRUE(second.transition.active());
  bool holds_guard = false;
  bool holds_reaction = false;
  for (auto const& source : second.transition.sources) {
    holds_guard = holds_guard || (source.clip_id == Animation::k_humanoid_hold_clip &&
                                  source.lower_body_share > 0.0F);
    holds_reaction =
        holds_reaction || (source.clip_id == Animation::k_humanoid_react_flinch_clip &&
                           source.upper_body_share > 0.0F);
  }
  EXPECT_TRUE(holds_guard)
      << "the legs were still in the guard when the next hit landed";
  EXPECT_TRUE(holds_reaction);
}

TEST(HumanoidTransitionContinuity, TheStrikingHandReachesItsClipByContact) {
  using Animation::StateId;
  HumanoidTransitionMemory memory{};
  (void)step(single_clip(StateId::Hold, 2U, 0.3F), memory, 0.0F);
  auto cut = single_clip(StateId::AttackSword, 7U, 0.2F);
  auto const windup = apply_humanoid_transition_continuity(
      cut, memory, {.time = k_frame, .melee_windup_progress = 0.5F});
  EXPECT_NEAR(windup.link_weight, 0.5F, 0.001F);
  cut.phase = 0.38F;
  auto const contact = apply_humanoid_transition_continuity(
      cut, memory, {.time = 2 * k_frame, .melee_windup_progress = 1.0F});
  EXPECT_FLOAT_EQ(contact.link_weight, 0.0F);
  EXPECT_GT(contact.lower_body_link_weight, 0.0F);
}

TEST(HumanoidTransitionContinuity, ARunningStrikeCarriesItsStrideIntoRecovery) {
  using Animation::StateId;
  HumanoidTransitionMemory memory{};
  auto thrust = single_clip(
      StateId::RpgSwordThrust, Animation::k_humanoid_rpg_sword_thrust_clip, 0.96F);
  thrust.upper_body_overlay = {.archetype = k_archetype,
                               .state = StateId::Run,
                               .phase = 0.63F,
                               .weight = 0.87F,
                               .clip_id = Animation::k_humanoid_run_clip,
                               .mode =
                                   Render::Creature::PlaybackLayerMode::LegsOverlay};
  (void)step(thrust, memory, 0.0F);
  auto run = single_clip(StateId::Run, Animation::k_humanoid_run_clip, 0.67F);
  auto recovering = step(run, memory, k_frame);
  EXPECT_FLOAT_EQ(recovering.transition.stride_weight, 0.87F);
  run.phase += 0.04F;
  recovering = step(run, memory, 2 * k_frame);
  EXPECT_FLOAT_EQ(recovering.transition.stride_weight, 0.87F);
  auto const idle = single_clip(StateId::Idle, Animation::k_humanoid_idle_clip, 0.0F);
  EXPECT_FLOAT_EQ(step(idle, memory, 3 * k_frame).transition.stride_weight, 0.0F);
}

TEST(HumanoidTransitionContinuity, ALongGapStartsFresh) {
  HumanoidTransitionMemory memory{};
  (void)step(single_clip(AnimationStateId::Run, Animation::k_humanoid_run_clip, 0.2F),
             memory,
             1.0F);
  auto const after_gap =
      step(single_clip(AnimationStateId::Hold, Animation::k_humanoid_hold_clip, 0.0F),
           memory,
           2.0F);
  EXPECT_FALSE(after_gap.transition.active())
      << "a body that was not sampled for a second has nothing on screen to blend from";
}

auto water_overlay(float phase = 0.5F) -> Render::Creature::PlaybackLayerRequest {
  return {.archetype = k_archetype,
          .state = AnimationStateId::Walk,
          .phase = phase,
          .weight = 1.0F,
          .clip_id = Animation::k_humanoid_wade_clip,
          .mode = Render::Creature::PlaybackLayerMode::UpperBodyOverlay};
}

TEST(HumanoidOverlayContinuity, StrideTracksDirectionAndPhaseThroughAHitch) {
  using namespace Render::Creature::Pipeline;
  HumanoidOverlayMemory memory{};
  Render::Creature::PlaybackLayerRequest stride{
      .archetype = k_archetype,
      .state = AnimationStateId::Walk,
      .phase = 0.8F,
      .weight = 0.75F,
      .clip_id = Animation::k_humanoid_walk_clip,
      .mode = Render::Creature::PlaybackLayerMode::LegsOverlay};
  (void)advance_humanoid_overlay(stride, memory, {.time = 1.0F});
  stride.state = AnimationStateId::RunStrafeLeft;
  stride.clip_id = Animation::k_humanoid_run_strafe_left_clip;
  stride.phase = 0.15F;
  auto const next = advance_humanoid_overlay(stride, memory, {.time = 1.1F});
  EXPECT_EQ(next.clip_id, stride.clip_id);
  EXPECT_FLOAT_EQ(next.phase, stride.phase);
  EXPECT_FLOAT_EQ(next.weight, stride.weight);
  EXPECT_FALSE(advance_humanoid_overlay({}, memory, {.time = 1.1F + k_frame}).active());
}

TEST(HumanoidOverlayContinuity, AttackContinuesWhenItsFootworkChanges) {
  using Render::Creature::PlaybackLayerMode;
  using namespace Render::Creature::Pipeline;
  HumanoidOverlayMemory memory{};
  Render::Creature::PlaybackLayerRequest attack{
      .archetype = k_archetype,
      .state = AnimationStateId::AttackSword,
      .phase = 0.30F,
      .weight = 0.75F,
      .clip_id = Animation::k_humanoid_attack_sword_a_clip,
      .mode = PlaybackLayerMode::UpperBodyAndLegsOverlay};
  (void)advance_humanoid_overlay(attack, memory, {.time = 1.0F, .combat_pose = true});

  attack.mode = PlaybackLayerMode::UpperBodyOverlay;
  attack.phase = 0.32F;
  auto const moving = advance_humanoid_overlay(
      attack, memory, {.time = 1.0F + k_frame, .combat_pose = true});
  EXPECT_EQ(moving.mode, attack.mode);
  EXPECT_FLOAT_EQ(moving.phase, attack.phase);
  EXPECT_FLOAT_EQ(moving.weight, attack.weight);
}

TEST(HumanoidOverlayContinuity, WaterCycleWrapDoesNotDropTheArms) {
  using namespace Render::Creature::Pipeline;
  HumanoidOverlayMemory memory{};
  (void)advance_humanoid_overlay(water_overlay(0.99F), memory, {.time = 1.0F});
  auto const next =
      advance_humanoid_overlay(water_overlay(0.01F), memory, {.time = 1.0F + k_frame});
  EXPECT_FLOAT_EQ(next.weight, 1.0F);
  EXPECT_FLOAT_EQ(next.phase, 0.01F);
  EXPECT_EQ(next.clip_id, Animation::k_humanoid_wade_clip);
}

TEST(HumanoidOverlayContinuity, ALongFrameDoesNotFreezeACyclingOverlay) {
  using namespace Render::Creature::Pipeline;
  HumanoidOverlayMemory memory{};
  (void)advance_humanoid_overlay(water_overlay(0.90F), memory, {.time = 0.0F});
  auto const next =
      advance_humanoid_overlay(water_overlay(0.15F), memory, {.time = 0.20F});
  EXPECT_FLOAT_EQ(next.weight, 1.0F);
  EXPECT_FLOAT_EQ(next.phase, 0.15F);
}

TEST(HumanoidOverlayContinuity, FormationGesturesBecomeVisibleWithinTheirBeat) {
  using Render::Creature::PlaybackLayerMode;
  using namespace Render::Creature::Pipeline;
  for (int const hz : {30, 60, 120}) {
    SCOPED_TRACE(hz);
    HumanoidOverlayMemory memory{};
    auto ready = water_overlay();
    ready.mode = PlaybackLayerMode::ArmsOverlay;
    ready.clip_id = Animation::k_humanoid_combat_ready_clip;
    (void)advance_humanoid_overlay(
        ready, memory, {.time = 0.0F, .formation_fight = true});
    auto gesture = ready;
    gesture.state = AnimationStateId::Hold;
    gesture.clip_id = Animation::k_humanoid_hold_clip;
    for (int frame = 1; frame <= hz * 3 / 10; ++frame) {
      auto const previous = memory.shown;
      auto const shown = advance_humanoid_overlay(
          gesture,
          memory,
          {.time = static_cast<float>(frame) / static_cast<float>(hz),
           .combat_pose = true,
           .formation_fight = true});
      EXPECT_LE(std::abs(shown.weight - previous.weight),
                8.0F / static_cast<float>(hz));
      if (shown.clip_id != previous.clip_id) {
        EXPECT_TRUE(!previous.active() || !shown.active());
      }
    }
    EXPECT_EQ(memory.shown.clip_id, gesture.clip_id);
    EXPECT_GT(memory.shown.weight, 0.7F);
  }
}

TEST(HumanoidOverlayContinuity, BlendWeightDoesNotDependOnFrameRate) {
  using namespace Render::Creature::Pipeline;
  for (const int hz : {30, 60, 120}) {
    SCOPED_TRACE(hz);
    HumanoidOverlayMemory memory{};
    (void)advance_humanoid_overlay({}, memory, {.time = 0.0F});
    Render::Creature::PlaybackLayerRequest shown{};
    for (int frame = 1; frame <= hz / 5; ++frame) {
      shown = advance_humanoid_overlay(
          water_overlay(),
          memory,
          {.time = static_cast<float>(frame) / static_cast<float>(hz)});
    }

    EXPECT_NEAR(shown.weight, 0.2F * k_overlay_weight_rate_per_second, 1.0e-4F);
  }
}

TEST(HumanoidOverlayContinuity, LongFramesStillSettleMonotonically) {
  using namespace Render::Creature::Pipeline;
  for (int const hz : {10, 15, 24, 30, 60, 120}) {
    SCOPED_TRACE(hz);
    auto target = water_overlay();
    target.weight = 0.6F;
    HumanoidOverlayMemory memory{};
    (void)advance_humanoid_overlay(target, memory, {.time = 0.0F});
    target.weight = 1.0F;
    for (int frame = 1; frame <= hz; ++frame) {
      float const previous = memory.shown.weight;
      auto const shown = advance_humanoid_overlay(
          target,
          memory,
          {.time = static_cast<float>(frame) / static_cast<float>(hz),
           .formation_fight = true});
      EXPECT_GE(shown.weight, previous - 1.0e-6F);
      EXPECT_LE(shown.weight, target.weight);
    }
    EXPECT_NEAR(memory.shown.weight, target.weight, 1.0e-5F);
  }
}

TEST(HumanoidOverlayContinuity, AReactionRetiresTheDepartingWaterPoseWithoutASnap) {
  using namespace Render::Creature::Pipeline;
  for (const int hz : {30, 60, 120}) {
    SCOPED_TRACE(hz);
    float const dt = 1.0F / static_cast<float>(hz);
    HumanoidOverlayMemory memory{};
    (void)advance_humanoid_overlay(water_overlay(), memory, {.time = 1.0F});
    auto const first = advance_humanoid_overlay(
        {}, memory, {.time = 1.0F + dt, .full_body_takeover = true});
    EXPECT_TRUE(first.active())
        << "the arms must not jump to the reaction in one frame";
    EXPECT_EQ(first.clip_id, Animation::k_humanoid_wade_clip);
    EXPECT_FLOAT_EQ(first.phase, 0.5F) << "a retiring pose fades where it stands";
    EXPECT_NEAR(first.weight, 1.0F - dt / k_overlay_takeover_release_seconds, 1.0e-5F);

    Render::Creature::PlaybackLayerRequest shown = first;
    float time = 1.0F + dt;
    while (time < 1.0F + k_overlay_takeover_release_seconds + dt) {
      time += dt;
      shown = advance_humanoid_overlay(
          {}, memory, {.time = time, .full_body_takeover = true});
    }
    EXPECT_FALSE(shown.active()) << "the water pose must not linger over a flinch";
    EXPECT_FALSE(memory.shown.active());
  }
}

TEST(HumanoidOverlayContinuity, ACombatPoseIsNotCutShortByAReaction) {
  using namespace Render::Creature::Pipeline;
  HumanoidOverlayMemory memory{};
  auto swing = water_overlay();
  swing.clip_id = Animation::k_humanoid_attack_sword_a_clip;
  (void)advance_humanoid_overlay(swing, memory, {.time = 1.0F, .combat_pose = true});
  auto const reacting = advance_humanoid_overlay(
      {}, memory, {.time = 1.0F + k_frame, .full_body_takeover = true});
  EXPECT_NEAR(
      reacting.weight, 1.0F - k_frame * k_overlay_weight_rate_per_second, 1.0e-5F)
      << "a swing fading at mid weight over a reaction spins the hand; it keeps the "
         "ordinary rate";
}

TEST(HumanoidOverlayContinuity, PreviewPassDoesNotAdvancePersistentBlend) {
  using namespace Render::Creature::Pipeline;
  HumanoidOverlayMemory memory{};
  (void)advance_humanoid_overlay({}, memory, {.time = 1.0F});
  auto const preview = advance_humanoid_overlay(
      water_overlay(), memory, {.time = 1.0F + k_frame, .persist = false});
  EXPECT_FLOAT_EQ(memory.sample_time, 1.0F);
  EXPECT_FALSE(memory.shown.active());
  auto const visible =
      advance_humanoid_overlay(water_overlay(), memory, {.time = 1.0F + k_frame});
  EXPECT_FLOAT_EQ(visible.weight, preview.weight);
  auto const same_frame =
      advance_humanoid_overlay(water_overlay(), memory, {.time = 1.0F + k_frame});
  EXPECT_FLOAT_EQ(same_frame.weight, visible.weight);
}

TEST(HumanoidOverlayContinuity, ASeekDoesNotResurrectThePreviousPose) {
  using namespace Render::Creature::Pipeline;
  HumanoidOverlayMemory memory{};
  (void)advance_humanoid_overlay(water_overlay(), memory, {.time = 8.0F});
  auto const after_seek = advance_humanoid_overlay({}, memory, {.time = 2.0F});
  EXPECT_FALSE(after_seek.active());
  auto const after_cull =
      advance_humanoid_overlay(water_overlay(0.7F), memory, {.time = 9.0F});
  EXPECT_FLOAT_EQ(after_cull.weight, 1.0F);
  EXPECT_FLOAT_EQ(after_cull.phase, 0.7F);
}

TEST(HumanoidOverlayContinuity, AChangedArchetypeFadesBeforeSwappingTheSameClip) {
  using namespace Render::Creature::Pipeline;
  HumanoidOverlayMemory memory{};
  (void)advance_humanoid_overlay(water_overlay(), memory, {.time = 0.0F});
  auto target = water_overlay();
  target.archetype = k_archetype + 1U;
  float previous = 1.0F;
  float time = 0.0F;
  Render::Creature::PlaybackLayerRequest shown{};
  for (int frame = 0; frame < 120; ++frame) {
    time += k_frame;
    shown = advance_humanoid_overlay(target, memory, {.time = time});
    if (shown.active() && shown.archetype == target.archetype) {
      break;
    }
    if (shown.active()) {
      EXPECT_EQ(shown.archetype, k_archetype);
    }
    EXPECT_LT(shown.weight, previous) << "the old pose fades before the swap";
    previous = shown.active() ? shown.weight : 0.0F;
  }
  ASSERT_EQ(shown.archetype, target.archetype);
  EXPECT_LE(previous, k_frame * k_overlay_weight_rate_per_second + 1.0e-5F)
      << "the swap happens at (near) zero weight";
  EXPECT_GT(shown.weight, 0.0F);
  EXPECT_LE(shown.weight, k_frame * k_overlay_weight_rate_per_second + 1.0e-5F);
}

} // namespace
