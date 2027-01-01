#pragma once

#include <QVector3D>

#include <limits>
#include <optional>

#include "game/core/commander_flight.h"

namespace Game::Systems {

// The ground as a body led by hand meets it. Everyone under orders moves by
// navigation cells; a commander the player steers goes by what is drawn and by
// how high his feet are. Nothing lower than a step stops him, no slope stops
// him going down, and water stops him where the player sees its edge.
namespace LedGround {

inline constexpr float k_body_radius = 0.24F;
inline constexpr float k_body_height = 1.12F;
inline constexpr float k_open_sky = std::numeric_limits<float>::infinity();

inline constexpr float k_step_height = k_commander_step_height;

// Steeper ground than this he can only go down or along.
inline constexpr float k_hill_climb_grade = 2.0F;
inline constexpr float k_mountain_climb_grade = 1.0F;

[[nodiscard]] auto surface_height(float x, float z) -> float;

struct BuildingFloor {
  float elevation{0.0F};
  bool near_building{false};
};

// Elevation is relative to terrain under the soldier. Reach only expands
// the proximity check, never the portion of his foot that touches a floor.
[[nodiscard]] auto
building_floor(float x, float z, float reach, float offset = 0.0F) -> BuildingFloor;

[[nodiscard]] inline auto
building_elevation(float x, float z, float offset = 0.0F) -> float {
  return building_floor(x, z, 0.0F, offset).elevation;
}

struct Contact {
  // How deep the body stands in something that blocks it.
  float depth{0.0F};
  // World height of the highest reachable surface directly under the feet.
  float support{0.0F};
  // World height of the lowest thing that hangs over his head.
  float ceiling{k_open_sky};
  // The quay carries him across the cut bank, up to its actual edge.
  bool on_quay{false};
};

// The rider's head is higher than a walker's by the lift of the saddle.
[[nodiscard]] auto
contact(float x, float z, float radius, float feet, float lift = 0.0F) -> Contact;

// Whether a man gets straight from here to there on his feet alone: over sand, up
// steps and down a drop, but with no wall to climb. Heights are those of the feet.
[[nodiscard]] auto walks_across(const QVector3D& from, const QVector3D& to) -> bool;

// A continuous check of the solid parts between two ground samples.
[[nodiscard]] auto clears_buildings(const QVector3D& from,
                                    const QVector3D& to,
                                    float radius,
                                    float feet,
                                    float lift) -> bool;

// True where a building hangs something over the street between these two heights.
[[nodiscard]] auto
hung_over(float x, float z, float radius, float low, float high) -> bool;

// True where a roof stands over open floor at this height: under an arcade.
[[nodiscard]] auto under_roof(float x, float z, float feet) -> bool;

// Probe a landing with the same collisions and support as an ordinary step. What hangs
// over the street is met from where his feet are now: it is no ledge to climb to.
[[nodiscard]] auto ledge_height(
    float x, float z, float radius, float feet, float max_rise) -> std::optional<float>;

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
  // The actual floor here, before anticipating the next step.
  float support{0.0F};
  float grade{0.0F};
  float ceiling{k_open_sky};
};
[[nodiscard]] auto footing(const QVector3D& at,
                           const QVector3D& way,
                           float feet,
                           float lift = 0.0F) -> Footing;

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
