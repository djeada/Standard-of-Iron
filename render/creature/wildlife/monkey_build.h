#pragma once

#include "render/creature/wildlife/wildlife_anatomy.h"
#include "render/creature/wildlife/wildlife_breed.h"

namespace Render::Wildlife {

inline constexpr Anatomy k_monkey_anatomy{
    .hips = {0.0F, 0.360F, -0.200F},
    .chest = {0.0F, 0.415F, 0.170F},
    .legs = mirrored_legs({{0.086F, 0.390F, 0.140F},
                           {0.092F, 0.220F, 0.108F},
                           {0.086F, 0.046F, 0.150F},
                           {0.086F, 0.014F, 0.204F}},
                          {{0.078F, 0.340F, -0.175F},
                           {0.092F, 0.196F, -0.092F},
                           {0.082F, 0.050F, -0.200F},
                           {0.082F, 0.014F, -0.112F}}),
    .withers = {0.0F, 0.455F, 0.155F},
    .poll = {0.0F, 0.565F, 0.235F},
    .muzzle = {0.0F, 0.535F, 0.356F},
    .jaw_hinge = {0.0F, 0.526F, 0.268F},
    .jaw_tip = {0.0F, 0.506F, 0.340F},
    .ear_base = {0.074F, 0.572F, 0.246F},
    .ear_tip = {0.122F, 0.606F, 0.232F},
    .ear_turned = {0.35F, 0.45F, -0.80F},
    .tail_base = {0.0F, 0.402F, -0.250F},
    .tail_mid = {0.0F, 0.396F, -0.276F},
    .tail_tip = {0.0F, 0.384F, -0.294F},
};

[[nodiscard]] auto
grow_monkey(SkinDetail detail) -> std::vector<Render::Creature::Quadruped::MeshNode>;

} // namespace Render::Wildlife
