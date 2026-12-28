#pragma once

#include "render/creature/wildlife/wildlife_anatomy.h"
#include "render/creature/wildlife/wildlife_breed.h"

namespace Render::Wildlife {

inline constexpr Anatomy k_monkey_anatomy{
    .hips = {0.0F, 0.365F, -0.185F},
    .chest = {0.0F, 0.405F, 0.150F},
    .legs = mirrored_legs({{0.080F, 0.385F, 0.135F},
                           {0.096F, 0.215F, 0.100F},
                           {0.086F, 0.052F, 0.142F},
                           {0.086F, 0.012F, 0.192F}},
                          {{0.072F, 0.345F, -0.170F},
                           {0.096F, 0.198F, -0.082F},
                           {0.082F, 0.052F, -0.196F},
                           {0.084F, 0.012F, -0.108F}}),
    .withers = {0.0F, 0.450F, 0.140F},
    .poll = {0.0F, 0.545F, 0.225F},
    .muzzle = {0.0F, 0.505F, 0.345F},
    .jaw_hinge = {0.0F, 0.507F, 0.262F},
    .jaw_tip = {0.0F, 0.478F, 0.330F},
    .ear_base = {0.066F, 0.552F, 0.224F},
    .ear_tip = {0.088F, 0.582F, 0.206F},
    .ear_turned = {0.35F, 0.45F, -0.80F},
    .tail_base = {0.0F, 0.402F, -0.240F},
    .tail_mid = {0.0F, 0.396F, -0.262F},
    .tail_tip = {0.0F, 0.384F, -0.280F},
};

[[nodiscard]] auto
grow_monkey(SkinDetail detail) -> std::vector<Render::Creature::Quadruped::MeshNode>;

} // namespace Render::Wildlife
