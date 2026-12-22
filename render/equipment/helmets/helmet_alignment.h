#pragma once

#include <QVector3D>

namespace Render::GL {

// Fitted hair, textile wraps and hats are modelled on the bare head.
inline constexpr QVector3D k_headwear_local_offset{0.0F, 0.225F, 0.0F};
inline constexpr float k_headwear_uniform_scale = 0.8F;

// The forged shells have deep cheek guards and a low brow. Seat their
// inner edge on the forehead and keep the opening clear of the eyes.
inline constexpr QVector3D k_helmet_local_offset{0.0F, 0.605F, 0.0F};
inline constexpr float k_helmet_uniform_scale = 0.68F;

} // namespace Render::GL
