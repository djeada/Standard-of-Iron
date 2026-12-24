#include "traversal_manifest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>

#include "animation/pose_curve.h"
#include "animation/rig/pose_fk.h"

namespace Animation {
namespace {

using PoseFk::limb_segments;
using PoseFk::LimbAim;
using PoseFk::Mat3;
using PoseFk::multiply;
using PoseFk::radians;
using PoseFk::rot_x;
using PoseFk::rot_y;
using PoseFk::rot_z;
using PoseFk::smoothstep;
using PoseFk::sub;
using PoseFk::transform;
using Limb = TraversalLimb;
using Hold = TraversalHold;

// Angles are in degrees. `tip`, `roll` and `turn` take the whole body with them,
// `pitch`, `lean` and `twist` only what is above the hips.
struct Key {
  float phase{0.0F};
  PoseVec3 hips{};
  float tip{0.0F};
  float roll{0.0F};
  float turn{0.0F};
  float pitch{0.0F};
  float lean{0.0F};
  float twist{0.0F};
  float look{0.0F};
  LimbAim arm_l{};
  LimbAim arm_r{};
  LimbAim leg_l{};
  LimbAim leg_r{};
  float toe_l{0.0F};
  float toe_r{0.0F};
};

struct PathKey {
  float phase{0.0F};
  float forward{0.0F};
  float up{0.0F};
  float turn{0.0F};
};

// The body goes up a face this far out from it.
constexpr float k_wall_distance = 0.42F;
// With a hand stretched to its hold the feet are this far below it.
constexpr float k_hang_height = -1.87F;
// One cycle of climbing is a pull with each hand.
constexpr float k_climb_rise = 1.46F;
constexpr float k_wall_run_rise = 2.47F;
constexpr float k_vault_from = -1.5F;
constexpr float k_vault_to = 1.9F;
constexpr float k_tumble_length = 3.3F;

constexpr std::array<PathKey, 8> k_wall_run_path{{
    {0.0F, -1.00F, 0.0F},
    {0.08F, -0.85F, 0.0F},
    {0.20F, -0.70F, 0.0F},
    {0.36F, -0.59F, 0.0F},
    {0.56F, -0.49F, 0.0F},
    {0.76F, -0.44F, 0.0F},
    {0.92F, -k_wall_distance, 0.0F},
    {1.0F, -k_wall_distance, 0.0F},
}};

// He comes into the pull-up already rising and leaves it already walking, so
// the first and the last key lie outside the move.
constexpr std::array<PathKey, 10> k_mantle_path{{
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
}};

constexpr std::array<PathKey, 8> k_vault_path{{
    {0.0F, 0.0F, -1.0F},
    {0.12F, 0.0F, -0.93F},
    {0.30F, 0.0F, -0.62F},
    {0.43F, 0.0F, -0.54F},
    {0.58F, 0.0F, -0.62F},
    {0.72F, 0.0F, -0.82F},
    {0.85F, 0.0F, -1.0F},
    {1.0F, 0.0F, -1.0F},
}};

// Beside the horse he faces its flank. He turns to its head as his leg goes over.
constexpr std::array<PathKey, 9> k_mount_path{{
    {0.0F, -0.78F, -0.76F, 90.0F},
    {0.15F, -0.66F, -0.76F, 90.0F},
    {0.25F, -0.62F, -0.70F, 90.0F},
    {0.37F, -0.55F, -0.33F, 88.0F},
    {0.49F, -0.42F, 0.0F, 78.0F},
    {0.61F, -0.22F, 0.14F, 50.0F},
    {0.73F, -0.07F, 0.09F, 20.0F},
    {0.88F, 0.0F, 0.0F, 2.0F},
    {1.0F, 0.0F, 0.0F, 0.0F},
}};

// The pose a hand has just caught its hold in: the left stretched up, the
// right on the hold below it, the right foot high and about to push.
constexpr Key k_caught{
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

constexpr auto at_phase(Key key, float phase) -> Key {
  key.phase = phase;
  return key;
}

constexpr auto mirrored(const Key& key, float phase) -> Key {
  Key out = key;
  out.phase = phase;
  out.hips.x = -key.hips.x;
  out.roll = -key.roll;
  out.turn = -key.turn;
  out.lean = -key.lean;
  out.twist = -key.twist;
  out.arm_l = key.arm_r;
  out.arm_r = key.arm_l;
  out.leg_l = key.leg_r;
  out.leg_r = key.leg_l;
  out.toe_l = key.toe_r;
  out.toe_r = key.toe_l;
  return out;
}

// Half way through a pull the holding arm is bent and the free one is on its
// way up past the chest.
constexpr Key k_hauling{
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

constexpr std::array<Key, 5> k_climb{{
    at_phase(k_caught, 0.0F),
    at_phase(k_hauling, 0.25F),
    mirrored(k_caught, 0.5F),
    mirrored(k_hauling, 0.75F),
    at_phase(k_caught, 1.0F),
}};

constexpr float k_pull = 0.5F * k_climb_rise;
constexpr PoseVec3 k_hold_l{-0.20F, 0.0F, -0.02F};
constexpr PoseVec3 k_hold_r{0.20F, 0.0F, -0.02F};
constexpr PoseVec3 k_step_l{-0.14F, -1.33F, -0.16F};
constexpr PoseVec3 k_step_r{0.14F, -1.33F, -0.16F};

constexpr auto higher(PoseVec3 at, float pulls) -> PoseVec3 {
  return {at.x, at.y + (pulls * k_pull), at.z};
}

constexpr std::array<Hold, 10> k_climb_holds{{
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
}};

// Off the ground with the right foot, then left, right and left up the stone.
constexpr Key k_springing_up{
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
constexpr Key k_stepping_up{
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

constexpr std::array<Key, 9> k_wall_run{{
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
}};

constexpr std::array<Hold, 7> k_wall_run_holds{{
    {Limb::FootL, 0.04F, 0.22F, {-0.11F, -3.62F, -0.13F}, 60.0F},
    {Limb::FootL, 0.54F, 0.71F, {-0.11F, -2.38F, -0.13F}, 50.0F},
    {Limb::FootL, 1.5F, 1.8F, higher(k_step_l, 1.0F), 25.0F},
    {Limb::FootR, 0.30F, 0.47F, {0.11F, -3.00F, -0.13F}, 56.0F},
    {Limb::FootR, 0.99F, 1.0F, k_step_r, 25.0F},
    {Limb::HandR, 0.85F, 1.0F, higher(k_hold_r, -1.0F)},
    {Limb::HandL, 1.0F, 1.0F, k_hold_l},
}};

constexpr std::array<Key, 8> k_mantle{{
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
}};

constexpr std::array<Hold, 8> k_mantle_holds{{
    {Limb::HandL, 0.0F, 0.69F, {-0.20F, 0.02F, 0.06F}},
    {Limb::HandR, 0.0F, 0.03F, higher(k_hold_r, -1.0F)},
    {Limb::HandR, 0.15F, 0.66F, {0.22F, 0.02F, 0.06F}},
    {Limb::FootR, 0.0F, 0.30F, k_step_r, 25.0F},
    {Limb::FootR, 0.66F, 0.97F, {0.13F, 0.0F, 0.17F}, 0.0F},
    {Limb::FootL, -0.4F, -0.02F, higher(k_step_l, -1.0F), 25.0F},
    {Limb::FootL, 0.18F, 0.46F, {-0.14F, -0.98F, -0.16F}, 25.0F},
    {Limb::FootL, 0.97F, 1.0F, {-0.10F, 0.0F, 0.76F}, 4.0F},
}};

constexpr std::array<Key, 8> k_vault{{
    {.phase = 0.0F,
     .hips = {0.0F, 0.91F, 0.0F},
     .pitch = 12.0F,
     .twist = -6.0F,
     .look = -6.0F,
     .arm_l = {48.0F, 12.0F, 0.0F, 46.0F},
     .arm_r = {-30.0F, 20.0F, 0.0F, 50.0F},
     .leg_l = {-20.0F, 4.0F, 0.0F, 10.0F},
     .leg_r = {58.0F, 12.0F, 0.0F, 66.0F},
     .toe_l = -40.0F,
     .toe_r = 0.0F},
    {.phase = 0.15F,
     .hips = {0.05F, 0.90F, 0.0F},
     .roll = 6.0F,
     .pitch = 28.0F,
     .lean = 4.0F,
     .look = -16.0F,
     .arm_l = {60.0F, 14.0F, 0.0F, 24.0F},
     .arm_r = {-10.0F, 46.0F, 0.0F, 44.0F},
     .leg_l = {-24.0F, 6.0F, 0.0F, 44.0F},
     .leg_r = {70.0F, 34.0F, 0.0F, 40.0F},
     .toe_l = -44.0F,
     .toe_r = -20.0F},
    {.phase = 0.30F,
     .hips = {0.12F, 0.84F, 0.02F},
     .roll = 18.0F,
     .pitch = 40.0F,
     .lean = 10.0F,
     .look = -28.0F,
     .arm_l = {38.0F, 10.0F, 0.0F, 10.0F},
     .arm_r = {24.0F, 70.0F, 0.0F, 40.0F},
     .leg_l = {30.0F, 8.0F, 0.0F, 96.0F},
     .leg_r = {86.0F, 42.0F, 0.0F, 22.0F},
     .toe_l = -34.0F,
     .toe_r = -26.0F},
    {.phase = 0.43F,
     .hips = {0.14F, 0.80F, 0.04F},
     .roll = 22.0F,
     .pitch = 38.0F,
     .lean = 10.0F,
     .look = -28.0F,
     .arm_l = {4.0F, 8.0F, 0.0F, 8.0F},
     .arm_r = {40.0F, 74.0F, 0.0F, 34.0F},
     .leg_l = {84.0F, 10.0F, 0.0F, 116.0F},
     .leg_r = {84.0F, 40.0F, 0.0F, 16.0F},
     .toe_l = -20.0F,
     .toe_r = -20.0F},
    {.phase = 0.58F,
     .hips = {0.09F, 0.82F, 0.03F},
     .roll = 12.0F,
     .pitch = 24.0F,
     .lean = 6.0F,
     .look = -18.0F,
     .arm_l = {-34.0F, 14.0F, 0.0F, 14.0F},
     .arm_r = {48.0F, 48.0F, 0.0F, 40.0F},
     .leg_l = {80.0F, 6.0F, 0.0F, 66.0F},
     .leg_r = {66.0F, 28.0F, 0.0F, 22.0F},
     .toe_l = -6.0F,
     .toe_r = -14.0F},
    {.phase = 0.72F,
     .hips = {0.03F, 0.87F, 0.0F},
     .roll = 4.0F,
     .pitch = 14.0F,
     .look = -8.0F,
     .arm_l = {-44.0F, 24.0F, 0.0F, 34.0F},
     .arm_r = {50.0F, 28.0F, 0.0F, 56.0F},
     .leg_l = {42.0F, 4.0F, 0.0F, 18.0F},
     .leg_r = {44.0F, 14.0F, 0.0F, 62.0F},
     .toe_l = 6.0F,
     .toe_r = -14.0F},
    {.phase = 0.85F,
     .hips = {0.0F, 0.85F, 0.0F},
     .pitch = 13.0F,
     .twist = 4.0F,
     .look = -6.0F,
     .arm_l = {-20.0F, 18.0F, 0.0F, 50.0F},
     .arm_r = {26.0F, 16.0F, 0.0F, 64.0F},
     .leg_l = {24.0F, 4.0F, 0.0F, 24.0F},
     .leg_r = {30.0F, 8.0F, 0.0F, 96.0F},
     .toe_l = 0.0F,
     .toe_r = -20.0F},
    {.phase = 1.0F,
     .hips = {0.0F, 0.92F, 0.0F},
     .pitch = 11.0F,
     .twist = 8.0F,
     .look = -4.0F,
     .arm_l = {36.0F, 10.0F, 0.0F, 74.0F},
     .arm_r = {-36.0F, 12.0F, 0.0F, 54.0F},
     .leg_l = {-16.0F, 4.0F, 0.0F, 12.0F},
     .leg_r = {60.0F, 6.0F, 0.0F, 76.0F},
     .toe_l = -30.0F,
     .toe_r = 0.0F},
}};

constexpr std::array<Hold, 3> k_vault_holds{{
    {Limb::FootL, 0.0F, 0.04F, {-0.10F, -1.0F, -1.62F}, -20.0F},
    {Limb::HandL, 0.32F, 0.52F, {-0.30F, 0.02F, 0.15F}},
    {Limb::FootL, 0.85F, 0.99F, {-0.10F, -1.0F, 1.72F}, 0.0F},
}};

constexpr std::array<Key, 5> k_hop{{
    {.phase = 0.0F,
     .hips = {0.0F, 0.97F, 0.0F},
     .pitch = 1.0F,
     .look = -10.0F,
     .arm_l = {112.0F, -14.0F, 0.0F, 58.0F},
     .arm_r = {96.0F, -10.0F, 0.0F, 66.0F},
     .leg_l = {-8.0F, 5.0F, 0.0F, 8.0F},
     .leg_r = {4.0F, 5.0F, 0.0F, 16.0F},
     .toe_l = -50.0F,
     .toe_r = -44.0F},
    {.phase = 0.25F,
     .hips = {0.0F, 0.95F, 0.0F},
     .pitch = 7.0F,
     .look = -8.0F,
     .arm_l = {72.0F, 46.0F, 0.0F, 52.0F},
     .arm_r = {52.0F, 58.0F, 0.0F, 56.0F},
     .leg_l = {16.0F, 9.0F, 0.0F, 60.0F},
     .leg_r = {48.0F, 9.0F, 0.0F, 70.0F},
     .toe_l = -38.0F,
     .toe_r = -24.0F},
    {.phase = 0.5F,
     .hips = {0.0F, 0.92F, 0.0F},
     .pitch = 14.0F,
     .look = -2.0F,
     .arm_l = {30.0F, 88.0F, 0.0F, 30.0F},
     .arm_r = {8.0F, 92.0F, 0.0F, 30.0F},
     .leg_l = {32.0F, 12.0F, 0.0F, 92.0F},
     .leg_r = {72.0F, 11.0F, 0.0F, 98.0F},
     .toe_l = -26.0F,
     .toe_r = -10.0F},
    {.phase = 0.78F,
     .hips = {0.0F, 0.94F, 0.0F},
     .pitch = 11.0F,
     .look = 8.0F,
     .arm_l = {20.0F, 70.0F, 0.0F, 46.0F},
     .arm_r = {6.0F, 74.0F, 0.0F, 44.0F},
     .leg_l = {18.0F, 9.0F, 0.0F, 44.0F},
     .leg_r = {40.0F, 9.0F, 0.0F, 48.0F},
     .toe_l = -10.0F,
     .toe_r = 0.0F},
    {.phase = 1.0F,
     .hips = {0.0F, 0.94F, 0.0F},
     .pitch = 14.0F,
     .look = 6.0F,
     .arm_l = {14.0F, 50.0F, 0.0F, 48.0F},
     .arm_r = {2.0F, 54.0F, 0.0F, 46.0F},
     .leg_l = {12.0F, 8.0F, 0.0F, 24.0F},
     .leg_r = {21.0F, 8.0F, 0.0F, 26.0F},
     .toe_l = 0.0F,
     .toe_r = 4.0F},
}};

constexpr std::array<Key, 6> k_leap{{
    {.phase = 0.0F,
     .hips = {0.0F, 0.96F, 0.0F},
     .pitch = 10.0F,
     .twist = 12.0F,
     .look = -8.0F,
     .arm_l = {74.0F, 14.0F, 0.0F, 66.0F},
     .arm_r = {-52.0F, 18.0F, 0.0F, 52.0F},
     .leg_l = {-40.0F, 4.0F, 0.0F, 14.0F},
     .leg_r = {76.0F, 6.0F, 0.0F, 80.0F},
     .toe_l = -48.0F,
     .toe_r = -4.0F},
    {.phase = 0.22F,
     .hips = {0.0F, 0.95F, 0.0F},
     .pitch = 11.0F,
     .twist = 10.0F,
     .look = -8.0F,
     .arm_l = {78.0F, 26.0F, 0.0F, 40.0F},
     .arm_r = {-46.0F, 40.0F, 0.0F, 34.0F},
     .leg_l = {-42.0F, 6.0F, 0.0F, 40.0F},
     .leg_r = {78.0F, 7.0F, 0.0F, 48.0F},
     .toe_l = -46.0F,
     .toe_r = -16.0F},
    {.phase = 0.5F,
     .hips = {0.0F, 0.93F, 0.0F},
     .pitch = 13.0F,
     .twist = 6.0F,
     .look = -6.0F,
     .arm_l = {58.0F, 44.0F, 0.0F, 28.0F},
     .arm_r = {-26.0F, 64.0F, 0.0F, 26.0F},
     .leg_l = {-32.0F, 8.0F, 0.0F, 66.0F},
     .leg_r = {68.0F, 8.0F, 0.0F, 24.0F},
     .toe_l = -40.0F,
     .toe_r = -10.0F},
    {.phase = 0.72F,
     .hips = {0.0F, 0.94F, 0.0F},
     .pitch = 14.0F,
     .twist = 0.0F,
     .look = -4.0F,
     .arm_l = {34.0F, 46.0F, 0.0F, 34.0F},
     .arm_r = {2.0F, 60.0F, 0.0F, 34.0F},
     .leg_l = {-12.0F, 8.0F, 0.0F, 72.0F},
     .leg_r = {50.0F, 7.0F, 0.0F, 18.0F},
     .toe_l = -34.0F,
     .toe_r = 2.0F},
    {.phase = 0.9F,
     .hips = {0.0F, 0.94F, 0.0F},
     .pitch = 14.0F,
     .twist = -4.0F,
     .look = -4.0F,
     .arm_l = {10.0F, 34.0F, 0.0F, 46.0F},
     .arm_r = {24.0F, 42.0F, 0.0F, 50.0F},
     .leg_l = {4.0F, 7.0F, 0.0F, 70.0F},
     .leg_r = {34.0F, 6.0F, 0.0F, 14.0F},
     .toe_l = -26.0F,
     .toe_r = 8.0F},
    {.phase = 1.0F,
     .hips = {0.0F, 0.92F, 0.0F},
     .pitch = 14.0F,
     .twist = -6.0F,
     .look = -4.0F,
     .arm_l = {-4.0F, 28.0F, 0.0F, 54.0F},
     .arm_r = {34.0F, 32.0F, 0.0F, 58.0F},
     .leg_l = {10.0F, 6.0F, 0.0F, 72.0F},
     .leg_r = {27.0F, 6.0F, 0.0F, 16.0F},
     .toe_l = -24.0F,
     .toe_r = 8.0F},
}};

// Down a long way: arms out for balance, the legs treading air and then
// stretching for the ground.
constexpr std::array<Key, 5> k_fall{{
    {.phase = 0.0F,
     .hips = {0.0F, 0.94F, 0.0F},
     .pitch = 2.0F,
     .twist = 10.0F,
     .look = 12.0F,
     .arm_l = {26.0F, 114.0F, 0.0F, 22.0F},
     .arm_r = {4.0F, 96.0F, 0.0F, 28.0F},
     .leg_l = {-20.0F, 10.0F, 0.0F, 60.0F},
     .leg_r = {58.0F, 11.0F, 0.0F, 56.0F},
     .toe_l = -34.0F,
     .toe_r = -20.0F},
    {.phase = 0.3F,
     .hips = {0.0F, 0.94F, 0.0F},
     .pitch = 5.0F,
     .twist = -4.0F,
     .look = 16.0F,
     .arm_l = {6.0F, 100.0F, 0.0F, 26.0F},
     .arm_r = {22.0F, 114.0F, 0.0F, 22.0F},
     .leg_l = {22.0F, 12.0F, 0.0F, 56.0F},
     .leg_r = {18.0F, 12.0F, 0.0F, 66.0F},
     .toe_l = -28.0F,
     .toe_r = -28.0F},
    {.phase = 0.6F,
     .hips = {0.0F, 0.94F, 0.0F},
     .pitch = 8.0F,
     .twist = -8.0F,
     .look = 18.0F,
     .arm_l = {-6.0F, 92.0F, 0.0F, 30.0F},
     .arm_r = {28.0F, 118.0F, 0.0F, 20.0F},
     .leg_l = {48.0F, 11.0F, 0.0F, 52.0F},
     .leg_r = {-2.0F, 11.0F, 0.0F, 54.0F},
     .toe_l = -12.0F,
     .toe_r = -20.0F},
    {.phase = 0.85F,
     .hips = {0.0F, 0.94F, 0.0F},
     .pitch = 11.0F,
     .look = 16.0F,
     .arm_l = {8.0F, 96.0F, 0.0F, 28.0F},
     .arm_r = {18.0F, 100.0F, 0.0F, 26.0F},
     .leg_l = {30.0F, 9.0F, 0.0F, 32.0F},
     .leg_r = {14.0F, 9.0F, 0.0F, 32.0F},
     .toe_l = 0.0F,
     .toe_r = -4.0F},
    {.phase = 1.0F,
     .hips = {0.0F, 0.94F, 0.0F},
     .pitch = 15.0F,
     .look = 10.0F,
     .arm_l = {14.0F, 76.0F, 0.0F, 34.0F},
     .arm_r = {12.0F, 78.0F, 0.0F, 34.0F},
     .leg_l = {21.0F, 8.0F, 0.0F, 25.0F},
     .leg_r = {13.0F, 8.0F, 0.0F, 25.0F},
     .toe_l = 4.0F,
     .toe_r = 4.0F},
}};

// Coming down: the harder he lands the earlier in this he starts.
constexpr std::array<Key, 6> k_land{{
    {.phase = 0.0F,
     .hips = {0.02F, 0.44F, -0.16F},
     .pitch = 58.0F,
     .twist = 14.0F,
     .look = -34.0F,
     .arm_l = {34.0F, 8.0F, 0.0F, 6.0F},
     .arm_r = {-56.0F, 34.0F, 0.0F, 26.0F},
     .leg_l = {88.0F, 22.0F, 0.0F, 126.0F},
     .leg_r = {66.0F, 26.0F, 0.0F, 130.0F}},
    {.phase = 0.22F,
     .hips = {0.02F, 0.47F, -0.15F},
     .pitch = 55.0F,
     .twist = 12.0F,
     .look = -34.0F,
     .arm_l = {36.0F, 10.0F, 0.0F, 14.0F},
     .arm_r = {-52.0F, 32.0F, 0.0F, 28.0F},
     .leg_l = {86.0F, 21.0F, 0.0F, 122.0F},
     .leg_r = {64.0F, 25.0F, 0.0F, 126.0F}},
    {.phase = 0.45F,
     .hips = {0.01F, 0.64F, -0.11F},
     .pitch = 40.0F,
     .twist = 6.0F,
     .look = -24.0F,
     .arm_l = {30.0F, 16.0F, 0.0F, 34.0F},
     .arm_r = {-30.0F, 28.0F, 0.0F, 34.0F},
     .leg_l = {68.0F, 16.0F, 0.0F, 98.0F},
     .leg_r = {48.0F, 18.0F, 0.0F, 98.0F}},
    {.phase = 0.65F,
     .hips = {0.0F, 0.81F, -0.06F},
     .pitch = 22.0F,
     .twist = 2.0F,
     .look = -12.0F,
     .arm_l = {20.0F, 20.0F, 0.0F, 38.0F},
     .arm_r = {-8.0F, 24.0F, 0.0F, 38.0F},
     .leg_l = {42.0F, 10.0F, 0.0F, 64.0F},
     .leg_r = {28.0F, 11.0F, 0.0F, 62.0F}},
    {.phase = 0.84F,
     .hips = {0.0F, 0.925F, -0.01F},
     .pitch = 8.0F,
     .look = -4.0F,
     .arm_l = {10.0F, 14.0F, 0.0F, 26.0F},
     .arm_r = {4.0F, 16.0F, 0.0F, 26.0F},
     .leg_l = {18.0F, 6.0F, 0.0F, 28.0F},
     .leg_r = {8.0F, 7.0F, 0.0F, 26.0F}},
    {.phase = 1.0F,
     .hips = {0.0F, 0.957F, 0.0F},
     .pitch = 2.0F,
     .arm_l = {6.0F, 9.0F, 0.0F, 16.0F},
     .arm_r = {6.0F, 9.0F, 0.0F, 16.0F},
     .leg_l = {9.0F, 5.0F, 0.0F, 12.0F},
     .leg_r = {-1.0F, 5.0F, 0.0F, 10.0F}},
}};

constexpr std::array<Hold, 2> k_land_holds{{
    {Limb::FootL, 0.0F, 1.0F, {-0.15F, 0.0F, 0.10F}, 0.0F},
    {Limb::FootR, 0.0F, 1.0F, {0.15F, 0.0F, -0.08F}, 0.0F},
}};

constexpr std::array<Key, 9> k_tumble{{
    {.phase = 0.0F,
     .hips = {0.0F, 0.66F, 0.0F},
     .pitch = 48.0F,
     .look = 10.0F,
     .arm_l = {66.0F, 14.0F, 0.0F, 30.0F},
     .arm_r = {60.0F, 14.0F, 0.0F, 34.0F},
     .leg_l = {62.0F, 12.0F, 0.0F, 90.0F},
     .leg_r = {20.0F, 10.0F, 0.0F, 70.0F}},
    {.phase = 0.14F,
     .hips = {0.0F, 0.72F, 0.06F},
     .tip = 46.0F,
     .pitch = 58.0F,
     .look = 40.0F,
     .arm_l = {74.0F, 18.0F, 0.0F, 60.0F},
     .arm_r = {74.0F, 18.0F, 0.0F, 60.0F},
     .leg_l = {44.0F, 10.0F, 0.0F, 50.0F},
     .leg_r = {30.0F, 10.0F, 0.0F, 40.0F}},
    {.phase = 0.26F,
     .hips = {0.0F, 0.74F, 0.12F},
     .tip = 96.0F,
     .pitch = 60.0F,
     .look = 58.0F,
     .arm_l = {58.0F, 26.0F, 0.0F, 104.0F},
     .arm_r = {58.0F, 26.0F, 0.0F, 104.0F},
     .leg_l = {66.0F, 10.0F, 0.0F, 76.0F},
     .leg_r = {60.0F, 10.0F, 0.0F, 72.0F}},
    {.phase = 0.38F,
     .hips = {0.0F, 0.61F, 0.15F},
     .tip = 148.0F,
     .pitch = 60.0F,
     .look = 62.0F,
     .arm_l = {54.0F, 24.0F, 0.0F, 112.0F},
     .arm_r = {54.0F, 24.0F, 0.0F, 112.0F},
     .leg_l = {96.0F, 10.0F, 0.0F, 116.0F},
     .leg_r = {92.0F, 10.0F, 0.0F, 112.0F}},
    {.phase = 0.50F,
     .hips = {0.0F, 0.20F, 0.12F},
     .tip = 220.0F,
     .pitch = 56.0F,
     .look = 54.0F,
     .arm_l = {54.0F, 20.0F, 0.0F, 104.0F},
     .arm_r = {54.0F, 20.0F, 0.0F, 104.0F},
     .leg_l = {110.0F, 10.0F, 0.0F, 128.0F},
     .leg_r = {106.0F, 10.0F, 0.0F, 124.0F}},
    {.phase = 0.62F,
     .hips = {0.0F, 0.13F, 0.02F},
     .tip = 284.0F,
     .pitch = 54.0F,
     .look = 30.0F,
     .arm_l = {60.0F, 18.0F, 0.0F, 84.0F},
     .arm_r = {60.0F, 18.0F, 0.0F, 84.0F},
     .leg_l = {106.0F, 9.0F, 0.0F, 120.0F},
     .leg_r = {102.0F, 9.0F, 0.0F, 112.0F}},
    {.phase = 0.76F,
     .hips = {0.0F, 0.34F, -0.12F},
     .tip = 338.0F,
     .pitch = 58.0F,
     .look = 2.0F,
     .arm_l = {58.0F, 18.0F, 0.0F, 60.0F},
     .arm_r = {40.0F, 20.0F, 0.0F, 62.0F},
     .leg_l = {100.0F, 9.0F, 0.0F, 128.0F},
     .leg_r = {92.0F, 9.0F, 0.0F, 104.0F}},
    {.phase = 0.89F,
     .hips = {0.0F, 0.66F, -0.04F},
     .tip = 358.0F,
     .pitch = 36.0F,
     .twist = -4.0F,
     .look = -14.0F,
     .arm_l = {4.0F, 16.0F, 0.0F, 60.0F},
     .arm_r = {30.0F, 14.0F, 0.0F, 64.0F},
     .leg_l = {76.0F, 7.0F, 0.0F, 90.0F},
     .leg_r = {40.0F, 8.0F, 0.0F, 80.0F}},
    {.phase = 1.0F,
     .hips = {0.0F, 0.88F, 0.0F},
     .tip = 360.0F,
     .pitch = 15.0F,
     .twist = -8.0F,
     .look = -8.0F,
     .arm_l = {-32.0F, 12.0F, 0.0F, 54.0F},
     .arm_r = {36.0F, 10.0F, 0.0F, 72.0F},
     .leg_l = {38.0F, 4.0F, 0.0F, 30.0F},
     .leg_r = {-14.0F, 4.0F, 0.0F, 20.0F}},
}};

constexpr std::array<Hold, 6> k_tumble_holds{{
    {Limb::FootL, 0.0F, 0.10F, {-0.12F, 0.0F, 0.18F}, -20.0F},
    {Limb::FootR, 0.0F, 0.05F, {0.12F, 0.03F, -0.22F}, -40.0F},
    {Limb::HandL, 0.13F, 0.27F, {-0.22F, 0.03F, 1.02F}},
    {Limb::HandR, 0.15F, 0.29F, {0.22F, 0.03F, 1.08F}},
    {Limb::FootR, 0.74F, 0.95F, {0.12F, 0.0F, 2.62F}, 0.0F},
    {Limb::FootL, 0.96F, 1.0F, {-0.10F, 0.0F, 3.62F}, 4.0F},
}};

// Both hands on its back, a dip in the knees, up on straight arms, the right leg over
// its croup and down into the seat. From its other flank it is the same in a mirror.
constexpr std::array<Key, 10> k_mount{{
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
}};

constexpr std::array<Hold, 6> k_mount_left_holds{{
    {Limb::HandL, 0.10F, 0.78F, {-0.16F, 0.88F, 0.30F}},
    {Limb::HandR, 0.10F, 0.52F, {-0.16F, 0.86F, -0.18F}},
    {Limb::FootL, 0.0F, 0.21F, {-0.70F, -0.76F, 0.11F}, 0.0F},
    {Limb::FootR, 0.0F, 0.22F, {-0.86F, -0.76F, -0.11F}, -6.0F},
    {Limb::FootL, 0.90F, 1.0F, {-0.33F, 0.13F, 0.10F}, 0.0F},
    {Limb::FootR, 0.90F, 1.0F, {0.33F, 0.13F, 0.10F}, 0.0F},
}};

template <std::size_t N>
constexpr auto mirrored(std::array<Hold, N> holds) -> std::array<Hold, N> {
  constexpr std::array k_other_side{Limb::HandR, Limb::HandL, Limb::FootR, Limb::FootL};
  for (auto& hold : holds) {
    hold.limb = k_other_side[static_cast<std::size_t>(hold.limb)];
    hold.at.x = -hold.at.x;
  }
  return holds;
}
constexpr auto k_mount_right_holds = mirrored(k_mount_left_holds);

template <std::size_t N>
auto sample(const std::array<Key, N>& keys, float phase) -> Key {
  auto const at = [&](auto channel) {
    return sample_pose_channel(keys, phase, channel);
  };
  auto const aim = [&](auto limb) {
    return LimbAim{at([&](const Key& k) { return limb(k).pitch; }),
                   at([&](const Key& k) { return limb(k).splay; }),
                   at([&](const Key& k) { return limb(k).yaw; }),
                   at([&](const Key& k) { return limb(k).bend; })};
  };
  return {.phase = phase,
          .hips = {at([](const Key& k) { return k.hips.x; }),
                   at([](const Key& k) { return k.hips.y; }),
                   at([](const Key& k) { return k.hips.z; })},
          .tip = at([](const Key& k) { return k.tip; }),
          .roll = at([](const Key& k) { return k.roll; }),
          .turn = at([](const Key& k) { return k.turn; }),
          .pitch = at([](const Key& k) { return k.pitch; }),
          .lean = at([](const Key& k) { return k.lean; }),
          .twist = at([](const Key& k) { return k.twist; }),
          .look = at([](const Key& k) { return k.look; }),
          .arm_l = aim([](const Key& k) -> const LimbAim& { return k.arm_l; }),
          .arm_r = aim([](const Key& k) -> const LimbAim& { return k.arm_r; }),
          .leg_l = aim([](const Key& k) -> const LimbAim& { return k.leg_l; }),
          .leg_r = aim([](const Key& k) -> const LimbAim& { return k.leg_r; }),
          .toe_l = at([](const Key& k) { return k.toe_l; }),
          .toe_r = at([](const Key& k) { return k.toe_r; })};
}

auto key_at(TraversalMove move, float phase) -> std::optional<Key> {
  switch (move) {
  case TraversalMove::Hop:
    return sample(k_hop, phase);
  case TraversalMove::Leap:
    return sample(k_leap, phase);
  case TraversalMove::Fall:
    return sample(k_fall, phase);
  case TraversalMove::Land:
    return sample(k_land, phase);
  case TraversalMove::Tumble:
    return sample(k_tumble, phase);
  case TraversalMove::Vault:
    return sample(k_vault, phase);
  case TraversalMove::WallRun:
    return sample(k_wall_run, phase);
  case TraversalMove::Climb:
    return sample(k_climb, phase);
  case TraversalMove::Mantle:
    return sample(k_mantle, phase);
  case TraversalMove::MountLeft:
    return sample(k_mount, phase);
  case TraversalMove::MountRight:
    return mirrored(sample(k_mount, phase), phase);
  case TraversalMove::None:
  case TraversalMove::Count:
    break;
  }
  return std::nullopt;
}

// Where a limb is drawn to by what it holds, and how firmly.
struct Grip {
  PoseVec3 at{};
  float toe{0.0F};
  float weight{0.0F};
};

auto mix(PoseVec3 a, PoseVec3 b, float t) -> PoseVec3 {
  return add(scaled(a, 1.0F - t), scaled(b, t));
}

auto grip_of(TraversalMove move, Limb limb, float phase) -> Grip {
  // A free limb homes in on its hold, and lets go of it, over this much of a move.
  constexpr float k_homing = 0.14F;
  // From hold to hold it swings clear of the stone.
  constexpr float k_clearance = 0.15F;
  const Hold* last = nullptr;
  const Hold* next = nullptr;
  for (auto const& hold : traversal_holds(move)) {
    if (hold.limb != limb) {
      continue;
    }
    if (hold.from <= phase) {
      last = &hold;
    } else if (next == nullptr) {
      next = &hold;
    }
  }
  if (last != nullptr && phase <= last->to) {
    return {last->at, last->toe, 1.0F};
  }
  if (last != nullptr && next != nullptr && traversal_is_on_wall(move)) {
    float const t = (phase - last->to) / (next->from - last->to);
    float const s = smoothstep(t);
    auto at = mix(last->at, next->at, s);
    at.z -= k_clearance * std::sin(std::numbers::pi_v<float> * t);
    return {at, last->toe + ((next->toe - last->toe) * s), 1.0F};
  }
  float const left =
      last != nullptr ? 1.0F - smoothstep((phase - last->to) / k_homing) : 0.0F;
  float const near =
      next != nullptr ? 1.0F - smoothstep((next->from - phase) / k_homing) : 0.0F;
  if (left >= near) {
    return last != nullptr ? Grip{last->at, last->toe, left} : Grip{};
  }
  return {next->at, next->toe, near};
}

// Bends a limb so that it ends at `end`, with the joint on the side where the
// key pose has it. What is out of reach is pointed at.
void reach(PoseVec3 root, PoseVec3& joint, PoseVec3& end, float upper, float lower) {
  auto const length = [](PoseVec3 v) {
    return std::sqrt((v.x * v.x) + (v.y * v.y) + (v.z * v.z));
  };
  auto const dot = [](PoseVec3 a, PoseVec3 b) {
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
  };
  auto const span = sub(end, root);
  float const wanted = std::max(length(span), 1.0e-4F);
  auto const along = scaled(span, 1.0F / wanted);
  float const far =
      std::clamp(wanted, std::abs(upper - lower) + 1.0e-3F, (upper + lower) * 0.999F);
  end = add(root, scaled(along, far));
  auto const out = sub(joint, root);
  auto side = sub(out, scaled(along, dot(out, along)));
  float const sideways = length(side);
  side =
      sideways > 1.0e-4F ? scaled(side, 1.0F / sideways) : PoseVec3{0.0F, 0.0F, 1.0F};
  float const foot = ((upper * upper) - (lower * lower) + (far * far)) / (2.0F * far);
  float const height = std::sqrt(std::max(0.0F, (upper * upper) - (foot * foot)));
  joint = add(add(root, scaled(along, foot)), scaled(side, height));
}

} // namespace

auto traversal_holds(TraversalMove move) noexcept -> std::span<const TraversalHold> {
  switch (move) {
  case TraversalMove::Land:
    return k_land_holds;
  case TraversalMove::Tumble:
    return k_tumble_holds;
  case TraversalMove::Vault:
    return k_vault_holds;
  case TraversalMove::WallRun:
    return k_wall_run_holds;
  case TraversalMove::Climb:
    return k_climb_holds;
  case TraversalMove::Mantle:
    return k_mantle_holds;
  case TraversalMove::MountLeft:
    return k_mount_left_holds;
  case TraversalMove::MountRight:
    return k_mount_right_holds;
  default:
    return {};
  }
}

auto traversal_path(TraversalMove move, float phase) noexcept -> PoseVec3 {
  auto const along = [phase](const auto& keys) -> PoseVec3 {
    return {
        0.0F,
        sample_pose_channel(keys, phase, [](const PathKey& k) { return k.up; }),
        sample_pose_channel(keys, phase, [](const PathKey& k) { return k.forward; })};
  };
  switch (move) {
  case TraversalMove::Vault: {
    auto at = along(k_vault_path);
    at.z = k_vault_from + ((k_vault_to - k_vault_from) * phase);
    return at;
  }
  case TraversalMove::Tumble:
    return {0.0F, 0.0F, k_tumble_length * phase};
  case TraversalMove::WallRun: {
    auto at = along(k_wall_run_path);
    at.y = k_hang_height - (k_wall_run_rise * (1.0F - phase));
    return at;
  }
  case TraversalMove::Climb:
    return {0.0F, k_hang_height + (k_climb_rise * phase), -k_wall_distance};
  case TraversalMove::Mantle:
    return along(k_mantle_path);
  case TraversalMove::MountLeft:
  case TraversalMove::MountRight: {
    auto const at = along(k_mount_path);
    return {move == TraversalMove::MountLeft ? at.z : -at.z, at.y, 0.0F};
  }
  default:
    return {};
  }
}

auto traversal_turn(TraversalMove move, float phase) noexcept -> float {
  if (move != TraversalMove::MountLeft && move != TraversalMove::MountRight) {
    return 0.0F;
  }
  float const turn =
      sample_pose_channel(k_mount_path, phase, [](const PathKey& k) { return k.turn; });
  return move == TraversalMove::MountLeft ? turn : -turn;
}

auto resolve_traversal_pose(TraversalMove move,
                            float phase) noexcept -> HumanoidJoints {
  auto const posed = key_at(move, phase);
  if (!posed) {
    return {};
  }
  Key const& key = *posed;
  constexpr PoseFk::HumanoidRigMetrics rig{};
  Mat3 const body =
      multiply(rot_y(radians(key.turn)),
               multiply(rot_x(radians(key.tip)), rot_z(radians(key.roll))));
  Mat3 const chest =
      multiply(body,
               multiply(rot_x(radians(key.pitch)),
                        multiply(rot_z(radians(key.lean)), rot_y(radians(key.twist)))));

  HumanoidJoints joints;
  auto const up_the_trunk = [&](float x, float y) {
    return add(key.hips, transform(chest, {x, y, 0.0F}));
  };
  joints.pelvis = key.hips;
  joints.neck_base = up_the_trunk(0.0F, rig.neck_rise);
  joints.shoulder_l = up_the_trunk(-rig.shoulder_half_width, rig.shoulder_rise);
  joints.shoulder_r = up_the_trunk(rig.shoulder_half_width, rig.shoulder_rise);
  joints.head = add(joints.neck_base,
                    transform(multiply(chest, rot_x(radians(key.look))),
                              {0.0F, rig.head_rise, 0.0F}));

  auto const path = traversal_path(move, phase);
  Mat3 const to_him = rot_y(radians(-traversal_turn(move, phase)));
  auto const draw_to_hold = [&](Limb limb,
                                PoseVec3 root,
                                PoseVec3& joint,
                                PoseVec3& end,
                                float upper,
                                float lower) {
    auto const grip = grip_of(move, limb, phase);
    if (grip.weight > 0.0F) {
      end = mix(end, transform(to_him, sub(grip.at, path)), grip.weight);
      reach(root, joint, end, upper, lower);
    }
    return grip;
  };
  auto const arm = [&](Limb limb,
                       float side,
                       const LimbAim& aim,
                       PoseVec3 shoulder,
                       PoseVec3& elbow,
                       PoseVec3& hand) {
    auto const bones = limb_segments(aim, side, 1.0F, chest);
    elbow = add(shoulder, scaled(bones.upper, rig.upper_arm_len));
    hand = add(elbow, scaled(bones.lower, rig.fore_arm_len));
    (void)draw_to_hold(
        limb, shoulder, elbow, hand, rig.upper_arm_len, rig.fore_arm_len);
  };
  auto const leg = [&](Limb limb,
                       float side,
                       const LimbAim& aim,
                       float toe,
                       PoseVec3& knee,
                       PoseVec3& foot) {
    auto const hip = add(
        key.hips, transform(body, {side * rig.hip_half_width, -rig.hip_drop, 0.0F}));
    auto const bones = limb_segments(aim, side, -1.0F, body);
    knee = add(hip, scaled(bones.upper, rig.upper_leg_len));
    foot = add(knee, scaled(bones.lower, rig.lower_leg_len));
    auto const grip =
        draw_to_hold(limb, hip, knee, foot, rig.upper_leg_len, rig.lower_leg_len);
    // A free foot keeps its angle to the shin, a planted one to what it is on.
    auto const shin = sub(foot, knee);
    float const free = std::atan2(shin.z, -shin.y) + radians(toe);
    return free + ((radians(grip.toe) - free) * grip.weight);
  };
  arm(Limb::HandL, -1.0F, key.arm_l, joints.shoulder_l, joints.elbow_l, joints.hand_l);
  arm(Limb::HandR, 1.0F, key.arm_r, joints.shoulder_r, joints.elbow_r, joints.hand_r);
  joints.foot_pitch_l =
      leg(Limb::FootL, -1.0F, key.leg_l, key.toe_l, joints.knee_l, joints.foot_l);
  joints.foot_pitch_r =
      leg(Limb::FootR, 1.0F, key.leg_r, key.toe_r, joints.knee_r, joints.foot_r);
  return joints;
}

} // namespace Animation
