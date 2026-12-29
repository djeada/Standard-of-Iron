#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

#include "../rig/pose_fk.h"

namespace Animation::Showcase {

struct Angles {
  float pitch{0.0F};
  float roll{0.0F};
  float yaw{0.0F};
};

struct Blade {
  float pitch{0.0F};
  float yaw{0.0F};
  float amount{0.0F};
};

struct Limbs {
  PoseFk::LimbAim left;
  PoseFk::LimbAim right;
};

constexpr auto both(PoseFk::LimbAim aim) -> Limbs {
  return {aim, aim};
}

// Offsets are in metres and angles in degrees. Omitted channels keep the
// standing pose so a key need only describe what the performer changes.
struct Key {
  float t{0.0F};
  PoseVec3 root{0.0F, 0.975F, 0.0F};
  Angles body{};
  Angles spine{};
  float head_pitch{0.0F};
  Blade blade{};
  Limbs arms{both({4.0F, 7.0F, 0.0F, 14.0F})};
  Limbs legs{both({16.0F, 5.0F, 0.0F, 32.0F})};
};

constexpr auto at_phase(Key key, float t) -> Key {
  key.t = t;
  return key;
}

// A final key at phase one closes a cycle. Turns ending at 360 degrees
// instead keep their own explicit last key to preserve the winding.
template <std::size_t N>
constexpr auto closed(const Key (&keys)[N]) -> std::array<Key, N + 1> {
  std::array<Key, N + 1> result{};
  std::copy_n(keys, N, result.begin());
  result.back() = at_phase(keys[0], 1.0F);
  return result;
}

inline constexpr auto k_jump_keys = closed({
    {},
    {.t = 0.16F,
     .root = {0.0F, 0.74F, 0.0F},
     .spine = {20.0F, 0.0F, 0.0F},
     .arms = both({-42.0F, 9.0F, 0.0F, 30.0F}),
     .legs = both({40.0F, 7.0F, 0.0F, 80.0F})},
    {.t = 0.28F,
     .root = {0.0F, 1.06F, 0.0F},
     .spine = {-6.0F, 0.0F, 0.0F},
     .arms = both({132.0F, 14.0F, 0.0F, 20.0F}),
     .legs = both({6.0F, 4.0F, 0.0F, 12.0F})},
    {.t = 0.44F,
     .root = {0.0F, 1.7F, 0.0F},
     .spine = {-12.0F, 0.0F, 0.0F},
     .head_pitch = -8.0F,
     .arms = both({170.0F, 20.0F, 0.0F, 12.0F}),
     .legs = {{48.0F, 9.0F, 0.0F, 94.0F}, {34.0F, 7.0F, 0.0F, 76.0F}}},
    {.t = 0.58F,
     .root = {0.0F, 1.48F, 0.0F},
     .arms = both({130.0F, 18.0F, 0.0F, 24.0F}),
     .legs = {{24.0F, 6.0F, 0.0F, 44.0F}, {18.0F, 6.0F, 0.0F, 38.0F}}},
    {.t = 0.7F,
     .root = {0.0F, 1.02F, 0.0F},
     .spine = {10.0F, 0.0F, 0.0F},
     .arms = both({52.0F, 17.0F, 0.0F, 32.0F}),
     .legs = both({10.0F, 6.0F, 0.0F, 18.0F})},
    {.t = 0.8F,
     .root = {0.0F, 0.76F, 0.0F},
     .spine = {26.0F, 0.0F, 0.0F},
     .arms = both({62.0F, 19.0F, 0.0F, 48.0F}),
     .legs = both({42.0F, 9.0F, 0.0F, 84.0F})},
});

inline constexpr auto k_front_flip_keys = std::to_array<Key>({
    {},
    {.t = 0.12F,
     .root = {0.0F, 0.74F, 0.0F},
     .spine = {24.0F, 0.0F, 0.0F},
     .arms = both({-48.0F, 10.0F, 0.0F, 26.0F}),
     .legs = both({40.0F, 7.0F, 0.0F, 80.0F})},
    {.t = 0.24F,
     .root = {0.0F, 1.12F, 0.0F},
     .body = {32.0F, 0.0F, 0.0F},
     .spine = {4.0F, 0.0F, 0.0F},
     .arms = both({150.0F, 13.0F, 0.0F, 16.0F}),
     .legs = both({4.0F, 4.0F, 0.0F, 10.0F})},
    {.t = 0.36F,
     .root = {0.0F, 1.56F, 0.0F},
     .body = {120.0F, 0.0F, 0.0F},
     .spine = {30.0F, 0.0F, 0.0F},
     .arms = both({62.0F, 16.0F, 0.0F, 118.0F}),
     .legs = {{100.0F, 10.0F, 0.0F, 134.0F}, {100.0F, 8.0F, 0.0F, 134.0F}}},
    {.t = 0.48F,
     .root = {0.0F, 1.72F, 0.0F},
     .body = {206.0F, 0.0F, 0.0F},
     .spine = {38.0F, 0.0F, 0.0F},
     .head_pitch = 14.0F,
     .arms = both({56.0F, 18.0F, 0.0F, 130.0F}),
     .legs = {{114.0F, 12.0F, 0.0F, 146.0F}, {114.0F, 9.0F, 0.0F, 146.0F}}},
    {.t = 0.6F,
     .root = {0.0F, 1.52F, 0.0F},
     .body = {288.0F, 0.0F, 0.0F},
     .spine = {24.0F, 0.0F, 0.0F},
     .arms = both({76.0F, 18.0F, 0.0F, 100.0F}),
     .legs = {{88.0F, 10.0F, 0.0F, 108.0F}, {88.0F, 8.0F, 0.0F, 108.0F}}},
    {.t = 0.72F,
     .root = {0.0F, 1.14F, 0.0F},
     .body = {340.0F, 0.0F, 0.0F},
     .spine = {8.0F, 0.0F, 0.0F},
     .arms = both({34.0F, 22.0F, 0.0F, 48.0F}),
     .legs = {{40.0F, 8.0F, 0.0F, 54.0F}, {40.0F, 7.0F, 0.0F, 54.0F}}},
    {.t = 0.83F,
     .root = {0.0F, 0.76F, 0.0F},
     .body = {360.0F, 0.0F, 0.0F},
     .spine = {26.0F, 0.0F, 0.0F},
     .arms = both({66.0F, 20.0F, 0.0F, 44.0F}),
     .legs = both({42.0F, 9.0F, 0.0F, 84.0F})},
    {.t = 1.0F, .body = {360.0F, 0.0F, 0.0F}},
});

inline constexpr auto k_handstand_keys = closed({
    {},
    {.t = 0.09F,
     .root = {0.0F, 0.93F, 0.1F},
     .spine = {46.0F, 0.0F, 0.0F},
     .arms = both({104.0F, 12.0F, 0.0F, 22.0F}),
     .legs = {{4.0F, 6.0F, 0.0F, 22.0F}, {30.0F, 6.0F, 0.0F, 44.0F}}},
    {.t = 0.2F,
     .root = {0.0F, 0.66F, 0.36F},
     .body = {82.0F, 0.0F, 0.0F},
     .spine = {6.0F, 0.0F, 0.0F},
     .arms = both({82.0F, 14.0F, 0.0F, 14.0F}),
     .legs = {{-46.0F, 7.0F, 0.0F, 16.0F}, {44.0F, 7.0F, 0.0F, 62.0F}}},
    {.t = 0.31F,
     .root = {0.0F, 0.96F, 0.42F},
     .body = {152.0F, 0.0F, 0.0F},
     .spine = {-4.0F, 0.0F, 0.0F},
     .head_pitch = -14.0F,
     .arms = both({152.0F, 13.0F, 0.0F, 8.0F}),
     .legs = {{-30.0F, 8.0F, 0.0F, 8.0F}, {22.0F, 8.0F, 0.0F, 16.0F}}},
    {.t = 0.42F,
     .root = {0.0F, 1.042F, 0.44F},
     .body = {182.0F, 0.0F, 0.0F},
     .spine = {-4.0F, 0.0F, 0.0F},
     .head_pitch = -18.0F,
     .arms = both({182.0F, 12.0F, 0.0F, 4.0F}),
     .legs = {{-5.0F, 9.0F, 0.0F, 4.0F}, {5.0F, 9.0F, 0.0F, 4.0F}}},
    {.t = 0.55F,
     .root = {0.0F, 1.046F, 0.44F},
     .body = {178.0F, 0.0F, 0.0F},
     .spine = {-9.0F, 0.0F, 0.0F},
     .head_pitch = -18.0F,
     .arms = both({178.0F, 12.0F, 0.0F, 5.0F}),
     .legs = {{-36.0F, 8.0F, 0.0F, 5.0F}, {34.0F, 8.0F, 0.0F, 5.0F}}},
    {.t = 0.68F,
     .root = {0.0F, 1.044F, 0.44F},
     .body = {184.0F, 0.0F, 0.0F},
     .spine = {-3.0F, 0.0F, 0.0F},
     .head_pitch = -16.0F,
     .arms = both({184.0F, 12.0F, 0.0F, 4.0F}),
     .legs = {{-6.0F, 8.0F, 0.0F, 5.0F}, {6.0F, 8.0F, 0.0F, 5.0F}}},
    {.t = 0.79F,
     .root = {0.0F, 0.92F, 0.4F},
     .body = {134.0F, 0.0F, 0.0F},
     .spine = {12.0F, 0.0F, 0.0F},
     .arms = both({132.0F, 15.0F, 0.0F, 16.0F}),
     .legs = {{104.0F, 7.0F, 0.0F, 44.0F}, {118.0F, 7.0F, 0.0F, 58.0F}}},
    {.t = 0.88F,
     .root = {0.0F, 0.85F, 0.16F},
     .body = {62.0F, 0.0F, 0.0F},
     .spine = {28.0F, 0.0F, 0.0F},
     .arms = both({98.0F, 15.0F, 0.0F, 26.0F}),
     .legs = {{78.0F, 7.0F, 0.0F, 64.0F}, {88.0F, 7.0F, 0.0F, 74.0F}}},
    {.t = 0.94F,
     .root = {0.0F, 0.83F, 0.06F},
     .body = {14.0F, 0.0F, 0.0F},
     .spine = {32.0F, 0.0F, 0.0F},
     .arms = both({54.0F, 14.0F, 0.0F, 34.0F}),
     .legs = {{44.0F, 7.0F, 0.0F, 70.0F}, {48.0F, 7.0F, 0.0F, 76.0F}}},
});

inline constexpr auto k_side_aerial_keys = std::to_array<Key>({
    {},
    {.t = 0.13F,
     .root = {-0.1F, 0.78F, 0.0F},
     .body = {0.0F, 10.0F, 0.0F},
     .spine = {0.0F, -18.0F, 0.0F},
     .arms = {{140.0F, 44.0F, 0.0F, 18.0F}, {120.0F, 20.0F, 0.0F, 26.0F}},
     .legs = {{32.0F, 20.0F, 0.0F, 70.0F}, {36.0F, 8.0F, 0.0F, 76.0F}}},
    {.t = 0.26F,
     .root = {-0.52F, 1.32F, 0.0F},
     .body = {0.0F, 64.0F, 0.0F},
     .spine = {0.0F, -8.0F, 0.0F},
     .arms = {{168.0F, 34.0F, 0.0F, 10.0F}, {166.0F, 22.0F, 0.0F, 12.0F}},
     .legs = {{-30.0F, 30.0F, 0.0F, 14.0F}, {26.0F, 26.0F, 0.0F, 40.0F}}},
    {.t = 0.42F,
     .root = {-1.1F, 1.64F, 0.0F},
     .body = {0.0F, 158.0F, 0.0F},
     .arms = both({174.0F, 30.0F, 0.0F, 6.0F}),
     .legs = {{-26.0F, 40.0F, 0.0F, 8.0F}, {22.0F, 40.0F, 0.0F, 8.0F}}},
    {.t = 0.58F,
     .root = {-1.7F, 1.56F, 0.0F},
     .body = {0.0F, 246.0F, 0.0F},
     .arms = {{168.0F, 26.0F, 0.0F, 12.0F}, {170.0F, 34.0F, 0.0F, 10.0F}},
     .legs = {{18.0F, 34.0F, 0.0F, 22.0F}, {-14.0F, 34.0F, 0.0F, 16.0F}}},
    {.t = 0.72F,
     .root = {-2.2F, 1.14F, 0.0F},
     .body = {0.0F, 316.0F, 0.0F},
     .spine = {0.0F, 6.0F, 0.0F},
     .arms = {{132.0F, 30.0F, 0.0F, 24.0F}, {138.0F, 32.0F, 0.0F, 22.0F}},
     .legs = {{24.0F, 18.0F, 0.0F, 36.0F}, {2.0F, 20.0F, 0.0F, 28.0F}}},
    {.t = 0.84F,
     .root = {-2.56F, 0.78F, 0.0F},
     .body = {0.0F, 356.0F, 0.0F},
     .spine = {0.0F, 8.0F, 0.0F},
     .arms = both({84.0F, 32.0F, 0.0F, 34.0F}),
     .legs = {{42.0F, 12.0F, 0.0F, 84.0F}, {40.0F, 12.0F, 0.0F, 80.0F}}},
    {.t = 1.0F, .root = {-2.62F, 0.975F, 0.0F}, .body = {0.0F, 360.0F, 0.0F}},
});

// The blade sweeps up in front and stays above the head: a pump, then a long hold.
// The feet and hips never turn, because the head would not turn with them.
inline constexpr auto k_sword_flourish_keys = closed({
    {.blade = {56.0F, -22.0F, 1.0F},
     .arms = {{4.0F, 7.0F, 0.0F, 14.0F}, {10.0F, 13.0F, 0.0F, 48.0F}}},
    {.t = 0.17F,
     .root = {0.0F, 0.945F, 0.0F},
     .spine = {11.0F, 0.0F, -12.0F},
     .head_pitch = 4.0F,
     .blade = {98.0F, -10.0F, 1.0F},
     .arms = {{14.0F, 16.0F, 0.0F, 42.0F}, {26.0F, 20.0F, 8.0F, 62.0F}},
     .legs = both({21.6F, 5.0F, 0.0F, 43.2F})},
    {.t = 0.37F,
     .root = {0.0F, 0.985F, 0.0F},
     .spine = {-8.0F, 0.0F, 7.0F},
     .head_pitch = -9.0F,
     .blade = {8.0F, 0.0F, 1.0F},
     .arms = {{12.0F, 50.0F, 0.0F, 26.0F}, {166.0F, 14.0F, 0.0F, 10.0F}},
     .legs = both({13.8F, 5.0F, 0.0F, 27.6F})},
    {.t = 0.47F,
     .root = {0.0F, 0.968F, 0.0F},
     .spine = {-3.0F, 0.0F, 4.0F},
     .head_pitch = -5.0F,
     .blade = {22.0F, 0.0F, 1.0F},
     .arms = {{16.0F, 44.0F, 0.0F, 34.0F}, {149.0F, 16.0F, 0.0F, 36.0F}},
     .legs = both({17.4F, 5.0F, 0.0F, 34.8F})},
    {.t = 0.57F,
     .root = {0.0F, 0.988F, 0.0F},
     .spine = {-9.0F, 0.0F, 7.0F},
     .head_pitch = -10.0F,
     .blade = {6.0F, 0.0F, 1.0F},
     .arms = {{10.0F, 53.0F, 0.0F, 23.0F}, {171.0F, 12.0F, 0.0F, 5.0F}},
     .legs = both({13.0F, 5.0F, 0.0F, 26.0F})},
    {.t = 0.83F,
     .root = {0.0F, 0.985F, 0.0F},
     .spine = {-8.0F, 0.0F, 6.0F},
     .head_pitch = -9.0F,
     .blade = {8.0F, 0.0F, 1.0F},
     .arms = {{12.0F, 50.0F, 0.0F, 26.0F}, {168.0F, 13.0F, 0.0F, 8.0F}},
     .legs = both({13.8F, 5.0F, 0.0F, 27.6F})},
});

inline constexpr auto k_spear_throw_keys = std::to_array<Key>({
    {.blade = {18.0F, 4.0F, 1.0F},
     .arms = {{4.0F, 7.0F, 0.0F, 14.0F}, {16.0F, 15.0F, 0.0F, 56.0F}}},
    {.t = 0.16F,
     .spine = {-8.0F, 0.0F, 28.0F},
     .blade = {60.0F, 34.0F, 1.0F},
     .arms = {{66.0F, 20.0F, 0.0F, 34.0F}, {-56.0F, 32.0F, 26.0F, 78.0F}},
     .legs = {{34.0F, 8.0F, 0.0F, 48.0F}, {-4.0F, 8.0F, 0.0F, 34.0F}}},
    {.t = 0.34F,
     .spine = {-18.0F, 0.0F, 38.0F},
     .blade = {76.0F, 36.0F, 1.0F},
     .arms = {{94.0F, 18.0F, 0.0F, 24.0F}, {-82.0F, 28.0F, 30.0F, 94.0F}},
     .legs = {{52.0F, 8.0F, 0.0F, 52.0F}, {-16.0F, 8.0F, 0.0F, 26.0F}}},
    {.t = 0.46F,
     .spine = {4.0F, 0.0F, 8.0F},
     .blade = {24.0F, 12.0F, 1.0F},
     .arms = {{78.0F, 22.0F, 0.0F, 38.0F}, {128.0F, 16.0F, 6.0F, 70.0F}},
     .legs = {{40.0F, 8.0F, 0.0F, 54.0F}, {-10.0F, 8.0F, 0.0F, 30.0F}}},
    {.t = 0.56F,
     .spine = {24.0F, 0.0F, -14.0F},
     .blade = {-62.0F, -4.0F, 1.0F},
     .arms = {{10.0F, 26.0F, 0.0F, 42.0F}, {120.0F, 12.0F, -6.0F, 14.0F}},
     .legs = {{14.0F, 8.0F, 0.0F, 40.0F}, {6.0F, 8.0F, 0.0F, 44.0F}}},
    {.t = 0.68F,
     .spine = {36.0F, 0.0F, -24.0F},
     .arms = {{-22.0F, 24.0F, 0.0F, 34.0F}, {62.0F, 10.0F, -14.0F, 24.0F}},
     .legs = {{4.0F, 8.0F, 0.0F, 42.0F}, {24.0F, 8.0F, 0.0F, 52.0F}}},
    {.t = 0.82F,
     .spine = {18.0F, 0.0F, -10.0F},
     .arms = {{-12.0F, 18.0F, 0.0F, 28.0F}, {26.0F, 12.0F, 0.0F, 40.0F}},
     .legs = {{10.0F, 6.0F, 0.0F, 34.0F}, {20.0F, 6.0F, 0.0F, 40.0F}}},
    {.t = 1.0F},
});

// The sit-down tracks land on these same poses. Only the torso moves once seated.
constexpr auto
seated(Key seat, float t, float height, Angles spine, float look) -> Key {
  seat.t = t;
  seat.root.y = height;
  seat.spine = spine;
  seat.head_pitch = look;
  return seat;
}

inline constexpr Key k_rest_sit = {
    .root = {0.0F, 0.195F, 0.0F},
    .spine = {13.0F, 0.0F, 0.0F},
    .head_pitch = 7.0F,
    .blade = {95.7F, 115.2F, 1.0F},
    .arms = {{-16.0F, 45.0F, 45.0F, 65.0F}, {-16.0F, 45.0F, -45.0F, 65.0F}},
    .legs = {{84.0F, -10.0F, -45.0F, 165.0F}, {84.0F, -10.0F, 45.0F, 165.0F}},
};

inline constexpr auto k_rest_sit_keys = closed({
    k_rest_sit,
    seated(k_rest_sit, 0.26F, 0.201F, {11.0F, 0.0F, -2.0F}, 5.4F),
    seated(k_rest_sit, 0.48F, 0.192F, {14.2F, 0.0F, 0.0F}, 8.2F),
    seated(k_rest_sit, 0.74F, 0.199F, {11.8F, 0.0F, 1.6F}, 6.0F),
});

// On a bench, his feet braced on the boards before him. He swings his back into the
// stroke and draws his hands in at the end of it.
constexpr auto
at_the_oars(float t, float lean, float reach, float bend, float look) -> Key {
  return {.t = t,
          .root = {0.0F, 0.47F, 0.0F},
          .spine = {lean, 0.0F, 0.0F},
          .head_pitch = look,
          .arms = both({reach, 15.0F, 0.0F, bend}),
          .legs = both({84.0F, 7.0F, 0.0F, 44.0F})};
}

inline constexpr auto k_row_keys = closed({
    at_the_oars(0.0F, 34.0F, 84.0F, 8.0F, -20.0F),
    at_the_oars(0.16F, 14.0F, 68.0F, 12.0F, -8.0F),
    at_the_oars(0.32F, -8.0F, 34.0F, 52.0F, 4.0F),
    at_the_oars(0.45F, -14.0F, -8.0F, 98.0F, 8.0F),
    at_the_oars(0.60F, -2.0F, 14.0F, 62.0F, 2.0F),
    at_the_oars(0.80F, 22.0F, 58.0F, 22.0F, -12.0F),
});

inline constexpr auto k_row_rest_keys = closed({
    at_the_oars(0.0F, 12.0F, 26.0F, 58.0F, 2.0F),
    at_the_oars(0.35F, 9.0F, 25.0F, 56.0F, -2.0F),
    at_the_oars(0.70F, 14.0F, 27.0F, 60.0F, 4.0F),
});

inline constexpr Key k_rest_sit_knees = {
    .root = {0.0F, 0.195F, 0.0F},
    .spine = {13.0F, 0.0F, 0.0F},
    .head_pitch = 7.0F,
    .blade = {161.8F, -126.5F, 1.0F},
    .arms = {{32.0F, 0.0F, 5.0F, 115.0F}, {32.0F, 0.0F, -5.0F, 115.0F}},
    .legs = {{126.0F, -5.0F, -15.0F, 105.0F}, {126.0F, -5.0F, 15.0F, 105.0F}},
};

inline constexpr auto k_rest_sit_knees_keys = closed({
    k_rest_sit_knees,
    seated(k_rest_sit_knees, 0.28F, 0.201F, {11.2F, 0.0F, -2.4F}, 5.2F),
    seated(k_rest_sit_knees, 0.52F, 0.191F, {14.2F, 0.0F, 0.4F}, 8.4F),
    seated(k_rest_sit_knees, 0.78F, 0.199F, {12.0F, 0.0F, 2.0F}, 6.0F),
});

inline constexpr auto k_rest_kneel_keys = closed({
    {.root = {0.0F, 0.46F, 0.0F},
     .spine = {20.0F, 0.0F, 0.0F},
     .head_pitch = 8.0F,
     .arms = {{-8.0F, 15.0F, 50.0F, 85.0F}, {20.0F, 45.0F, -45.0F, 55.0F}},
     .legs = {{46.0F, 15.0F, 5.0F, 135.0F}, {88.0F, -5.0F, 10.0F, 55.0F}}},
    {.t = 0.24F,
     .root = {0.0F, 0.463F, 0.0F},
     .spine = {23.0F, 0.0F, 0.0F},
     .head_pitch = 9.5F,
     .arms = {{-8.0F, 15.0F, 50.0F, 85.0F}, {42.0F, 34.0F, -34.0F, 40.0F}},
     .legs = {{46.0F, 15.0F, 5.0F, 135.0F}, {88.0F, -5.0F, 10.0F, 55.0F}}},
    {.t = 0.46F,
     .root = {0.0F, 0.456F, 0.0F},
     .spine = {26.0F, 0.0F, 0.0F},
     .head_pitch = 11.0F,
     .arms = {{-8.0F, 15.0F, 50.0F, 85.0F}, {64.0F, 22.0F, -22.0F, 22.0F}},
     .legs = {{46.0F, 15.0F, 5.0F, 135.0F}, {88.0F, -5.0F, 10.0F, 55.0F}}},
    {.t = 0.7F,
     .root = {0.0F, 0.462F, 0.0F},
     .spine = {23.0F, 0.0F, 0.0F},
     .head_pitch = 9.5F,
     .arms = {{-8.0F, 15.0F, 50.0F, 85.0F}, {42.0F, 34.0F, -34.0F, 40.0F}},
     .legs = {{46.0F, 15.0F, 5.0F, 135.0F}, {88.0F, -5.0F, 10.0F, 55.0F}}},
});

inline constexpr auto k_rest_sit_down_keys = std::to_array<Key>({
    {.blade = {0.0F, 0.0F, 1.0F}},
    {.t = 0.28F,
     .root = {0.0F, 0.76F, 0.0F},
     .spine = {18.0F, 0.0F, 0.0F},
     .head_pitch = 6.0F,
     .blade = {30.0F, 40.0F, 1.0F},
     .arms = {{22.0F, 14.0F, 10.0F, 44.0F}, {22.0F, 14.0F, -10.0F, 44.0F}},
     .legs = {{52.0F, 2.0F, -14.0F, 96.0F}, {52.0F, 2.0F, 14.0F, 96.0F}}},
    {.t = 0.58F,
     .root = {0.0F, 0.47F, 0.0F},
     .spine = {26.0F, 0.0F, 0.0F},
     .head_pitch = 9.0F,
     .blade = {62.0F, 78.0F, 1.0F},
     .arms = {{30.0F, 26.0F, 26.0F, 66.0F}, {30.0F, 26.0F, -26.0F, 66.0F}},
     .legs = {{76.0F, -4.0F, -30.0F, 140.0F}, {76.0F, -4.0F, 30.0F, 140.0F}}},
    {.t = 0.82F,
     .root = {0.0F, 0.25F, 0.0F},
     .spine = {19.0F, 0.0F, 0.0F},
     .head_pitch = 9.0F,
     .blade = {86.0F, 104.0F, 1.0F},
     .arms = {{-4.0F, 40.0F, 40.0F, 66.0F}, {-4.0F, 40.0F, -40.0F, 66.0F}},
     .legs = {{82.0F, -9.0F, -42.0F, 158.0F}, {82.0F, -9.0F, 42.0F, 158.0F}}},
    at_phase(k_rest_sit, 1.0F),
});

inline constexpr auto k_rest_sit_knees_down_keys = std::to_array<Key>({
    {.blade = {0.0F, 0.0F, 1.0F}},
    {.t = 0.12F,
     .root = {0.0F, 0.905F, 0.0F},
     .spine = {10.0F, 0.0F, 0.0F},
     .head_pitch = 3.0F,
     .blade = {20.0F, -16.0F, 1.0F},
     .arms = {{10.0F, 7.0F, 2.0F, 30.0F}, {10.0F, 7.0F, -2.0F, 30.0F}},
     .legs = {{34.0F, 3.0F, -4.0F, 58.0F}, {34.0F, 3.0F, 4.0F, 58.0F}}},
    {.t = 0.26F,
     .root = {0.0F, 0.78F, 0.0F},
     .spine = {20.0F, 0.0F, 0.0F},
     .head_pitch = 6.0F,
     .blade = {44.0F, -34.0F, 1.0F},
     .arms = {{18.0F, 6.0F, 4.0F, 52.0F}, {18.0F, 6.0F, -4.0F, 52.0F}},
     .legs = {{58.0F, 0.0F, -8.0F, 80.0F}, {58.0F, 0.0F, 8.0F, 80.0F}}},
    {.t = 0.56F,
     .root = {0.0F, 0.5F, 0.0F},
     .spine = {27.0F, 0.0F, 0.0F},
     .head_pitch = 9.0F,
     .blade = {92.0F, -72.0F, 1.0F},
     .arms = {{26.0F, 2.0F, 6.0F, 86.0F}, {26.0F, 2.0F, -6.0F, 86.0F}},
     .legs = {{92.0F, -3.0F, -12.0F, 96.0F}, {92.0F, -3.0F, 12.0F, 96.0F}}},
    {.t = 0.82F,
     .root = {0.0F, 0.29F, 0.0F},
     .spine = {18.0F, 0.0F, 0.0F},
     .head_pitch = 8.0F,
     .blade = {134.0F, -106.0F, 1.0F},
     .arms = {{30.0F, 0.0F, 5.0F, 108.0F}, {30.0F, 0.0F, -5.0F, 108.0F}},
     .legs = {{116.0F, -4.0F, -14.0F, 102.0F}, {116.0F, -4.0F, 14.0F, 102.0F}}},
    at_phase(k_rest_sit_knees, 1.0F),
});

inline constexpr Limbs k_taunt_dismissive_stance = {{20.0F, 9.0F, 0.0F, 40.0F},
                                                    {12.0F, 4.0F, 0.0F, 22.0F}};

inline constexpr auto k_taunt_dismissive_keys = closed({
    {.body = {0.0F, -2.0F, 0.0F},
     .spine = {0.0F, -3.0F, -6.0F},
     .head_pitch = -6.0F,
     .arms = {{4.0F, 7.0F, 0.0F, 16.0F}, {6.0F, 9.0F, 0.0F, 20.0F}},
     .legs = k_taunt_dismissive_stance},
    {.t = 0.06F,
     .root = {0.0F, 0.976F, 0.0F},
     .body = {0.0F, -2.0F, 0.0F},
     .spine = {-0.4F, -3.0F, -9.0F},
     .head_pitch = -8.0F,
     .arms = {{12.0F, 9.0F, 2.0F, 24.0F}, {6.0F, 9.0F, 0.0F, 20.0F}},
     .legs = k_taunt_dismissive_stance},
    {.t = 0.14F,
     .root = {0.0F, 0.977F, 0.0F},
     .body = {0.0F, -3.0F, 0.0F},
     .spine = {-0.6F, -4.0F, -18.0F},
     .head_pitch = -13.0F,
     .arms = {{46.0F, 13.0F, 4.0F, 64.0F}, {6.0F, 9.0F, 0.0F, 20.0F}},
     .legs = k_taunt_dismissive_stance},
    {.t = 0.22F,
     .root = {0.0F, 0.978F, 0.0F},
     .body = {0.0F, -3.0F, 0.0F},
     .spine = {-0.6F, -4.0F, -17.0F},
     .head_pitch = -16.0F,
     .arms = {{52.0F, 24.0F, -34.0F, 34.0F}, {7.0F, 9.0F, 0.0F, 20.0F}},
     .legs = k_taunt_dismissive_stance},
    {.t = 0.3F,
     .root = {0.0F, 0.978F, 0.0F},
     .body = {0.0F, -2.5F, 0.0F},
     .spine = {-0.4F, -3.0F, -12.0F},
     .head_pitch = -15.0F,
     .arms = {{34.0F, 33.0F, -46.0F, 26.0F}, {7.0F, 9.0F, 0.0F, 20.0F}},
     .legs = k_taunt_dismissive_stance},
    {.t = 0.4F,
     .root = {0.0F, 0.976F, 0.0F},
     .body = {0.0F, -2.0F, 0.0F},
     .spine = {-0.2F, -3.0F, -7.0F},
     .head_pitch = -12.0F,
     .arms = {{16.0F, 17.0F, -16.0F, 34.0F}, {6.0F, 9.0F, 0.0F, 20.0F}},
     .legs = k_taunt_dismissive_stance},
    {.t = 0.52F,
     .body = {0.0F, -2.0F, 0.0F},
     .spine = {0.0F, -3.0F, -5.0F},
     .head_pitch = -8.0F,
     .arms = {{7.0F, 10.0F, -2.0F, 18.0F}, {6.0F, 9.0F, 0.0F, 20.0F}},
     .legs = k_taunt_dismissive_stance},
    {.t = 0.66F,
     .root = {0.0F, 0.977F, 0.0F},
     .body = {0.0F, -2.5F, 0.0F},
     .spine = {-0.5F, -2.0F, -11.0F},
     .head_pitch = -5.0F,
     .arms = {{4.0F, 7.0F, 0.0F, 16.0F}, {7.0F, 10.0F, 0.0F, 21.0F}},
     .legs = k_taunt_dismissive_stance},
    {.t = 0.82F,
     .root = {0.0F, 0.974F, 0.0F},
     .body = {0.0F, -2.0F, 0.0F},
     .spine = {0.2F, -3.0F, -7.0F},
     .head_pitch = -7.0F,
     .arms = {{4.0F, 7.0F, 0.0F, 16.0F}, {6.0F, 9.0F, 0.0F, 20.0F}},
     .legs = k_taunt_dismissive_stance},
});

inline constexpr Limbs k_taunt_cynical_stance = {{23.0F, 12.0F, 0.0F, 46.0F},
                                                 {10.0F, 3.0F, 0.0F, 18.0F}};

inline constexpr auto k_taunt_cynical_keys = closed({
    {.root = {0.0F, 0.97F, 0.0F},
     .body = {-5.0F, -4.0F, 0.0F},
     .spine = {-3.0F, -5.0F, 6.0F},
     .head_pitch = -11.0F,
     .arms = {{2.0F, 15.0F, 0.0F, 26.0F}, {5.0F, 8.0F, 0.0F, 14.0F}},
     .legs = k_taunt_cynical_stance},
    {.t = 0.1F,
     .root = {0.0F, 0.973F, 0.0F},
     .body = {-5.0F, -4.0F, 0.0F},
     .spine = {-3.6F, -5.0F, 5.0F},
     .head_pitch = -12.0F,
     .arms = {{3.0F, 16.0F, 0.0F, 27.0F}, {5.0F, 8.0F, 0.0F, 14.0F}},
     .legs = k_taunt_cynical_stance},
    {.t = 0.22F,
     .root = {0.0F, 0.97F, 0.0F},
     .body = {-5.0F, -4.0F, 0.0F},
     .spine = {-3.0F, -4.0F, 2.0F},
     .head_pitch = -8.0F,
     .arms = {{2.0F, 15.0F, 0.0F, 26.0F}, {8.0F, 10.0F, 0.0F, 18.0F}},
     .legs = k_taunt_cynical_stance},
    {.t = 0.34F,
     .root = {0.0F, 0.971F, 0.0F},
     .body = {-5.0F, -4.0F, 0.0F},
     .spine = {-2.0F, -3.0F, -1.0F},
     .head_pitch = -6.0F,
     .arms = {{2.0F, 14.0F, 0.0F, 25.0F}, {14.0F, 16.0F, -8.0F, 34.0F}},
     .legs = k_taunt_cynical_stance},
    {.t = 0.44F,
     .root = {0.0F, 0.972F, 0.0F},
     .body = {-5.0F, -4.0F, 0.0F},
     .spine = {-2.2F, -3.0F, -2.0F},
     .head_pitch = -7.0F,
     .arms = {{2.0F, 14.0F, 0.0F, 25.0F}, {13.0F, 18.0F, -6.0F, 36.0F}},
     .legs = k_taunt_cynical_stance},
    {.t = 0.56F,
     .root = {0.0F, 0.969F, 0.0F},
     .body = {-5.0F, -5.0F, 0.0F},
     .spine = {-3.0F, -6.0F, 3.0F},
     .head_pitch = -12.0F,
     .arms = {{2.0F, 15.0F, 0.0F, 26.0F}, {6.0F, 9.0F, 0.0F, 15.0F}},
     .legs = k_taunt_cynical_stance},
    {.t = 0.7F,
     .root = {0.0F, 0.972F, 0.0F},
     .body = {-5.0F, -4.0F, 0.0F},
     .spine = {-3.4F, -5.0F, 11.0F},
     .head_pitch = -13.0F,
     .arms = {{3.0F, 17.0F, 0.0F, 28.0F}, {5.0F, 8.0F, 0.0F, 14.0F}},
     .legs = k_taunt_cynical_stance},
    {.t = 0.84F,
     .root = {0.0F, 0.969F, 0.0F},
     .body = {-5.0F, -4.0F, 0.0F},
     .spine = {-2.8F, -4.5F, 7.0F},
     .head_pitch = -10.0F,
     .arms = {{2.0F, 15.0F, 0.0F, 26.0F}, {5.0F, 8.0F, 0.0F, 14.0F}},
     .legs = k_taunt_cynical_stance},
});

// Conversation starts and ends in a relaxed stance. Only a shrug alters
// the height and only the recoil changes the footing.
inline constexpr Key k_relaxed{
    .root = {0.0F, 0.968F, 0.0F},
    .arms = both({6.0F, 8.0F, 0.0F, 12.0F}),
    .legs = both({2.0F, 4.0F, 0.0F, 4.0F}),
};

constexpr auto gesture(float t,
                       Angles spine,
                       float look,
                       Limbs arms = k_relaxed.arms,
                       float turn = 0.0F) -> Key {
  Key key = at_phase(k_relaxed, t);
  key.spine = spine;
  key.head_pitch = look;
  key.arms = arms;
  key.body.yaw = turn;
  return key;
}

inline constexpr auto k_gesture_talk_keys = closed({
    k_relaxed,
    gesture(0.16F,
            {3.0F, 0.0F, 0.0F},
            -4.0F,
            {{28.0F, 14.0F, -10.0F, 62.0F}, {32.0F, 18.0F, 10.0F, 66.0F}}),
    gesture(0.4F,
            {1.0F, 0.0F, 0.0F},
            3.0F,
            {{22.0F, 26.0F, -18.0F, 48.0F}, {36.0F, 10.0F, 4.0F, 74.0F}},
            4.0F),
    gesture(0.62F,
            {2.0F, 0.0F, 0.0F},
            -2.0F,
            {{34.0F, 20.0F, -14.0F, 70.0F}, {26.0F, 22.0F, 14.0F, 58.0F}},
            -3.0F),
    gesture(0.84F,
            {1.0F, 0.0F, 0.0F},
            3.0F,
            {{22.0F, 26.0F, -18.0F, 48.0F}, {36.0F, 10.0F, 4.0F, 74.0F}},
            4.0F),
});

inline constexpr auto k_gesture_point_keys = closed({
    k_relaxed,
    gesture(0.25F,
            {0.0F, 0.0F, -8.0F},
            -3.0F,
            {{8.0F, 8.0F, 0.0F, 14.0F}, {80.0F, 6.0F, -6.0F, 6.0F}}),
    gesture(0.45F,
            {4.0F, 0.0F, -10.0F},
            -4.0F,
            {{8.0F, 8.0F, 0.0F, 14.0F}, {86.0F, 6.0F, -6.0F, 2.0F}}),
    gesture(0.7F,
            {0.0F, 0.0F, -8.0F},
            -3.0F,
            {{8.0F, 8.0F, 0.0F, 14.0F}, {80.0F, 6.0F, -6.0F, 6.0F}}),
});

inline constexpr auto k_gesture_shrug_keys = closed({
    k_relaxed,
    {.t = 0.35F,
     .root = {0.0F, 0.976F, 0.0F},
     .head_pitch = -8.0F,
     .arms = {{18.0F, 34.0F, -20.0F, 80.0F}, {18.0F, 34.0F, 20.0F, 80.0F}},
     .legs = k_relaxed.legs},
    {.t = 0.65F,
     .root = {0.0F, 0.976F, 0.0F},
     .spine = {0.0F, 4.0F, 0.0F},
     .head_pitch = -10.0F,
     .arms = {{20.0F, 36.0F, -20.0F, 84.0F}, {20.0F, 36.0F, 20.0F, 84.0F}},
     .legs = k_relaxed.legs},
});

inline constexpr auto k_gesture_nod_keys = closed({
    k_relaxed,
    gesture(0.25F, {}, 11.0F),
    gesture(0.5F, {}, -2.0F),
    gesture(0.75F, {}, 9.0F),
});

inline constexpr auto k_gesture_crossed_keys = closed({
    k_relaxed,
    gesture(0.2F,
            {-2.0F, 0.0F, 0.0F},
            0.0F,
            {{30.0F, -8.0F, 75.0F, 100.0F}, {26.0F, -8.0F, -75.0F, 104.0F}}),
    gesture(0.5F,
            {-3.0F, 0.0F, 0.0F},
            3.0F,
            {{30.0F, -8.0F, 75.0F, 100.0F}, {26.0F, -8.0F, -75.0F, 104.0F}}),
    gesture(0.8F,
            {-2.0F, 0.0F, 0.0F},
            0.0F,
            {{30.0F, -8.0F, 75.0F, 100.0F}, {26.0F, -8.0F, -75.0F, 104.0F}}),
});

inline constexpr auto k_gesture_salute_keys = closed({
    k_relaxed,
    gesture(0.3F, {}, -4.0F, {{6.0F, 8.0F, 0.0F, 12.0F}, {130.0F, 4.0F, -8.0F, 0.0F}}),
    gesture(0.7F, {}, -4.0F, {{6.0F, 8.0F, 0.0F, 12.0F}, {130.0F, 4.0F, -8.0F, 0.0F}}),
});

inline constexpr auto k_gesture_chin_keys = closed({
    k_relaxed,
    gesture(
        0.22F, {}, 6.0F, {{30.0F, 0.0F, 70.0F, 95.0F}, {50.0F, -6.0F, -25.0F, 140.0F}}),
    gesture(0.5F,
            {0.0F, -3.0F, 0.0F},
            11.0F,
            {{30.0F, 0.0F, 70.0F, 95.0F}, {50.0F, -6.0F, -25.0F, 140.0F}}),
    gesture(
        0.78F, {}, 6.0F, {{30.0F, 0.0F, 70.0F, 95.0F}, {50.0F, -6.0F, -25.0F, 140.0F}}),
});

inline constexpr auto k_gesture_open_keys = closed({
    k_relaxed,
    gesture(0.35F,
            {},
            -6.0F,
            {{30.0F, 30.0F, -30.0F, 40.0F}, {30.0F, 30.0F, 30.0F, 40.0F}}),
    gesture(0.65F,
            {-2.0F, 0.0F, 0.0F},
            -8.0F,
            {{34.0F, 36.0F, -34.0F, 36.0F}, {34.0F, 36.0F, 34.0F, 36.0F}}),
});

inline constexpr auto k_gesture_read_keys = closed({
    k_relaxed,
    gesture(0.18F,
            {5.0F, 0.0F, 0.0F},
            16.0F,
            {{24.0F, 6.0F, 18.0F, 82.0F}, {28.0F, 6.0F, -18.0F, 86.0F}}),
    gesture(0.5F,
            {6.0F, 0.0F, 0.0F},
            19.0F,
            {{26.0F, 6.0F, 18.0F, 84.0F}, {30.0F, 6.0F, -18.0F, 88.0F}},
            2.0F),
    gesture(0.82F,
            {5.0F, 0.0F, 0.0F},
            16.0F,
            {{24.0F, 6.0F, 18.0F, 82.0F}, {28.0F, 6.0F, -18.0F, 86.0F}}),
});

inline constexpr auto k_gesture_present_keys = closed({
    k_relaxed,
    gesture(0.3F,
            {3.0F, 0.0F, 0.0F},
            -2.0F,
            {{8.0F, 8.0F, 0.0F, 14.0F}, {72.0F, 6.0F, -4.0F, 22.0F}}),
    gesture(0.7F,
            {3.0F, 0.0F, 0.0F},
            -2.0F,
            {{8.0F, 8.0F, 0.0F, 14.0F}, {72.0F, 6.0F, -4.0F, 22.0F}}),
});

inline constexpr auto k_gesture_recoil_keys = closed({
    k_relaxed,
    {.t = 0.14F,
     .root = {0.0F, 0.968F, -0.06F},
     .spine = {-8.0F, 0.0F, 0.0F},
     .head_pitch = -8.0F,
     .arms = {{58.0F, 22.0F, -12.0F, 100.0F}, {58.0F, 22.0F, 12.0F, 100.0F}},
     .legs = {{-8.0F, 4.0F, 0.0F, 6.0F}, {10.0F, 4.0F, 0.0F, 14.0F}}},
    {.t = 0.5F,
     .root = {0.0F, 0.968F, -0.07F},
     .spine = {-9.0F, 0.0F, 0.0F},
     .head_pitch = -10.0F,
     .arms = {{62.0F, 24.0F, -12.0F, 104.0F}, {62.0F, 24.0F, 12.0F, 104.0F}},
     .legs = {{-8.0F, 4.0F, 0.0F, 6.0F}, {10.0F, 4.0F, 0.0F, 14.0F}}},
    {.t = 0.82F,
     .root = {0.0F, 0.968F, -0.06F},
     .spine = {-8.0F, 0.0F, 0.0F},
     .head_pitch = -8.0F,
     .arms = {{58.0F, 22.0F, -12.0F, 100.0F}, {58.0F, 22.0F, 12.0F, 100.0F}},
     .legs = {{-8.0F, 4.0F, 0.0F, 6.0F}, {10.0F, 4.0F, 0.0F, 14.0F}}},
});

} // namespace Animation::Showcase
