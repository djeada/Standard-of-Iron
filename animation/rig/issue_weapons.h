#pragma once

namespace Animation::Rig::IssueWeapon {

// The plain issue weapons on the authored 1.8 m figure. The renderer draws
// them from these numbers and the simulation traces blows with them: neither
// keeps a length of its own. A weapon that is longer or shorter than issue
// says by how much in its reach.

// A sword's blade starts a little above the hand that holds it.
inline constexpr float sword_blade_from_grip = 0.05F;
inline constexpr float sword_blade_length = 0.84F;
// From the grip to the point.
inline constexpr float sword_length = sword_blade_from_grip + sword_blade_length;

// A spear is held this far up from its butt.
inline constexpr float spear_butt_behind_grip = 0.28F;
inline constexpr float spear_shaft_length = 1.20F;
inline constexpr float spear_head_length = 0.18F;
// From the grip to the point.
inline constexpr float spear_length = spear_shaft_length + spear_head_length;

} // namespace Animation::Rig::IssueWeapon
