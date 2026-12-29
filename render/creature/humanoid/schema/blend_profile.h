#pragma once

#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/skeleton_blend_profile.h"

namespace Render::Humanoid {

void fit_stride_to_pelvis(std::span<const Render::Creature::Bpat::LocalBonePose> action,
                          std::span<Render::Creature::Bpat::LocalBonePose> stride,
                          float ground_delta) noexcept;

void fit_feet_to_floor(std::span<Render::Creature::Bpat::LocalBonePose> pose,
                       QVector4D floor) noexcept;

void bend_trunk(std::span<Render::Creature::Bpat::LocalBonePose> pose,
                QVector2D degrees) noexcept;

void turn_trunk(std::span<Render::Creature::Bpat::LocalBonePose> pose,
                float degrees) noexcept;

inline constexpr Render::Creature::BoneMask k_upper_body_bones =
    Render::Creature::BoneMask::of({
        static_cast<std::size_t>(HumanoidBone::Spine),
        static_cast<std::size_t>(HumanoidBone::Chest),
        static_cast<std::size_t>(HumanoidBone::Neck),
        static_cast<std::size_t>(HumanoidBone::Head),
        static_cast<std::size_t>(HumanoidBone::ShoulderL),
        static_cast<std::size_t>(HumanoidBone::UpperArmL),
        static_cast<std::size_t>(HumanoidBone::ForearmL),
        static_cast<std::size_t>(HumanoidBone::HandL),
        static_cast<std::size_t>(HumanoidBone::ShoulderR),
        static_cast<std::size_t>(HumanoidBone::UpperArmR),
        static_cast<std::size_t>(HumanoidBone::ForearmR),
        static_cast<std::size_t>(HumanoidBone::HandR),
    });

inline constexpr Render::Creature::BoneMask k_arm_bones =
    Render::Creature::BoneMask::of({
        static_cast<std::size_t>(HumanoidBone::ShoulderL),
        static_cast<std::size_t>(HumanoidBone::UpperArmL),
        static_cast<std::size_t>(HumanoidBone::ForearmL),
        static_cast<std::size_t>(HumanoidBone::HandL),
        static_cast<std::size_t>(HumanoidBone::ShoulderR),
        static_cast<std::size_t>(HumanoidBone::UpperArmR),
        static_cast<std::size_t>(HumanoidBone::ForearmR),
        static_cast<std::size_t>(HumanoidBone::HandR),
    });

inline constexpr Render::Creature::SkeletonBlendProfile k_humanoid_blend_profile{
    .upper_body = k_upper_body_bones,
    .arms = k_arm_bones,
    .legs = Render::Creature::BoneMask::of({
        static_cast<std::size_t>(HumanoidBone::HipL),
        static_cast<std::size_t>(HumanoidBone::KneeL),
        static_cast<std::size_t>(HumanoidBone::FootL),
        static_cast<std::size_t>(HumanoidBone::HipR),
        static_cast<std::size_t>(HumanoidBone::KneeR),
        static_cast<std::size_t>(HumanoidBone::FootR),
    }),
    .fit_stride = fit_stride_to_pelvis,
    .fit_feet = fit_feet_to_floor,
    .bend_trunk = bend_trunk,
    .turn_trunk = turn_trunk};

} // namespace Render::Humanoid
