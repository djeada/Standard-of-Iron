#pragma once

#include "keyframes.h"

// The public of the games. A man on a bench has his feet where he will stand, at the
// origin of the clip, so that he can jump up and sit down again without leaving his
// place. The bench is as high as his shins.
namespace Animation::Showcase {

inline constexpr Limbs k_hands_on_knees{{16.0F, 5.0F, 22.0F, 58.0F},
                                        {16.0F, 5.0F, -22.0F, 58.0F}};

constexpr auto
on_the_bench(float t, Angles spine, float look, Limbs arms = k_hands_on_knees) -> Key {
  return {.t = t,
          .root = {0.0F, 0.70F, -0.46F},
          .spine = spine,
          .head_pitch = look,
          .arms = arms,
          .legs = both({70.0F, 9.0F, 0.0F, 70.0F})};
}

constexpr auto on_his_feet(
    float t, float height, Angles spine, float look, Limbs arms, Limbs legs) -> Key {
  return {.t = t,
          .root = {0.0F, height, 0.0F},
          .spine = spine,
          .head_pitch = look,
          .arms = arms,
          .legs = legs};
}

// His eyes go with the fight from one side of the sand to the other.
inline constexpr auto k_spectate_watch_keys = closed({
    on_the_bench(0.0F, {14.0F, 0.0F, 0.0F}, -3.0F),
    on_the_bench(0.22F, {12.0F, 0.0F, 9.0F}, -5.0F),
    on_the_bench(0.48F, {17.0F, 1.5F, 3.0F}, -6.0F),
    on_the_bench(0.74F, {13.0F, 0.0F, -10.0F}, -4.0F),
});

// A word with the neighbour about what he has just seen.
inline constexpr auto k_spectate_talk_keys = closed({
    on_the_bench(0.0F, {10.0F, 4.0F, 24.0F}, 1.0F),
    on_the_bench(0.18F,
                 {12.0F, 6.0F, 30.0F},
                 -3.0F,
                 {{16.0F, 5.0F, 22.0F, 58.0F}, {40.0F, 10.0F, -4.0F, 80.0F}}),
    on_the_bench(0.40F,
                 {9.0F, 4.0F, 26.0F},
                 3.0F,
                 {{16.0F, 5.0F, 22.0F, 58.0F}, {52.0F, 16.0F, 6.0F, 58.0F}}),
    on_the_bench(0.62F,
                 {13.0F, 5.0F, 28.0F},
                 -2.0F,
                 {{16.0F, 5.0F, 22.0F, 58.0F}, {38.0F, 8.0F, -8.0F, 84.0F}}),
    on_the_bench(0.82F, {11.0F, 3.0F, 20.0F}, 2.0F),
});

// Four claps to a round.
constexpr auto clap(float t, float lean, bool together) -> Key {
  float const yaw = together ? 39.0F : 6.0F;
  float const bend = together ? 100.0F : 84.0F;
  return on_the_bench(t,
                      {lean, 0.0F, 0.0F},
                      -6.0F,
                      {{34.0F, 3.0F, yaw, bend}, {34.0F, 3.0F, -yaw, bend}});
}

inline constexpr auto k_spectate_clap_keys = closed({
    clap(0.0F, 7.0F, true),
    clap(0.13F, 5.5F, false),
    clap(0.25F, 8.0F, true),
    clap(0.38F, 6.0F, false),
    clap(0.50F, 9.0F, true),
    clap(0.63F, 6.5F, false),
    clap(0.75F, 8.0F, true),
    clap(0.88F, 5.5F, false),
});

// Shouting advice, with an arm out over the row in front.
inline constexpr auto k_spectate_jeer_keys = closed({
    on_the_bench(0.0F, {15.0F, 0.0F, 0.0F}, -5.0F),
    on_the_bench(0.16F,
                 {21.0F, 0.0F, 8.0F},
                 -12.0F,
                 {{16.0F, 5.0F, 22.0F, 58.0F}, {96.0F, 6.0F, -8.0F, 40.0F}}),
    on_the_bench(0.30F,
                 {24.0F, 0.0F, 12.0F},
                 -14.0F,
                 {{16.0F, 5.0F, 22.0F, 58.0F}, {112.0F, 4.0F, -4.0F, 6.0F}}),
    on_the_bench(0.44F,
                 {21.0F, 0.0F, 8.0F},
                 -10.0F,
                 {{16.0F, 5.0F, 22.0F, 58.0F}, {98.0F, 8.0F, -10.0F, 44.0F}}),
    on_the_bench(0.60F,
                 {25.0F, 0.0F, 13.0F},
                 -14.0F,
                 {{16.0F, 5.0F, 22.0F, 58.0F}, {114.0F, 4.0F, -4.0F, 4.0F}}),
    on_the_bench(0.80F,
                 {17.0F, 0.0F, 3.0F},
                 -6.0F,
                 {{16.0F, 5.0F, 22.0F, 58.0F}, {48.0F, 6.0F, -14.0F, 56.0F}}),
});

inline constexpr Key k_arms_aloft = on_his_feet(0.0F,
                                                0.962F,
                                                {-5.0F, 0.0F, 0.0F},
                                                -9.0F,
                                                both({160.0F, 18.0F, 0.0F, 18.0F}),
                                                both({9.0F, 6.0F, 0.0F, 17.0F}));

// Up from the bench, his arms following. Played backwards he sits down again.
inline constexpr auto k_spectate_rise_keys = std::to_array<Key>({
    on_the_bench(0.0F, {14.0F, 0.0F, 0.0F}, -3.0F),
    {.t = 0.24F,
     .root = {0.0F, 0.73F, -0.35F},
     .spine = {30.0F, 0.0F, 0.0F},
     .head_pitch = -14.0F,
     .arms = both({34.0F, 10.0F, 0.0F, 62.0F}),
     .legs = both({77.0F, 9.0F, 0.0F, 94.0F})},
    {.t = 0.50F,
     .root = {0.0F, 0.88F, -0.14F},
     .spine = {17.0F, 0.0F, 0.0F},
     .head_pitch = -12.0F,
     .arms = both({88.0F, 16.0F, 0.0F, 66.0F}),
     .legs = both({39.0F, 8.0F, 0.0F, 60.0F})},
    {.t = 0.78F,
     .root = {0.0F, 0.985F, 0.0F},
     .spine = {-6.0F, 0.0F, 0.0F},
     .head_pitch = -10.0F,
     .arms = both({148.0F, 20.0F, 0.0F, 30.0F}),
     .legs = both({4.0F, 6.0F, 0.0F, 8.0F})},
    at_phase(k_arms_aloft, 1.0F),
});

// Both arms up and off the ground at every shout.
inline constexpr auto k_spectate_cheer_keys = closed({
    k_arms_aloft,
    on_his_feet(0.24F,
                0.918F,
                {4.0F, 0.0F, 3.0F},
                -6.0F,
                both({136.0F, 24.0F, 0.0F, 52.0F}),
                both({25.0F, 7.0F, 0.0F, 46.0F})),
    on_his_feet(0.50F,
                1.035F,
                {-8.0F, 0.0F, 0.0F},
                -11.0F,
                both({168.0F, 14.0F, 0.0F, 6.0F}),
                both({4.0F, 5.0F, 0.0F, 12.0F})),
    on_his_feet(0.76F,
                0.922F,
                {3.0F, 0.0F, -3.0F},
                -6.0F,
                both({140.0F, 24.0F, 0.0F, 46.0F}),
                both({24.0F, 7.0F, 0.0F, 44.0F})),
});

// One fist beats the time of a name.
inline constexpr Limbs k_one_foot_on{{16.0F, 7.0F, 0.0F, 26.0F},
                                     {5.0F, 6.0F, 0.0F, 12.0F}};

inline constexpr auto k_spectate_fist_keys = closed({
    on_his_feet(0.0F,
                0.952F,
                {4.0F, 0.0F, 10.0F},
                -7.0F,
                {{34.0F, 14.0F, 14.0F, 74.0F}, {124.0F, 12.0F, -8.0F, 82.0F}},
                k_one_foot_on),
    on_his_feet(0.26F,
                0.966F,
                {-4.0F, 0.0F, -8.0F},
                -11.0F,
                {{26.0F, 16.0F, 10.0F, 62.0F}, {166.0F, 8.0F, 0.0F, 8.0F}},
                k_one_foot_on),
    on_his_feet(0.50F,
                0.950F,
                {5.0F, 0.0F, 9.0F},
                -7.0F,
                {{36.0F, 14.0F, 14.0F, 78.0F}, {120.0F, 13.0F, -8.0F, 88.0F}},
                k_one_foot_on),
    on_his_feet(0.76F,
                0.968F,
                {-5.0F, 0.0F, -9.0F},
                -12.0F,
                {{26.0F, 16.0F, 10.0F, 60.0F}, {169.0F, 7.0F, 0.0F, 4.0F}},
                k_one_foot_on),
});

} // namespace Animation::Showcase
