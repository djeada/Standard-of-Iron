#pragma once

#include <cstdint>

#include "combat_contact.h"
#include "combat_manifest.h"

namespace Animation {

// What his trunk does for a move that has no clip of its own.
enum class BodyGesture : std::uint8_t {
  None,
  // At whoever is in front of his shield, with his weight behind it.
  Shove,
  Charge,
  // A deep breath, chest out.
  Breath
};

// How far he bends forward over his hips, in degrees, this long after he set out on
// it.
[[nodiscard]] auto gesture_bow_degrees(BodyGesture gesture,
                                       float seconds) noexcept -> float;

struct CombatRootMotionInputs {
  bool attacking{false};
  bool melee{false};
  bool formation_member{false};
  CombatTransactionPhase phase{CombatTransactionPhase::None};
  float attack_phase{0.0F};
  CombatAttackFamily attack_family{CombatAttackFamily::None};
  MeleeExchangeOutcome swing_outcome{MeleeExchangeOutcome::Clean};

  bool hit_reacting{false};
  HitReactionKind reaction{HitReactionKind::Flinch};
  float reaction_progress{0.0F};
  float reaction_intensity{1.0F};

  float recoil_dir_x{0.0F};
  float recoil_dir_z{0.0F};
  // How far the blow he took wrings him round: 1 is all the way to his right.
  float recoil_twist{0.0F};

  bool simulation_owns_lunge{false};
  std::uint32_t seed{0U};
};

struct CombatRootMotionSample {
  float forward_offset{0.0F};
  // Where the blow he took carries his whole body.
  float world_offset_x{0.0F};
  float world_offset_z{0.0F};
  // The way his trunk bends over his hips under it, and how far.
  float give_x_degrees{0.0F};
  float give_z_degrees{0.0F};
  // How far his shoulders come round with it, to his right.
  float turn_degrees{0.0F};
  // The lean of his own swing, about his feet.
  float pitch_degrees{0.0F};
};

// Playback only. The original, increasing gesture clock still owns blend
// weights, hit timing, and any weapon swept by the simulation.
[[nodiscard]] auto deflected_swing_phase(CombatAttackFamily family,
                                         float phase) noexcept -> float;

// The same for a stroke on its own clock and clip, which met a shield or a blade at
// `contact`. The weapon springs back the way it came and is taken home from there.
[[nodiscard]] auto turned_swing_phase(float contact, float phase) noexcept -> float;

[[nodiscard]] auto melee_lunge_offset(CombatAttackFamily family,
                                      float attack_phase,
                                      MeleeExchangeOutcome outcome,
                                      bool formation_member) noexcept -> float;

[[nodiscard]] auto resolve_combat_root_motion(
    const CombatRootMotionInputs& inputs) noexcept -> CombatRootMotionSample;

} // namespace Animation
