#pragma once

#include <array>

#include "animation/rig/pose_fk.h"
#include "animation/traversal_manifest.h"

namespace Animation::Traversal {

using PoseFk::LimbAim;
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

} // namespace Animation::Traversal
