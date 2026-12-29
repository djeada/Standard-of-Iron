#pragma once

#include <QVector3D>

#include <optional>

#include "animation/clip_manifest.h"
#include "animation/individuality_manifest.h"
#include "render/creature/elephant/runtime/gait_state.h"
#include "render/creature/elephant/runtime/motion_sample.h"

namespace Render::Creature {
struct ElephantAnimationStateComponent;
}

namespace Render::Elephant {
struct ElephantPoseMotion;
}

namespace Render::GL {

struct ElephantProfile;
struct AnimationInputs;
struct ElephantDimensions;

namespace GaitSystemConstants {

constexpr float k_leg_phase_fl = 0.00F;
constexpr float k_leg_phase_fr = 0.50F;
constexpr float k_leg_phase_rl = 0.75F;
constexpr float k_leg_phase_rr = 0.25F;

constexpr float k_swing_duration = 0.25F;

constexpr float k_weight_shift_lateral = 0.025F;
constexpr float k_weight_shift_fore_aft = 0.015F;

constexpr float k_shoulder_lag_factor = 0.08F;
constexpr float k_hip_lag_factor = 0.06F;

} // namespace GaitSystemConstants

struct ElephantClipBlend {
  Animation::StateId outgoing_state{Animation::StateId::Idle};
  float outgoing_phase{0.0F};
  float outgoing_weight{0.0F};
};

[[nodiscard]] auto
resolve_elephant_clip_blend(Render::Creature::ElephantAnimationStateComponent* state,
                            Animation::StateId incoming,
                            float incoming_phase,
                            float time) noexcept -> ElephantClipBlend;

void blend_elephant_howdah(const ElephantProfile& profile,
                           const ElephantClipBlend& blend,
                           HowdahAttachmentFrame& frame) noexcept;

auto compute_howdah_frame(const ElephantProfile& profile) -> HowdahAttachmentFrame;

auto evaluate_elephant_motion(
    const ElephantProfile& profile,
    const AnimationInputs& anim,
    Render::Creature::ElephantAnimationStateComponent* io_state = nullptr,
    float model_scale = 1.0F,

    const Animation::SoldierIndividuality& individuality = {},
    std::optional<float> body_yaw_degrees = std::nullopt) -> ElephantMotionSample;

auto build_elephant_pose_motion(const ElephantMotionSample& motion,
                                const AnimationInputs& anim)
    -> Render::Elephant::ElephantPoseMotion;

} // namespace Render::GL
