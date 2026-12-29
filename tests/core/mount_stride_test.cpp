#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>

#include "app/commander/mount_stride.h"
#include "game/core/commander_ride.h"
#include "game/core/vessel.h"
#include "render/creature/animation_inputs.h"
#include "render/creature/horse/dimensions.h"
#include "render/creature/horse/horse_components.h"
#include "render/creature/horse/horse_motion.h"
#include "render/creature/humanoid/humanoid_types.h"

namespace {

using App::Core::MountStride;
using App::Core::stride_seconds;
using Engine::Core::Mount;
using Engine::Core::MountKind;

constexpr float k_dt = 1.0F / 60.0F;

auto horse() -> Mount {
  return {.id = 1U,
          .kind = MountKind::Horse,
          .scale = Engine::Core::SaddleHorseComponent::k_scale};
}

auto elephant() -> Mount {
  return {.id = 1U, .kind = MountKind::Elephant, .scale = 2.0F};
}

auto beats_a_stride(const Mount& mount, float speed) -> float {
  constexpr int k_frames = 1200;
  MountStride stride;
  int beats = 0;
  for (int i = 0; i < k_frames; ++i) {
    beats += stride.advance(mount, speed, k_dt) ? 1 : 0;
  }
  return static_cast<float>(beats) * stride_seconds(mount, speed) /
         (static_cast<float>(k_frames) * k_dt);
}

// How long the horse in the picture takes over a stride.
auto drawn_stride_seconds(float speed) -> float {
  auto const profile = Render::GL::make_horse_profile(0U, {}, {});
  Render::Creature::HorseAnimationStateComponent state;
  Render::GL::AnimationInputs inputs;
  inputs.movement_state = Render::Creature::MovementAnimationState::Walk;
  Render::GL::HumanoidAnimationContext going;
  going.gait.state = Render::GL::HumanoidMotionState::Walk;
  going.gait.speed = speed;
  constexpr int k_settled = 120;
  constexpr int k_frames = 600;
  float strides = 0.0F;
  float last = 0.0F;
  for (int i = 0; i < k_settled + k_frames; ++i) {
    inputs.time = 1.0F + (static_cast<float>(i) * k_dt);
    float const phase =
        Render::GL::evaluate_horse_motion(
            profile, inputs, going, &state, Engine::Core::SaddleHorseComponent::k_scale)
            .phase;
    if (i >= k_settled) {
      strides += phase - last + (phase < last ? 1.0F : 0.0F);
    }
    last = phase;
  }
  return static_cast<float>(k_frames) * k_dt / std::max(strides, 0.001F);
}

} // namespace

TEST(MountStride, EveryGaitHasItsOwnBeat) {
  auto const& build = horse().build();
  EXPECT_NEAR(beats_a_stride(horse(), 1.5F), 4.0F, 0.25F) << "a walk";
  EXPECT_NEAR(beats_a_stride(horse(), build.pace), 3.0F, 0.25F) << "a canter";
  EXPECT_NEAR(beats_a_stride(horse(), build.full_pace), 4.0F, 0.35F) << "a gallop";
  EXPECT_NEAR(beats_a_stride(elephant(), elephant().build().pace), 4.0F, 0.25F);
}

TEST(MountStride, ItIsStillWhileItStands) {
  MountStride stride;
  for (int i = 0; i < 300; ++i) {
    ASSERT_FALSE(stride.advance(horse(), 0.0F, k_dt));
  }
}

TEST(MountStride, TheOarsAreHeardOnceAStrokeAsTheyGoIn) {
  Engine::Core::VesselComponent boat;
  MountStride stride;
  int heard = 0;
  constexpr int k_strokes = 7;
  constexpr float k_step = 0.05F;
  for (int i = 0; i < 710; ++i) {
    boat.rowed += k_step;
    if (stride.pull(boat.stroke())) {
      ++heard;
      EXPECT_LT(boat.stroke(), 0.02F);
    }
  }
  EXPECT_EQ(heard, k_strokes);
}

TEST(MountStride, TheHoovesAreHeardWhenTheyAreSeenToFall) {
  auto const& build = horse().build();
  for (float const speed : std::array{1.0F, 2.5F, build.pace, 6.5F, build.full_pace}) {
    float const drawn = drawn_stride_seconds(speed);
    EXPECT_NEAR(stride_seconds(horse(), speed), drawn, drawn * 0.10F)
        << "at " << speed << " m/s";
  }
}
