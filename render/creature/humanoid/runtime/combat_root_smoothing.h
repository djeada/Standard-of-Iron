#pragma once

#include <QVector2D>

#include <algorithm>
#include <cmath>

namespace Render::Humanoid {

// How far a fighter's body is off its footing: carried by his lunge or by the
// blow he took, leant into his swing, and giving way over the hips.
struct CombatRootPose {
  // Metres over the ground, in the world's axes.
  QVector2D offset{};
  float pitch_degrees{0.0F};
  // The way the trunk bends, in the world's axes, as long as the bend is in
  // degrees, and how far the shoulders come round to his right.
  QVector2D give_degrees{};
  float turn_degrees{0.0F};
  // His own blow carries him.
  bool in_a_swing{false};
};

inline constexpr float k_combat_root_max_dt = 0.1F;

[[nodiscard]] inline auto length_of(float value) -> float {
  return std::abs(value);
}
[[nodiscard]] inline auto length_of(const QVector2D& value) -> float {
  return value.length();
}

// How far a body is behind its pose, and how fast that is changing. The pose may
// move at up to `fastest` a second and the body moves with it. What the pose jumps
// beyond that the body makes up for like a soft spring, so a dropped lunge is walked
// out of and never popped out of.
template <typename Value>
struct CombatRootLag {
  Value behind{};
  Value drift{};

  [[nodiscard]] auto
  after(const Value& step, float fastest, float dt) const -> CombatRootLag {
    constexpr float k_settle_seconds = 0.07F;
    float const length = length_of(step);
    float const jumped = std::max(0.0F, length - (fastest * dt));
    Value const from = length > 0.0F ? behind + (step * (jumped / length)) : behind;
    Value const pull = drift + (from / k_settle_seconds);
    float const left = std::exp(-dt / k_settle_seconds);
    return {.behind = (from + (pull * dt)) * left,
            .drift = (drift - (pull * (dt / k_settle_seconds))) * left};
  }
};

// The pose wanted when the body was drawn last, and how far behind it the body was.
struct CombatRootMemory {
  float time{0.0F};
  CombatRootPose wanted{};
  CombatRootLag<QVector2D> offset{};
  CombatRootLag<float> pitch{};
  QVector2D give_behind{};
  float turn_behind{0.0F};

  [[nodiscard]] auto shown() const -> CombatRootPose {
    return {.offset = wanted.offset - offset.behind,
            .pitch_degrees = wanted.pitch_degrees - pitch.behind,
            .give_degrees = wanted.give_degrees - give_behind,
            .turn_degrees = wanted.turn_degrees - turn_behind};
  }
};

[[nodiscard]] inline auto follow_combat_root(const CombatRootMemory& last,
                                             const CombatRootPose& wanted,
                                             float time) -> CombatRootMemory {
  constexpr float k_fastest_shift = 1.5F;
  constexpr float k_fastest_lean_degrees = 60.0F;
  // Short enough for a blow to show on the next frame, long enough for a second
  // one, or a reaction cut short, to run on from where the trunk is.
  constexpr float k_give_seconds = 0.03F;
  float const dt = std::clamp(time - last.time, 0.0F, k_combat_root_max_dt);
  float const still_behind = std::exp(-dt / k_give_seconds);
  // A swing cut short, or one that comes back halfway from under a flinch, is a cut
  // from one pose to another and no movement of his.
  float const moves = wanted.in_a_swing == last.wanted.in_a_swing ? 1.0F : 0.0F;
  return {.time = std::max(last.time, time),
          .wanted = wanted,
          .offset = last.offset.after(
              wanted.offset - last.wanted.offset, moves * k_fastest_shift, dt),
          .pitch = last.pitch.after(wanted.pitch_degrees - last.wanted.pitch_degrees,
                                    moves * k_fastest_lean_degrees,
                                    dt),
          .give_behind =
              (last.give_behind + wanted.give_degrees - last.wanted.give_degrees) *
              still_behind,
          .turn_behind =
              (last.turn_behind + wanted.turn_degrees - last.wanted.turn_degrees) *
              still_behind};
}

} // namespace Render::Humanoid
