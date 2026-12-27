#pragma once

#include <array>

#include "key.h"

namespace Animation::Traversal {

// The body goes up a face this far out from it.
inline constexpr float k_wall_distance = 0.42F;
// With a hand stretched to its hold the feet are this far below it.
inline constexpr float k_hang_height = -1.87F;
// One cycle of climbing is a pull with each hand.
inline constexpr float k_climb_rise = 1.46F;
inline constexpr float k_wall_run_rise = 2.47F;

inline constexpr auto k_wall_run_path = std::to_array<PathKey>({
    {0.0F, -1.00F, 0.0F},
    {0.08F, -0.85F, 0.0F},
    {0.20F, -0.70F, 0.0F},
    {0.36F, -0.59F, 0.0F},
    {0.56F, -0.49F, 0.0F},
    {0.76F, -0.44F, 0.0F},
    {0.92F, -k_wall_distance, 0.0F},
    {1.0F, -k_wall_distance, 0.0F},
});

// He comes into the pull-up already rising and leaves it already walking, so
// the first and the last key lie outside the move.
inline constexpr auto k_mantle_path = std::to_array<PathKey>({
    {-0.10F, -k_wall_distance, k_hang_height - 0.10F},
    {0.0F, -k_wall_distance, k_hang_height},
    {0.14F, -0.42F, -1.66F},
    {0.34F, -0.42F, -1.24F},
    {0.50F, -0.34F, -0.84F},
    {0.64F, -0.14F, -0.46F},
    {0.80F, 0.12F, -0.10F},
    {0.90F, 0.29F, 0.0F},
    {1.0F, 0.48F, 0.0F},
    {1.10F, 0.66F, 0.0F},
});

// The pose a hand has just caught its hold in: the left stretched up, the
// right on the hold below it, the right foot high and about to push.
inline constexpr Key k_caught{
    .hips = {-0.04F, 0.957F, 0.08F},
    .pitch = 8.0F,
    .lean = -12.0F,
    .twist = 14.0F,
    .look = -22.0F,
    .arm_l = {20.0F, 70.0F, 0.0F, 60.0F},
    .arm_r = {-30.0F, 50.0F, 0.0F, 100.0F},
    .leg_l = {4.0F, 14.0F, 0.0F, 26.0F},
    .leg_r = {32.0F, 74.0F, 0.0F, 100.0F},
    .toe_l = -30.0F,
    .toe_r = 0.0F,
};

// Half way through a pull the holding arm is bent and the free one is on its
// way up past the chest.
inline constexpr Key k_hauling{
    .hips = {-0.05F, 0.957F, 0.08F},
    .pitch = 6.0F,
    .lean = 2.0F,
    .twist = 2.0F,
    .look = -28.0F,
    .arm_l = {4.0F, 62.0F, 0.0F, 110.0F},
    .arm_r = {28.0F, 76.0F, 0.0F, 92.0F},
    .leg_l = {30.0F, 66.0F, 0.0F, 92.0F},
    .leg_r = {24.0F, 52.0F, 0.0F, 52.0F},
    .toe_l = -20.0F,
    .toe_r = 0.0F,
};

inline constexpr auto k_climb = std::to_array<Key>({
    at_phase(k_caught, 0.0F),
    at_phase(k_hauling, 0.25F),
    mirrored(k_caught, 0.5F),
    mirrored(k_hauling, 0.75F),
    at_phase(k_caught, 1.0F),
});

inline constexpr float k_pull = 0.5F * k_climb_rise;
inline constexpr PoseVec3 k_hold_l{-0.20F, 0.0F, -0.02F};
inline constexpr PoseVec3 k_hold_r{0.20F, 0.0F, -0.02F};
inline constexpr PoseVec3 k_step_l{-0.14F, -1.33F, -0.16F};
inline constexpr PoseVec3 k_step_r{0.14F, -1.33F, -0.16F};

constexpr auto higher(PoseVec3 at, float pulls) -> PoseVec3 {
  return {at.x, at.y + (pulls * k_pull), at.z};
}

inline constexpr auto k_climb_holds = std::to_array<Hold>({
    {Limb::HandL, 0.0F, 0.53F, k_hold_l},
    {Limb::HandL, 1.0F, 1.53F, higher(k_hold_l, 2.0F)},
    {Limb::HandR, -0.5F, 0.03F, higher(k_hold_r, -1.0F)},
    {Limb::HandR, 0.5F, 1.03F, higher(k_hold_r, 1.0F)},
    {Limb::FootL, -0.48F, -0.14F, higher(k_step_l, -1.0F), 25.0F},
    {Limb::FootL, 0.52F, 0.86F, higher(k_step_l, 1.0F), 25.0F},
    {Limb::FootL, 1.52F, 1.86F, higher(k_step_l, 3.0F), 25.0F},
    {Limb::FootR, -0.98F, -0.64F, higher(k_step_r, -2.0F), 25.0F},
    {Limb::FootR, 0.02F, 0.36F, k_step_r, 25.0F},
    {Limb::FootR, 1.02F, 1.36F, higher(k_step_r, 2.0F), 25.0F},
});

// Off the ground with the right foot, then left, right and left up the stone.
inline constexpr Key k_springing_up{
    .hips = {0.0F, 0.93F, 0.04F},
    .pitch = 8.0F,
    .twist = -10.0F,
    .look = -14.0F,
    .arm_l = {-42.0F, 16.0F, 0.0F, 60.0F},
    .arm_r = {62.0F, 12.0F, 0.0F, 70.0F},
    .leg_l = {86.0F, 8.0F, 0.0F, 66.0F},
    .leg_r = {-26.0F, 4.0F, 0.0F, 10.0F},
    .toe_l = 10.0F,
    .toe_r = -45.0F,
};
inline constexpr Key k_stepping_up{
    .hips = {0.02F, 0.94F, 0.0F},
    .pitch = -8.0F,
    .twist = 4.0F,
    .look = -24.0F,
    .arm_l = {96.0F, 20.0F, 0.0F, 62.0F},
    .arm_r = {-20.0F, 22.0F, 0.0F, 70.0F},
    .leg_l = {-6.0F, 6.0F, 0.0F, 46.0F},
    .leg_r = {74.0F, 10.0F, 0.0F, 66.0F},
    .toe_l = -40.0F,
    .toe_r = 0.0F,
};

inline constexpr auto k_wall_run = std::to_array<Key>({
    at_phase(k_springing_up, 0.0F),
    mirrored(k_stepping_up, 0.12F),
    {.phase = 0.25F,
     .hips = {0.01F, 0.94F, 0.0F},
     .pitch = -6.0F,
     .twist = 8.0F,
     .look = -22.0F,
     .arm_l = {58.0F, 18.0F, 0.0F, 74.0F},
     .arm_r = {-34.0F, 20.0F, 0.0F, 66.0F},
     .leg_l = {28.0F, 6.0F, 0.0F, 22.0F},
     .leg_r = {80.0F, 9.0F, 0.0F, 84.0F},
     .toe_l = -34.0F,
     .toe_r = 6.0F},
    at_phase(k_stepping_up, 0.36F),
    {.phase = 0.49F,
     .hips = {0.02F, 0.957F, 0.02F},
     .pitch = -7.0F,
     .twist = -8.0F,
     .look = -28.0F,
     .arm_l = {40.0F, 26.0F, 0.0F, 84.0F},
     .arm_r = {108.0F, 22.0F, 0.0F, 58.0F},
     .leg_l = {84.0F, 12.0F, 0.0F, 90.0F},
     .leg_r = {16.0F, 8.0F, 0.0F, 22.0F},
     .toe_l = 0.0F,
     .toe_r = -30.0F},
    {.phase = 0.61F,
     .hips = {-0.02F, 0.957F, 0.06F},
     .pitch = -3.0F,
     .twist = -10.0F,
     .look = -30.0F,
     .arm_l = {30.0F, 32.0F, 0.0F, 100.0F},
     .arm_r = {163.0F, -12.0F, 0.0F, 13.0F},
     .leg_l = {62.0F, 14.0F, 0.0F, 70.0F},
     .leg_r = {4.0F, 8.0F, 0.0F, 40.0F},
     .toe_l = 0.0F,
     .toe_r = -34.0F},
    {.phase = 0.76F,
     .hips = {-0.02F, 0.957F, 0.09F},
     .pitch = 1.0F,
     .lean = 4.0F,
     .twist = -8.0F,
     .look = -28.0F,
     .arm_l = {92.0F, 36.0F, 0.0F, 66.0F},
     .arm_r = {148.0F, -40.0F, 0.0F, 24.0F},
     .leg_l = {10.0F, 10.0F, 0.0F, 18.0F},
     .leg_r = {34.0F, 18.0F, 0.0F, 74.0F},
     .toe_l = -26.0F,
     .toe_r = -20.0F},
    {.phase = 0.895F,
     .hips = {-0.02F, 0.957F, 0.10F},
     .pitch = 5.0F,
     .lean = -5.0F,
     .twist = 5.0F,
     .look = -24.0F,
     .arm_l = {130.0F, 42.0F, 0.0F, 40.0F},
     .arm_r = {70.0F, 45.0F, 0.0F, 70.0F},
     .leg_l = {2.0F, 12.0F, 0.0F, 26.0F},
     .leg_r = {62.0F, 30.0F, 0.0F, 92.0F},
     .toe_l = -30.0F,
     .toe_r = -10.0F},
    at_phase(k_caught, 1.0F),
});

inline constexpr auto k_wall_run_holds = std::to_array<Hold>({
    {Limb::FootL, 0.04F, 0.22F, {-0.11F, -3.62F, -0.13F}, 60.0F},
    {Limb::FootL, 0.54F, 0.71F, {-0.11F, -2.38F, -0.13F}, 50.0F},
    {Limb::FootL, 1.5F, 1.8F, higher(k_step_l, 1.0F), 25.0F},
    {Limb::FootR, 0.30F, 0.47F, {0.11F, -3.00F, -0.13F}, 56.0F},
    {Limb::FootR, 0.99F, 1.0F, k_step_r, 25.0F},
    {Limb::HandR, 0.85F, 1.0F, higher(k_hold_r, -1.0F)},
    {Limb::HandL, 1.0F, 1.0F, k_hold_l},
});

inline constexpr auto k_mantle = std::to_array<Key>({
    at_phase(k_caught, 0.0F),
    {.phase = 0.16F,
     .hips = {0.0F, 0.95F, 0.08F},
     .pitch = 6.0F,
     .look = -22.0F,
     .arm_l = {100.0F, 45.0F, 0.0F, 70.0F},
     .arm_r = {100.0F, 45.0F, 0.0F, 70.0F},
     .leg_l = {56.0F, 26.0F, 0.0F, 84.0F},
     .leg_r = {40.0F, 20.0F, 0.0F, 58.0F},
     .toe_l = 0.0F,
     .toe_r = 0.0F},
    {.phase = 0.34F,
     .hips = {0.0F, 0.92F, 0.08F},
     .pitch = 16.0F,
     .look = -20.0F,
     .arm_l = {-10.0F, 50.0F, 0.0F, 120.0F},
     .arm_r = {-10.0F, 50.0F, 0.0F, 120.0F},
     .leg_l = {44.0F, 24.0F, 0.0F, 70.0F},
     .leg_r = {4.0F, 10.0F, 0.0F, 14.0F},
     .toe_l = 0.0F,
     .toe_r = -20.0F},
    {.phase = 0.48F,
     .hips = {0.0F, 0.80F, 0.06F},
     .pitch = 42.0F,
     .look = -26.0F,
     .arm_l = {-46.0F, 40.0F, 0.0F, 90.0F},
     .arm_r = {-46.0F, 40.0F, 0.0F, 90.0F},
     .leg_l = {8.0F, 10.0F, 0.0F, 18.0F},
     .leg_r = {58.0F, 34.0F, 0.0F, 96.0F},
     .toe_l = -20.0F,
     .toe_r = 0.0F},
    {.phase = 0.64F,
     .hips = {0.01F, 0.64F, 0.03F},
     .pitch = 54.0F,
     .look = -30.0F,
     .arm_l = {-10.0F, 16.0F, 0.0F, 14.0F},
     .arm_r = {-10.0F, 16.0F, 0.0F, 14.0F},
     .leg_l = {-8.0F, 8.0F, 0.0F, 24.0F},
     .leg_r = {104.0F, 34.0F, 0.0F, 126.0F},
     .toe_l = -40.0F,
     .toe_r = 0.0F},
    {.phase = 0.80F,
     .hips = {0.03F, 0.64F, 0.05F},
     .pitch = 40.0F,
     .twist = -6.0F,
     .look = -22.0F,
     .arm_l = {-30.0F, 24.0F, 0.0F, 40.0F},
     .arm_r = {20.0F, 22.0F, 0.0F, 60.0F},
     .leg_l = {30.0F, 10.0F, 0.0F, 92.0F},
     .leg_r = {70.0F, 20.0F, 0.0F, 90.0F},
     .toe_l = -30.0F,
     .toe_r = 0.0F},
    {.phase = 0.90F,
     .hips = {0.02F, 0.78F, 0.03F},
     .pitch = 26.0F,
     .twist = -10.0F,
     .look = -12.0F,
     .arm_l = {-34.0F, 18.0F, 0.0F, 48.0F},
     .arm_r = {36.0F, 14.0F, 0.0F, 66.0F},
     .leg_l = {62.0F, 6.0F, 0.0F, 70.0F},
     .leg_r = {20.0F, 10.0F, 0.0F, 40.0F},
     .toe_l = 0.0F,
     .toe_r = -10.0F},
    {.phase = 1.0F,
     .hips = {0.0F, 0.90F, 0.0F},
     .pitch = 11.0F,
     .twist = -8.0F,
     .look = -5.0F,
     .arm_l = {-30.0F, 12.0F, 0.0F, 46.0F},
     .arm_r = {34.0F, 10.0F, 0.0F, 62.0F},
     .leg_l = {30.0F, 4.0F, 0.0F, 14.0F},
     .leg_r = {-22.0F, 4.0F, 0.0F, 10.0F},
     .toe_l = 6.0F,
     .toe_r = -30.0F},
});

inline constexpr auto k_mantle_holds = std::to_array<Hold>({
    {Limb::HandL, 0.0F, 0.69F, {-0.20F, 0.02F, 0.06F}},
    {Limb::HandR, 0.0F, 0.03F, higher(k_hold_r, -1.0F)},
    {Limb::HandR, 0.15F, 0.66F, {0.22F, 0.02F, 0.06F}},
    {Limb::FootR, 0.0F, 0.30F, k_step_r, 25.0F},
    {Limb::FootR, 0.66F, 0.97F, {0.13F, 0.0F, 0.17F}, 0.0F},
    {Limb::FootL, -0.4F, -0.02F, higher(k_step_l, -1.0F), 25.0F},
    {Limb::FootL, 0.18F, 0.46F, {-0.14F, -0.98F, -0.16F}, 25.0F},
    {Limb::FootL, 0.97F, 1.0F, {-0.10F, 0.0F, 0.76F}, 4.0F},
});

} // namespace Animation::Traversal
