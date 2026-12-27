#pragma once

#include <array>

#include "key.h"

namespace Animation::Traversal {

// Beside the horse he faces its flank. He turns to its head as his leg goes over.
inline constexpr auto k_mount_path = std::to_array<PathKey>({
    {0.0F, -0.78F, -0.76F, 90.0F},
    {0.15F, -0.66F, -0.76F, 90.0F},
    {0.25F, -0.62F, -0.70F, 90.0F},
    {0.37F, -0.55F, -0.33F, 88.0F},
    {0.49F, -0.42F, 0.0F, 78.0F},
    {0.61F, -0.22F, 0.14F, 50.0F},
    {0.73F, -0.07F, 0.09F, 20.0F},
    {0.88F, 0.0F, 0.0F, 2.0F},
    {1.0F, 0.0F, 0.0F, 0.0F},
});

// Both hands on its back, a dip in the knees, up on straight arms, the right leg over
// its croup and down into the seat. From its other flank it is the same in a mirror.
inline constexpr auto k_mount = std::to_array<Key>({
    {.phase = 0.0F,
     .hips = {0.0F, 0.94F, 0.0F},
     .pitch = 5.0F,
     .look = -8.0F,
     .arm_l = {92.0F, 10.0F, 0.0F, 46.0F},
     .arm_r = {92.0F, 10.0F, 0.0F, 46.0F},
     .leg_l = {10.0F, 5.0F, 0.0F, 14.0F},
     .leg_r = {-6.0F, 5.0F, 0.0F, 12.0F}},
    {.phase = 0.14F,
     .hips = {0.0F, 0.78F, -0.07F},
     .pitch = 24.0F,
     .look = -34.0F,
     .arm_l = {128.0F, 12.0F, 0.0F, 22.0F},
     .arm_r = {128.0F, 12.0F, 0.0F, 22.0F},
     .leg_l = {56.0F, 8.0F, 0.0F, 82.0F},
     .leg_r = {46.0F, 8.0F, 0.0F, 78.0F}},
    {.phase = 0.25F,
     .hips = {0.0F, 0.96F, 0.0F},
     .pitch = 10.0F,
     .look = -18.0F,
     .arm_l = {92.0F, 18.0F, 0.0F, 70.0F},
     .arm_r = {92.0F, 18.0F, 0.0F, 70.0F},
     .leg_l = {-6.0F, 4.0F, 0.0F, 8.0F},
     .leg_r = {-12.0F, 6.0F, 0.0F, 8.0F},
     .toe_l = -52.0F,
     .toe_r = -56.0F},
    {.phase = 0.38F,
     .hips = {0.0F, 0.95F, 0.0F},
     .roll = -8.0F,
     .pitch = 32.0F,
     .look = -28.0F,
     .arm_l = {34.0F, 26.0F, 0.0F, 88.0F},
     .arm_r = {34.0F, 26.0F, 0.0F, 88.0F},
     .leg_l = {4.0F, 2.0F, 0.0F, 24.0F},
     .leg_r = {-24.0F, 30.0F, 0.0F, 30.0F},
     .toe_l = -44.0F,
     .toe_r = -44.0F},
    {.phase = 0.48F,
     .hips = {0.0F, 0.95F, 0.0F},
     .roll = -26.0F,
     .pitch = 40.0F,
     .lean = 14.0F,
     .look = -30.0F,
     .arm_l = {20.0F, 16.0F, 0.0F, 24.0F},
     .arm_r = {10.0F, 22.0F, 0.0F, 34.0F},
     .leg_l = {4.0F, -14.0F, 0.0F, 14.0F},
     .leg_r = {-20.0F, 78.0F, 0.0F, 26.0F},
     .toe_l = -38.0F,
     .toe_r = -40.0F},
    {.phase = 0.57F,
     .hips = {0.0F, 0.96F, 0.0F},
     .roll = -26.0F,
     .pitch = 38.0F,
     .lean = 14.0F,
     .look = -28.0F,
     .arm_l = {28.0F, 14.0F, 0.0F, 20.0F},
     .arm_r = {20.0F, 40.0F, 0.0F, 34.0F},
     .leg_l = {8.0F, -8.0F, 0.0F, 14.0F},
     .leg_r = {-6.0F, 92.0F, 0.0F, 20.0F},
     .toe_l = -34.0F,
     .toe_r = -36.0F},
    {.phase = 0.66F,
     .hips = {0.0F, 0.96F, 0.0F},
     .roll = -14.0F,
     .pitch = 28.0F,
     .lean = 7.0F,
     .look = -20.0F,
     .arm_l = {32.0F, 14.0F, 0.0F, 26.0F},
     .arm_r = {34.0F, 44.0F, 0.0F, 44.0F},
     .leg_l = {12.0F, 8.0F, 0.0F, 20.0F},
     .leg_r = {16.0F, 78.0F, 0.0F, 26.0F},
     .toe_l = -28.0F,
     .toe_r = -30.0F},
    {.phase = 0.77F,
     .hips = {0.0F, 0.96F, 0.0F},
     .roll = -3.0F,
     .pitch = 16.0F,
     .look = -12.0F,
     .arm_l = {34.0F, 12.0F, 0.0F, 38.0F},
     .arm_r = {36.0F, 32.0F, 0.0F, 66.0F},
     .leg_l = {26.0F, 25.0F, 0.0F, 40.0F},
     .leg_r = {32.0F, 46.0F, 0.0F, 40.0F},
     .toe_l = -18.0F,
     .toe_r = -18.0F},
    {.phase = 0.89F,
     .hips = {0.0F, 0.93F, 0.0F},
     .pitch = 9.0F,
     .look = -6.0F,
     .arm_l = {22.0F, 10.0F, 0.0F, 72.0F},
     .arm_r = {30.0F, 26.0F, 0.0F, 98.0F},
     .leg_l = {40.0F, 27.0F, 0.0F, 66.0F},
     .leg_r = {40.0F, 27.0F, 0.0F, 66.0F}},
    {.phase = 1.0F,
     .hips = {0.0F, 0.957F, 0.0F},
     .pitch = 1.0F,
     .arm_l = {14.0F, 12.0F, 0.0F, 80.0F},
     .arm_r = {26.0F, 34.0F, 0.0F, 120.0F},
     .leg_l = {36.0F, 27.0F, 0.0F, 60.0F},
     .leg_r = {36.0F, 27.0F, 0.0F, 60.0F}},
});

inline constexpr auto k_mount_left_holds = std::to_array<Hold>({
    {Limb::HandL, 0.10F, 0.78F, {-0.16F, 0.88F, 0.30F}},
    {Limb::HandR, 0.10F, 0.52F, {-0.16F, 0.86F, -0.18F}},
    {Limb::FootL, 0.0F, 0.21F, {-0.70F, -0.76F, 0.11F}, 0.0F},
    {Limb::FootR, 0.0F, 0.22F, {-0.86F, -0.76F, -0.11F}, -6.0F},
    {Limb::FootL, 0.90F, 1.0F, {-0.33F, 0.13F, 0.10F}, 0.0F},
    {Limb::FootR, 0.90F, 1.0F, {0.33F, 0.13F, 0.10F}, 0.0F},
});

template <std::size_t N>
constexpr auto mirrored(std::array<Hold, N> holds) -> std::array<Hold, N> {
  constexpr std::array k_other_side{Limb::HandR, Limb::HandL, Limb::FootR, Limb::FootL};
  for (auto& hold : holds) {
    hold.limb = k_other_side[static_cast<std::size_t>(hold.limb)];
    hold.at.x = -hold.at.x;
  }
  return holds;
}
inline constexpr auto k_mount_right_holds = mirrored(k_mount_left_holds);

} // namespace Animation::Traversal
