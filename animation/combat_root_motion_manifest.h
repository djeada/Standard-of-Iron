#pragma once

#include <cstdint>

#include "combat_contact.h"
#include "combat_manifest.h"

namespace Animation {

struct CombatRootMotionInputs {
  bool attacking{false};
  bool melee{false};
  bool mounted{false};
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

  bool body_displaced_by_simulation{false};
  bool simulation_owns_lunge{false};
  std::uint32_t seed{0U};
};

struct CombatRootMotionSample {
  bool active{false};

  float forward_offset{0.0F};

  float world_offset_x{0.0F};
  float world_offset_z{0.0F};

  float pitch_degrees{0.0F};

  float roll_degrees{0.0F};

  float squash{0.0F};
};

inline constexpr float k_combat_root_pivot_height = 0.0F;

// Playback only. The original, increasing gesture clock still owns blend
// weights, hit timing, and any weapon swept by the simulation.
[[nodiscard]] auto deflected_swing_phase(CombatAttackFamily family,
                                         float phase) noexcept -> float;

[[nodiscard]] auto melee_lunge_offset(CombatAttackFamily family,
                                      float attack_phase,
                                      MeleeExchangeOutcome outcome,
                                      bool formation_member) noexcept -> float;

[[nodiscard]] auto resolve_combat_root_motion(
    const CombatRootMotionInputs& inputs) noexcept -> CombatRootMotionSample;

} // namespace Animation
