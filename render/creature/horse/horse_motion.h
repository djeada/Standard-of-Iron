#pragma once

#include <QVector3D>

#include <cstdint>

#include "animation/rig/horse_attachment_frames.h"
#include "render/creature/movement_animation.h"

namespace Render::Creature {
struct HorseAnimationStateComponent;
}

namespace Engine::Core {
class Entity;
} // namespace Engine::Core

namespace Render::GL {

struct AnimationInputs;
struct HumanoidAnimationContext;
struct HorseProfile;

namespace MountFrameConstants {

constexpr float k_stirrup_thickness_offset = 0.10F;
constexpr float k_stirrup_forward_scale = 0.40F;

constexpr float k_head_center_height_scale = 0.12F;
constexpr float k_head_center_length_scale = 0.30F;

constexpr float k_muzzle_height_offset = 0.12F;
constexpr float k_muzzle_length_offset = 0.34F;
constexpr float k_bridle_height_offset = 0.05F;
constexpr float k_bridle_length_offset = 0.08F;

constexpr float k_bit_width_offset = 0.55F;
constexpr float k_bit_height_offset = 0.08F;
constexpr float k_bit_length_offset = 0.04F;

} // namespace MountFrameConstants

namespace ReinConstants {

constexpr uint32_t k_slack_seed_salt = 0x707U;

constexpr float k_handle_right_offset = 0.08F;
constexpr float k_handle_forward_base = 0.18F;
constexpr float k_handle_forward_tension_scale = 0.18F;
constexpr float k_handle_up_base = -0.10F;
constexpr float k_handle_up_slack_scale = -0.30F;
constexpr float k_handle_up_tension_scale = 0.04F;
constexpr float k_dir_length_threshold = 1e-4F;
constexpr float k_rein_base_length = 0.85F;
constexpr float k_slack_length_scale = 0.12F;

} // namespace ReinConstants

auto compute_mount_frame(const HorseProfile& profile) -> MountedAttachmentFrame;
auto compute_rein_handle(const MountedAttachmentFrame& mount,
                         Side side,
                         float slack,
                         float tension) -> QVector3D;
auto movement_animation_for_horse_gait(GaitType gait) noexcept
    -> Render::Creature::MovementAnimationState;

// The state its body is drawn in. The ground under its hooves and the seat on its back
// are read from the clip of the same one.
[[nodiscard]] auto horse_state_of(const HorseClipMoment& clip) noexcept
    -> Render::Creature::AnimationStateId;

// A rider who is airborne leaps with it, and his cycle phase is that of the flight.
auto evaluate_horse_motion(
    const HorseProfile& profile,
    const AnimationInputs& anim,
    const HumanoidAnimationContext& rider_ctx,
    Render::Creature::HorseAnimationStateComponent* io_state = nullptr,
    float model_scale = 1.0F) -> HorseMotionSample;

[[nodiscard]] auto
apply_authored_horse_mount_pose(const HorseMotionSample& motion,
                                MountedAttachmentFrame& frame) noexcept -> bool;

} // namespace Render::GL
