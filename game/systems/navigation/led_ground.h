#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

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
  // World height of the highest reachable surface directly under the feet.
  float support{0.0F};
};

// Stands for every curtain wall at once: a body on the wall walk is beside
// them all, and only what rises beside the deck can stop it.
inline constexpr std::uint64_t k_every_wall = ~std::uint64_t{0};

// Only the wall being crested may be ignored. Gate towers always stay solid.
[[nodiscard]] auto contact(float x,
                           float z,
                           float radius,
                           float feet,
                           std::uint64_t climbing_wall = 0) -> Contact;

// True where a roof stands over open floor at this height: under an arcade.
[[nodiscard]] auto under_roof(float x, float z, float feet) -> bool;

// Probe a landing with the same collisions and support as an ordinary step.
[[nodiscard]] auto
ledge_height(float x,
             float z,
             float radius,
             float feet,
             float max_rise,
             std::uint64_t climbing_wall = 0) -> std::optional<float>;

struct Slope {
  float grade{0.0F};
  QVector3D downhill{0.0F, 0.0F, 0.0F};
  bool too_steep{false};
};

// The hillside under him. Level ground, banks and bridges are not slopes.
[[nodiscard]] auto slope_at(float x, float z) -> Slope;

// How steep the ground is there, whatever it is.
[[nodiscard]] auto grade_at(float x, float z) -> float;

// Where his feet belong on the way over a spot, and how steep that way is. They are
// on their way up to a step before he is there, as a stride would take them.
struct Footing {
  float height{0.0F};
  float grade{0.0F};
};
[[nodiscard]] auto
footing(const QVector3D& at, const QVector3D& way, float feet) -> Footing;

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
