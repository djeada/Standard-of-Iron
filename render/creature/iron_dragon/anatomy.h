#pragma once

#include <array>
#include <cstddef>

#include "render/creature/iron_dragon/sculpt.h"

namespace Render::GL::IronDragon {

// Rest coordinates in metres, +Z is the direction of flight. Each distal
// joint inherits the entire chain from the chest out to its own pivot.
inline constexpr std::array<V, 4> k_neck{
    {{0, .125F, .465F}, {0, .32F, .67F}, {0, .49F, .91F}, {0, .445F, 1.18F}}};
inline constexpr V k_throat{0, -.11F, .60F};
inline constexpr V k_hip{0, .025F, -.71F};
inline constexpr float k_link = .33F;
inline constexpr std::size_t k_tail_count = 7;

struct Leg {
  V socket;
  V knee;
  V ankle;
};
inline constexpr std::array<Leg, 4> k_legs{
    {{{-.30F, .01F, .39F}, {-.45F, -.38F, .15F}, {-.34F, -.61F, .46F}},
     {{.30F, .01F, .39F}, {.45F, -.38F, .15F}, {.34F, -.61F, .46F}},
     {{-.22F, 0, -.49F}, {-.40F, -.34F, -.42F}, {-.34F, -.56F, -.89F}},
     {{.22F, 0, -.49F}, {.40F, -.34F, -.42F}, {.34F, -.56F, -.89F}}}};

struct Wing {
  V shoulder;
  V elbow;
  V wrist;
  std::array<V, 5> tips;
};
constexpr auto wing(float s) -> Wing {
  return {{s * .28F, .21F, .34F},
          {s * .92F, .30F, -.13F},
          {s * 1.52F, .42F, 1.04F},
          {{{s * 1.52F, .42F, -1.62F},
            {s * 2.35F, -.04F, -1.48F},
            {s * 3.06F, -.19F, -1.05F},
            {s * 3.65F, -.225F, -.39F},
            {s * 4.04F, -.12F, .44F}}}};
}
inline constexpr std::array<Wing, 2> k_wings{wing(-1), wing(1)};

struct WingSkin {
  Joint arm;
  std::array<Joint, 4> sails;
};
struct LegSkin {
  Joint thigh;
  Joint shank;
  Joint foot;
};

struct Skin {
  explicit Skin(bool full);

  Joint body, heart, head, mandible;
  std::array<Joint, k_neck.size() - 1> neck;
  std::array<Joint, k_tail_count> tail;
  std::array<LegSkin, k_legs.size()> legs;
  std::array<WingSkin, k_wings.size()> wings;
};

auto wing_skin(const Wing& w, bool full) -> WingSkin;
auto skin(bool full) -> const Skin&;

} // namespace Render::GL::IronDragon
