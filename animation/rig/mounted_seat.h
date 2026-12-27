#pragma once

#include <QVector3D>

namespace Animation::Rig {

namespace MountedSeat {

inline constexpr QVector3D position{0.0F, 1.6132F, -0.13209F};
// The two straps run together here, just above the pommel.
inline constexpr QVector3D rein_grip{-0.095F, 1.690F, 0.082F};
inline constexpr QVector3D forward{0.0F, 0.0F, 1.0F};
inline constexpr QVector3D right{1.0F, 0.0F, 0.0F};
inline constexpr QVector3D up{0.0F, 1.0F, 0.0F};

// How high a man on his feet has his hips. A rider whose arms do what they do on foot
// is posed with his hips there as well, and hung from the seat by them.
inline constexpr float standing_hips_y = 0.957F;

} // namespace MountedSeat

} // namespace Animation::Rig
