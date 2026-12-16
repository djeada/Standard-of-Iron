#pragma once

#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/skeleton_blend_profile.h"

namespace Render::Humanoid {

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
    })};

} // namespace Render::Humanoid
