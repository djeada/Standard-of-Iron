#pragma once

#include "render/creature/wildlife/wildlife_anatomy.h"
#include "render/creature/wildlife/wildlife_breed.h"

namespace Render::Wildlife {

inline constexpr Anatomy k_wolf_anatomy{
    .hips = {0.0F, 0.512F, -0.380F},
    .chest = {0.0F, 0.498F, 0.340F},
    .legs = mirrored_legs({{0.092F, 0.404F, 0.222F},
                           {0.092F, 0.244F, 0.272F},
                           {0.090F, 0.108F, 0.216F},
                           {0.090F, 0.024F, 0.236F}},
                          {{0.098F, 0.438F, -0.222F},
                           {0.098F, 0.286F, -0.140F},
                           {0.096F, 0.134F, -0.256F},
                           {0.096F, 0.024F, -0.220F}}),
    .withers = {0.0F, 0.575F, 0.300F},
    .poll = {0.0F, 0.715F, 0.455F},
    .muzzle = {0.0F, 0.690F, 0.668F},
    .jaw_hinge = {0.0F, 0.683F, 0.515F},
    .jaw_tip = {0.0F, 0.660F, 0.650F},
    .ear_base = {0.058F, 0.770F, 0.432F},
    .ear_tip = {0.086F, 0.872F, 0.440F},
    .ear_turned = {0.42F, 0.30F, -0.80F},
    .tail_base = {0.0F, 0.540F, -0.392F},
    .tail_mid = {0.0F, 0.440F, -0.545F},
    .tail_tip = {0.0F, 0.262F, -0.620F},
};

[[nodiscard]] auto
grow_wolf(SkinDetail detail) -> std::vector<Render::Creature::Quadruped::MeshNode>;

} // namespace Render::Wildlife
