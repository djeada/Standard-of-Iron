#pragma once

#include <QVector3D>

#include <array>
#include <cstddef>
#include <cstdint>

namespace Render::GL::IronDragon {

using V = QVector3D;

// The skeleton at rest, in metres from the middle of the chest. +Z is the way it flies,
// +X its left side. Of every pair the right one comes first.
inline constexpr std::size_t k_neck_count = 5;
inline constexpr std::size_t k_tail_count = 9;
inline constexpr std::size_t k_finger_count = 4;
inline constexpr std::array<float, 2> k_sides{-1.F, 1.F};

inline constexpr std::array<V, k_neck_count> k_neck{{{0, .20F, .46F},
                                                     {0, .34F, .69F},
                                                     {0, .54F, .87F},
                                                     {0, .74F, 1.03F},
                                                     {0, .89F, 1.23F}}};
inline constexpr V k_nape{0, .95F, 1.46F};
inline constexpr V k_jaw_hinge{0, .835F, 1.52F};
// Where the fire comes from, as the skull carries it.
inline constexpr V k_throat{0, .815F, 2.20F};
inline constexpr V k_loin{0, .15F, -.22F};

inline constexpr float k_tail_link = .36F;
constexpr auto tail_joint(std::size_t i) -> V {
  float const n = static_cast<float>(i);
  return {0, .10F - .022F * n, -.74F - k_tail_link * n};
}

struct Leg {
  V socket;
  V knee;
  V ankle;
  V toes;
};
constexpr auto leg(bool hind, float s) -> Leg {
  return hind ? Leg{{s * .185F, .02F, -.60F},
                    {s * .33F, -.40F, -.36F},
                    {s * .30F, -.72F, -.74F},
                    {s * .31F, -.98F, -.62F}}
              : Leg{{s * .25F, -.17F, .36F},
                    {s * .41F, -.49F, .14F},
                    {s * .34F, -.80F, .38F},
                    {s * .34F, -.93F, .46F}};
}
// Fore left and right, then hind.
inline constexpr std::array<Leg, 4> k_legs{
    leg(false, -1), leg(false, 1), leg(true, -1), leg(true, 1)};

struct Finger {
  V middle;
  V tip;
};
struct Wing {
  V shoulder;
  V elbow;
  V wrist;
  std::array<Finger, k_finger_count> fingers;
};
constexpr auto wing(float s) -> Wing {
  return {{s * .27F, .21F, .20F},
          {s * .90F, .40F, -.24F},
          {s * 1.62F, .50F, .40F},
          {{{{s * 2.98F, .66F, .50F}, {s * 4.30F, .44F, -.14F}},
            {{s * 2.72F, .64F, -.50F}, {s * 3.72F, .32F, -1.50F}},
            {{s * 2.26F, .60F, -.86F}, {s * 2.86F, .26F, -2.12F}},
            {{s * 1.74F, .54F, -.86F}, {s * 1.88F, .22F, -2.14F}}}}};
}
inline constexpr std::array<Wing, 2> k_wings{wing(-1), wing(1)};

// Every bone hangs on one that comes before it.
enum class Bone : std::uint8_t {
  Hips,
  Chest,
  Neck,
  Skull = Neck + k_neck_count,
  Jaw,
  Tail,
  Legs = Tail + k_tail_count,
  Wings = Legs + 4 * 4,
  Count = Wings + 2 * (3 + 2 * k_finger_count),
};
inline constexpr std::size_t k_bones = static_cast<std::size_t>(Bone::Count);

enum class LegBone : std::uint8_t {
  Thigh,
  Shank,
  Foot,
  Toes
};
enum class WingBone : std::uint8_t {
  Arm,
  Forearm,
  Hand,
  Fingers
};

constexpr auto operator+(Bone bone, std::size_t further) -> Bone {
  return static_cast<Bone>(static_cast<std::size_t>(bone) + further);
}
constexpr auto leg_bone(std::size_t leg, LegBone part) -> Bone {
  return Bone::Legs + (leg * 4 + static_cast<std::size_t>(part));
}
constexpr auto wing_bone(std::size_t wing, WingBone part) -> Bone {
  return Bone::Wings +
         (wing * (3 + 2 * k_finger_count) + static_cast<std::size_t>(part));
}
// The half of a finger next to the wrist, or the one beyond its middle.
constexpr auto finger_bone(std::size_t wing, std::size_t finger, bool outer) -> Bone {
  return wing_bone(wing, WingBone::Fingers) + (finger * 2 + (outer ? 1 : 0));
}

// The material of creature.frag, see character_roles.glsl.
inline constexpr int k_dragon_material = 9;

// What the shader paints. The colours come with every dragon.
enum class Role : std::uint8_t {
  Body = 1,
  Membrane,
  Horn,
  Tooth,
  Eye,
  Count = Eye
};

} // namespace Render::GL::IronDragon
