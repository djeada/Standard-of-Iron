#pragma once

#include <QVector3D>

namespace Game::Systems {

// The ground as a body led by hand meets it. Everyone under orders moves by
// navigation cells; a commander the player steers goes by what is drawn and by
// how high his feet are. Nothing lower than a step stops him, no slope stops
// him going down, and water stops him where the player sees its edge.
namespace LedGround {

inline constexpr float k_body_radius = 0.24F;

// What he steps onto without breaking stride, and tucks his feet over in a jump.
inline constexpr float k_step_height = 0.45F;

// Steeper ground than this he can only go down or along.
inline constexpr float k_hill_climb_grade = 2.0F;
inline constexpr float k_mountain_climb_grade = 1.0F;

[[nodiscard]] auto surface_height(float x, float z) -> float;

struct Contact {
  // How deep the body stands in something that blocks it.
  float depth{0.0F};
  // The height its feet come to rest at: the ground, a low stone, a bridge rail.
  float support{0.0F};
};

[[nodiscard]] auto contact(float x, float z, float radius, float feet) -> Contact;

struct Slope {
  float grade{0.0F};
  QVector3D downhill{0.0F, 0.0F, 0.0F};
  bool too_steep{false};
};

// The hillside under him. Level ground, banks and bridges are not slopes.
[[nodiscard]] auto slope_at(float x, float z) -> Slope;

// How steep the ground is there, whatever it is.
[[nodiscard]] auto grade_at(float x, float z) -> float;

// True when a step goes up a face too steep to climb, or over an edge above
// water that he could not climb back up.
[[nodiscard]] auto
refuses_step(const QVector3D& from, const QVector3D& to, float feet) -> bool;

// The step without the part that climbs a face too steep for him: he is
// carried along the foot of it.
[[nodiscard]] auto
along_the_slope(const QVector3D& from, const QVector3D& to, float feet) -> QVector3D;

} // namespace LedGround

} // namespace Game::Systems
