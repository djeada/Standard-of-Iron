#include "render/creature/elephant/elephant_motion.h"

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string_view>

#include "animation/elephant_gait_manifest.h"
#include "animation/elephant_motion_manifest.h"
#include "animation/quadruped_gait_manifest.h"
#include "animation/rig/quadruped_gait.h"
#include "game/core/entity.h"
#include "render/creature/elephant/dimensions.h"
#include "render/creature/elephant/elephant_components.h"
#include "render/creature/elephant/elephant_source_asset.h"
#include "render/creature/elephant/elephant_spec.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/movement_animation.h"

namespace Render::GL {

namespace {

constexpr float k_pi = std::numbers::pi_v<float>;
constexpr float k_two_pi = 2.0F * k_pi;
constexpr float k_elephant_idle_cycle_rate = 0.30F;

namespace Quadruped = Render::Creature::Quadruped;

[[nodiscard]] auto
to_quadruped_dimensions(const ElephantDimensions& d) noexcept -> Quadruped::Dimensions {
  Quadruped::Dimensions dims{};
  dims.body_width = d.body_width;
  dims.body_height = d.body_height;
  dims.body_length = d.body_length;
  dims.barrel_center_y = d.barrel_center_y;
  dims.leg_length = d.leg_length;
  dims.leg_radius = d.leg_radius;
  dims.neck_length = d.neck_length;
  dims.head_width = d.head_width;
  dims.head_height = d.head_height;
  dims.head_length = d.head_length;
  dims.appendage_length = d.trunk_length;
  dims.appendage_base_radius = d.trunk_base_radius;
  dims.appendage_tip_radius = d.trunk_tip_radius;
  dims.idle_bob_amplitude = d.idle_bob_amplitude;
  dims.move_bob_amplitude = d.move_bob_amplitude;
  return dims;
}

[[nodiscard]] constexpr auto
elephant_motion_config() noexcept -> Quadruped::MotionConfig {
  Quadruped::MotionConfig config{};
  config.moving_bob_base_scale = 0.88F;
  config.moving_bob_intensity_scale = 0.18F;
  config.running_bob_scale = 1.0F;
  return config;
}

auto elephant_blend_seconds(Render::Creature::AnimationStateId from,
                            Render::Creature::AnimationStateId to) noexcept -> float {
  using Render::Creature::AnimationStateId;
  if (to == AnimationStateId::Die || to == AnimationStateId::Dead) {
    return from == AnimationStateId::Die ? 0.0F : 0.18F;
  }
  if (to == AnimationStateId::AttackMelee || from == AnimationStateId::AttackMelee) {
    return 0.20F;
  }
  if (to == AnimationStateId::Idle || from == AnimationStateId::Idle) {
    return 0.35F;
  }
  return 0.28F;
}

constexpr auto is_stride(Animation::StateId state) noexcept -> bool {
  return state == Animation::StateId::Walk || state == Animation::StateId::Run;
}

auto pose_howdah(Animation::StateId state,
                 float phase,
                 HowdahAttachmentFrame& frame) noexcept -> bool {
  using Animation::StateId;
  std::string_view const clip = state == StateId::AttackMelee ? "Angry"
                                : state == StateId::Run       ? "Run"
                                : state == StateId::Walk      ? "Walk"
                                                              : "Idle";
  return Render::Elephant::elephant_source_pose_howdah(clip, phase, frame);
}

} // namespace

auto resolve_elephant_clip_blend(
    Render::Creature::ElephantAnimationStateComponent* state,
    Animation::StateId incoming,
    float incoming_phase,
    float time) noexcept -> ElephantClipBlend {
  using Animation::StateId;
  if (state == nullptr) {
    return {};
  }
  float const elapsed = time - state->clip_time;
  auto& fade = state->clip_fade;
  if (!state->clip_valid || elapsed < 0.0F || elapsed > 0.5F) {
    fade = {};
  } else {
    fade.advance(elapsed);
    if (incoming != state->clip_state) {
      // Walk and run share a footfall clock. An interrupted return to
      // either gait or idle can swap the weights of the same two clips.
      bool const reverse = incoming == state->outgoing_state &&
                           (is_stride(incoming) || incoming == StateId::Idle);
      fade.start(elephant_blend_seconds(state->clip_state, incoming), reverse);
      state->outgoing_state = state->clip_state;
      state->outgoing_phase = state->clip_phase;
    }
    if (fade.active()) {
      if (is_stride(state->outgoing_state) && is_stride(incoming)) {
        state->outgoing_phase = incoming_phase;
      } else if (is_stride(state->outgoing_state) && incoming == StateId::AttackMelee &&
                 state->locomotion_phase_valid) {
        // The stride clock still runs underneath a moving stomp.
        state->outgoing_phase = state->locomotion_phase;
      } else if (state->outgoing_state == StateId::Idle) {
        state->outgoing_phase = Quadruped::wrap_phase(
            state->outgoing_phase + elapsed * k_elephant_idle_cycle_rate);
      }
    }
  }
  state->clip_valid = true;
  state->clip_state = incoming;
  state->clip_phase = incoming_phase;
  state->clip_time = time;
  if (!fade.active()) {
    return {};
  }
  return {.outgoing_state = state->outgoing_state,
          .outgoing_phase = state->outgoing_phase,
          .outgoing_weight = fade.outgoing_weight()};
}

void blend_elephant_howdah(const ElephantProfile& profile,
                           const ElephantClipBlend& blend,
                           HowdahAttachmentFrame& frame) noexcept {
  auto leaving = compute_howdah_frame(profile);
  if (blend.outgoing_weight <= 0.0F ||
      !pose_howdah(blend.outgoing_state, blend.outgoing_phase, leaving)) {
    return;
  }
  auto const mix = [&](QVector3D& now, const QVector3D& before) {
    now += (before - now) * blend.outgoing_weight;
  };
  mix(frame.howdah_center, leaving.howdah_center);
  mix(frame.seat_position, leaving.seat_position);
  mix(frame.seat_forward, leaving.seat_forward);
  mix(frame.seat_up, leaving.seat_up);
  frame.seat_forward.normalize();
  frame.seat_right =
      QVector3D::crossProduct(frame.seat_up, frame.seat_forward).normalized();
  frame.seat_up = QVector3D::crossProduct(frame.seat_forward, frame.seat_right);
}

auto compute_howdah_frame(const ElephantProfile& profile) -> HowdahAttachmentFrame {
  HowdahAttachmentFrame frame{};

  frame.seat_forward = QVector3D(0.0F, 0.0F, 1.0F);
  frame.seat_right = QVector3D(1.0F, 0.0F, 0.0F);
  frame.seat_up = QVector3D(0.0F, 1.0F, 0.0F);

  frame.ground_offset = QVector3D(0.0F, 0.0F, 0.0F);

  frame.howdah_center = QVector3D(0.0F, 1.75F, -0.0875F);

  frame.seat_position = frame.howdah_center + QVector3D(0.0F, 0.19F, 0.0F);

  return frame;
}

auto evaluate_elephant_motion(
    const ElephantProfile& profile,
    const AnimationInputs& anim,
    Render::Creature::ElephantAnimationStateComponent* io_state,
    float model_scale,
    const Animation::SoldierIndividuality& individuality,
    std::optional<float> body_yaw_degrees) -> ElephantMotionSample {
  Render::Creature::ElephantAnimationStateComponent fallback_state{};
  Render::Creature::ElephantAnimationStateComponent& state =
      io_state != nullptr ? *io_state : fallback_state;
  ElephantMotionSample sample{};
  ElephantGait g = profile.gait;
  const ElephantDimensions& d = profile.dims;

  if (anim.visual_movement.speed_hint > 1.0e-3F) {
    const float scale = std::max(model_scale, 0.05F);
    g.cycle_time = Animation::elephant_cycle_seconds_for_speed(
        anim.visual_movement.speed_hint / scale,
        Render::Creature::is_running_animation(anim.movement_state));
  }
  sample.gait = g;

  Render::Creature::MovementAnimationState const movement_animation =
      anim.movement_state;
  sample.movement_state = movement_animation;
  sample.is_moving = Render::Creature::is_moving_animation(movement_animation);

  if (body_yaw_degrees.has_value()) {
    constexpr float k_pivot_step_degrees_per_second = 8.0F;
    constexpr float k_pivot_release_degrees_per_second = 3.0F;
    state.pivoting = state.turn.advance(*body_yaw_degrees, anim.time) >
                     (state.pivoting ? k_pivot_release_degrees_per_second
                                     : k_pivot_step_degrees_per_second);
    if (!sample.is_moving && state.pivoting) {
      sample.is_moving = true;
      sample.is_pivoting = true;
      g.cycle_time = Animation::k_elephant_pivot_cycle_seconds;
      sample.gait = g;
    }
  }
  bool const stomp_running = anim.is_attacking && anim.authored_action_phase > 0.0F &&
                             anim.authored_action_phase < 1.0F;
  sample.is_fighting = stomp_running;
  // Spread the herd across a full cycle, just as for ridden horses.
  // Seed the clock once so a stop or a turn preserves the planted foot.
  float const phase_offset = Quadruped::wrap_phase(individuality.gait_phase_offset +
                                                   individuality.idle_phase_offset);
  float motion_time = anim.time;
  if (sample.is_moving) {
    float const cycle_time = std::max(g.cycle_time, 0.001F);
    if (state.locomotion_phase_valid) {
      float const elapsed = std::max(anim.time - state.locomotion_phase_time, 0.0F);
      state.locomotion_phase =
          Quadruped::wrap_phase(state.locomotion_phase + elapsed / cycle_time);
    } else {
      state.locomotion_phase =
          Quadruped::wrap_phase(anim.time / cycle_time + phase_offset);
    }
    state.locomotion_phase_time = anim.time;
    state.locomotion_phase_valid = true;
    motion_time = state.locomotion_phase * cycle_time;
  } else {

    state.locomotion_phase_time = anim.time;
  }
  Quadruped::MotionSample const quadruped_motion = Quadruped::evaluate_cycle_motion(
      to_quadruped_dimensions(d),
      g,
      motion_time,
      sample.is_moving,
      Render::Creature::is_running_animation(movement_animation),
      sample.is_fighting,
      elephant_motion_config());
  float const locomotion_intensity = quadruped_motion.locomotion_intensity;
  sample.phase = quadruped_motion.phase;
  if (sample.is_fighting) {
    sample.phase = std::clamp(anim.authored_action_phase, 0.0F, 1.0F);
  } else if (!sample.is_moving) {
    sample.phase =
        Quadruped::wrap_phase(anim.time * k_elephant_idle_cycle_rate + phase_offset);
  }
  sample.bob = quadruped_motion.bob;

  float const idle_offset =
      sample.is_fighting ? 0.0F : individuality.idle_phase_offset * k_two_pi;
  float const trunk_primary = sample.is_moving
                                  ? std::sin((sample.phase + 0.11F) * k_two_pi) *
                                        (0.10F + locomotion_intensity * 0.05F)
                                  : std::sin(anim.time * 0.8F + idle_offset) * 0.09F;
  float const trunk_secondary =
      sample.is_moving ? std::sin((sample.phase + 0.39F) * 2.0F * k_two_pi) * 0.03F
                       : std::sin(anim.time * 1.3F + idle_offset + 0.5F) * 0.05F;
  sample.trunk_swing = trunk_primary + trunk_secondary;

  float const ear_base = sample.is_moving
                             ? std::sin((sample.phase + 0.33F) * 2.0F * k_two_pi)
                             : std::sin(anim.time * 0.6F + idle_offset);
  sample.ear_flap = sample.is_moving ? ear_base * (0.16F + locomotion_intensity * 0.08F)
                                     : ear_base * 0.10F;

  sample.body_sway = quadruped_motion.body_sway;

  float const weight_transfer = std::sin((sample.phase + 0.20F) * k_two_pi);
  float const shoulder_settle =
      sample.is_moving ? std::max(0.0F, weight_transfer) * d.move_bob_amplitude *
                             (0.50F + locomotion_intensity * 0.10F)
                       : 0.0F;
  float const hip_settle = sample.is_moving ? std::max(0.0F, -weight_transfer) *
                                                  d.move_bob_amplitude *
                                                  (0.42F + locomotion_intensity * 0.10F)
                                            : 0.0F;
  float const spine_wave =
      sample.is_moving
          ? std::sin((sample.phase + 0.47F) * k_two_pi) * d.move_bob_amplitude * 0.18F
          : 0.0F;
  float const head_nod = sample.trunk_swing * 0.16F;

  sample.barrel_center =
      QVector3D(sample.body_sway, d.barrel_center_y + sample.bob, 0.0F);
  sample.chest_center = sample.barrel_center +
                        QVector3D(0.0F,
                                  d.body_height * 0.12F - shoulder_settle + spine_wave,
                                  d.body_length * 0.30F);
  sample.rump_center =
      sample.barrel_center +
      QVector3D(0.0F,
                d.body_height * 0.04F - hip_settle - spine_wave * 0.35F,
                -d.body_length * 0.32F);
  sample.neck_base =
      sample.chest_center +
      QVector3D(0.0F, d.body_height * 0.23F + head_nod * 0.35F, d.body_length * 0.14F);
  sample.neck_top =
      sample.neck_base + QVector3D(0.0F, d.neck_length * 0.60F, d.neck_length * 0.46F);
  sample.head_center =
      sample.neck_top + QVector3D(0.0F,
                                  d.head_height * 0.18F + head_nod,
                                  d.head_length * (0.35F + sample.trunk_swing * 0.04F));

  sample.howdah = compute_howdah_frame(profile);
  auto const state_id =
      sample.is_fighting ? Animation::StateId::AttackMelee
      : sample.is_pivoting
          ? Animation::StateId::Walk
          : Render::Creature::animation_state_for_movement(movement_animation);
  (void)pose_howdah(state_id, sample.phase, sample.howdah);

  return sample;
}

auto build_elephant_pose_motion(const ElephantMotionSample& motion,
                                const AnimationInputs& anim)
    -> Render::Elephant::ElephantPoseMotion {
  return Render::Elephant::ElephantPoseMotion{
      .phase = motion.phase,
      .bob = motion.bob,
      .is_moving = motion.is_moving,
      .is_fighting = motion.is_fighting,
      .anim_time = anim.time,
      .combat_phase = anim.combat_phase,
      .combat_phase_progress = anim.combat_phase_progress,
  };
}

} // namespace Render::GL
