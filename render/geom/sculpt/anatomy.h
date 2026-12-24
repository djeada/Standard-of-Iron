#pragma once

#include <QVector3D>

#include "render/geom/sculpt/field.h"

// The bare parts of carved figures: heads and hands.
namespace Render::GL::Sculpt {

struct Countenance {
  // 0 is carved as a man, 1 as a woman or a youth.
  float soft{0.0F};
  // Hollow cheeks and lines beside the mouth, from 0 to 1.
  float years{0.0F};
};

// Heads share one frame: origin between the ears, x out of the face, y up, z to
// the right ear, about 0.27 from chin to crown. hair.h covers them.
[[nodiscard]] auto face(const QVector3D& p, const Countenance& who = {}) -> float;

// A bare arm with the swell of the forearm; `build` thickens or thins it.
[[nodiscard]] auto arm(const QVector3D& p,
                       const QVector3D& shoulder,
                       const QVector3D& elbow,
                       const QVector3D& wrist,
                       float build) -> float;

// How far each finger is bent, from 0 straight to 1 closed.
struct Fingers {
  float index{0.08F};
  float middle{0.05F};
  float ring{0.10F};
  float little{0.16F};
  float thumb{0.10F};
};

// Hands start at the wrist: x along the fingers, y out of the back of the hand,
// z towards the thumb. As written this is a left hand; flip z for a right one.
// A closed hand holds a shaft that runs along z through (0.062, -0.030).
[[nodiscard]] auto hand(const QVector3D& p, const Fingers& fingers) -> float;

inline constexpr Fingers k_open{};
inline constexpr Fingers k_grip{1.0F, 1.0F, 1.0F, 1.0F, 1.0F};
inline constexpr Fingers k_pointing{0.0F, 0.96F, 1.0F, 1.0F, 1.0F};
// Laid over a pommel.
inline constexpr Fingers k_resting{0.55F, 0.52F, 0.55F, 0.62F, 0.45F};

} // namespace Render::GL::Sculpt
