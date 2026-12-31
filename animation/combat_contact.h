#pragma once

#include <algorithm>
#include <cstdint>

namespace Animation {

// The simulation, presentation snapshots and baked clips all use these values.
// Checkpoints store the underlying bytes.
enum class MeleeExchangeOutcome : std::uint8_t {
  Clean = 0,
  Blocked = 1,
  Evaded = 2,
  Heavy = 3,
  Plain = 4,
};

enum class HitReactionKind : std::uint8_t {
  Flinch = 0,
  Block = 1,
  Evade = 2,
  Stagger = 3,
  Recoil = 4,
};

[[nodiscard]] constexpr auto
hit_reaction_duration(HitReactionKind kind) noexcept -> float {
  switch (kind) {
  case HitReactionKind::Flinch:
    return 0.30F;
  case HitReactionKind::Block:
    return 0.34F;
  case HitReactionKind::Evade:
    return 0.36F;
  case HitReactionKind::Stagger:
    return 0.60F;
  case HitReactionKind::Recoil:
    return 0.26F;
  }
  return 0.30F;
}

// Peak as a fraction of the reaction. The initial shock reaches the hands
// and head first. A deliberate evasive step takes longer to commit.
[[nodiscard]] constexpr auto impact_peak(HitReactionKind kind) noexcept -> float {
  switch (kind) {
  case HitReactionKind::Block:
    return 0.16F;
  case HitReactionKind::Flinch:
    return 0.18F;
  case HitReactionKind::Evade:
    return 0.38F;
  case HitReactionKind::Stagger:
  case HitReactionKind::Recoil:
    return 0.20F;
  }
  return 0.20F;
}

[[nodiscard]] constexpr auto impact_response(HitReactionKind kind,
                                             float phase) noexcept -> float {
  float const peak = impact_peak(kind);
  float const q = std::clamp(phase, 0.0F, 1.0F);
  if (q < peak) {
    float const t = q / peak;
    if (kind == HitReactionKind::Evade) {
      return t * t * (3.0F - 2.0F * t);
    }
    float const rest = 1.0F - t;
    return 1.0F - rest * rest * rest;
  }
  float const t = (q - peak) / (1.0F - peak);
  return 1.0F - t * t * (3.0F - 2.0F * t);
}

// How long the shock of a blow takes to go through a body. It takes its own time
// whatever follows. Only the recovery is drawn out.
[[nodiscard]] constexpr auto shock_seconds(HitReactionKind kind,
                                           float lasting) noexcept -> float {
  return impact_peak(kind) * std::min(hit_reaction_duration(kind), lasting);
}

// How far a body is through a reaction that lasts `lasting` seconds.
[[nodiscard]] constexpr auto
reaction_phase(HitReactionKind kind, float seconds, float lasting) noexcept -> float {
  float const peak = impact_peak(kind);
  float const shock = shock_seconds(kind, lasting);
  if (seconds < shock) {
    return peak * std::max(seconds, 0.0F) / shock;
  }
  float const recovery = lasting - shock;
  return recovery > 0.0F
             ? std::min(1.0F, peak + ((1.0F - peak) * (seconds - shock) / recovery))
             : 1.0F;
}

} // namespace Animation
