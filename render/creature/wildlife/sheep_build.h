#pragma once

#include "render/creature/wildlife/wildlife_anatomy.h"
#include "render/creature/wildlife/wildlife_breed.h"

namespace Render::Wildlife {

inline constexpr Anatomy k_sheep_anatomy{
    .hips = {0.0F, 0.430F, -0.300F},
    .chest = {0.0F, 0.448F, 0.280F},
    .legs = mirrored_legs({{0.098F, 0.308F, 0.180F},
                           {0.096F, 0.166F, 0.212F},
                           {0.094F, 0.052F, 0.172F},
                           {0.094F, 0.006F, 0.186F}},
                          {{0.106F, 0.312F, -0.196F},
                           {0.104F, 0.196F, -0.150F},
                           {0.102F, 0.060F, -0.218F},
                           {0.102F, 0.006F, -0.200F}}),
    .withers = {0.0F, 0.472F, 0.240F},
    .poll = {0.0F, 0.636F, 0.352F},
    .muzzle = {0.0F, 0.560F, 0.506F},
    .jaw_hinge = {0.0F, 0.596F, 0.392F},
    .jaw_tip = {0.0F, 0.538F, 0.488F},
    .ear_base = {0.052F, 0.646F, 0.344F},
    .ear_tip = {0.160F, 0.622F, 0.326F},
    .ear_turned = {0.80F, 0.34F, 0.22F},
    .tail_base = {0.0F, 0.512F, -0.316F},
    .tail_mid = {0.0F, 0.440F, -0.356F},
    .tail_tip = {0.0F, 0.366F, -0.364F},
};

[[nodiscard]] auto
grow_sheep(SkinDetail detail) -> std::vector<Render::Creature::Quadruped::MeshNode>;

// How far down the head is at each point of the grazing clip.
[[nodiscard]] auto sheep_graze_amount(float phase) noexcept -> float;

} // namespace Render::Wildlife
