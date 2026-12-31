#include "combat_root_motion_manifest.h"

#include <algorithm>
#include <cmath>

#include "pose_curve.h"

namespace Animation {

namespace {

[[nodiscard]] auto clamp01(float t) noexcept -> float {
  return std::clamp(t, 0.0F, 1.0F);
}

[[nodiscard]] auto smooth01(float t) noexcept -> float {
  t = clamp01(t);
  return t * t * (3.0F - 2.0F * t);
}

[[nodiscard]] auto ease_in(float t) noexcept -> float {
  t = clamp01(t);
  return t * t;
}

[[nodiscard]] auto segment(float value, float start, float end) noexcept -> float {
  if (end <= start) {
    return value >= end ? 1.0F : 0.0F;
  }
  return clamp01((value - start) / (end - start));
}

[[nodiscard]] auto lunge_amplitude(CombatAttackFamily family) noexcept -> float {
  switch (family) {
  case CombatAttackFamily::Sword:
    return 0.24F;
  case CombatAttackFamily::Spear:
    return 0.30F;
  case CombatAttackFamily::Bow:
    return 0.16F;
  case CombatAttackFamily::None:
    return 0.18F;
  }
  return 0.18F;
}

[[nodiscard]] auto seed_sign(std::uint32_t seed) noexcept -> float {
  std::uint32_t v = seed ^ 0x51ED2705U;
  v ^= v >> 16U;
  v *= 0x7feb352dU;
  v ^= v >> 15U;
  return ((v >> 7U) & 1U) == 0U ? 1.0F : -1.0F;
}

// What a blow does to the man who takes it, at full strength.
struct ReactionBody {
  // Metres along the blow, and across it to the side he favours.
  float back{0.0F};
  float across{0.0F};
  // The step he catches himself with, which peaks after the blow does.
  float stumble{0.0F};
  float stumble_peak{0.0F};
  // How far his trunk gives over his hips, and how far a blow that wrings him turns
  // his shoulders.
  float trunk_degrees{0.0F};
  float turn_degrees{0.0F};
};

constexpr float k_most_a_trunk_bends = 36.0F;

[[nodiscard]] constexpr auto
reaction_body(HitReactionKind kind) noexcept -> ReactionBody {
  switch (kind) {
  case HitReactionKind::Flinch:
    return {.back = 0.075F,
            .stumble = 0.015F,
            .stumble_peak = 0.30F,
            .trunk_degrees = 16.0F,
            .turn_degrees = 17.0F};
  case HitReactionKind::Block:
    return {.back = 0.043F,
            .stumble = 0.012F,
            .stumble_peak = 0.26F,
            .trunk_degrees = 6.0F,
            .turn_degrees = 7.0F};
  case HitReactionKind::Evade:
    return {.back = 0.085F, .across = 0.075F};
  case HitReactionKind::Stagger:
    return {.back = 0.145F,
            .across = 0.040F,
            .stumble = 0.055F,
            .stumble_peak = 0.42F,
            .trunk_degrees = 24.0F,
            .turn_degrees = 20.0F};
  case HitReactionKind::Recoil:
    return {.back = 0.055F, .trunk_degrees = 7.0F};
  }
  return {};
}

[[nodiscard]] auto settle(float q, float peak) noexcept -> float {
  if (q <= peak) {
    return smooth01(q / std::max(peak, 1.0e-4F));
  }

  float const t = std::clamp((q - peak) / std::max(1.0F - peak, 1.0e-4F), 0.0F, 1.0F);
  return 1.0F - smooth01(std::pow(t, 0.55F));
}

} // namespace

auto gesture_bow_degrees(BodyGesture gesture, float seconds) noexcept -> float {
  struct Key {
    float phase;
    float degrees;
  };
  using Keys = std::array<Key, 4>;
  auto const at = [&](const Keys& keys) {
    return sample_pose_channel(
        keys, seconds, [](const Key& key) { return key.degrees; });
  };
  switch (gesture) {
  case BodyGesture::Shove:
    return at(Keys{{{0.0F, 0.0F}, {0.10F, 24.0F}, {0.18F, 20.0F}, {0.46F, 0.0F}}});
  case BodyGesture::Charge:
    return at(Keys{{{0.0F, 0.0F}, {0.12F, 16.0F}, {0.34F, 13.0F}, {0.62F, 0.0F}}});
  case BodyGesture::Breath:
    return at(Keys{{{0.0F, 0.0F}, {0.24F, -11.0F}, {0.44F, -9.0F}, {0.85F, 0.0F}}});
  case BodyGesture::None:
    break;
  }
  return 0.0F;
}

auto deflected_swing_phase(CombatAttackFamily family, float phase) noexcept -> float {
  bool const thrust = family == CombatAttackFamily::Spear;
  struct Key {
    float phase;
    float pose;
  };
  constexpr float start = 0.34F;
  if (phase <= start) {
    return phase;
  }
  std::array const keys{Key{0.0F, 0.0F},
                        Key{start, start},
                        Key{0.42F, 0.414F},
                        Key{weapon_contact_phase(family), thrust ? 0.444F : 0.469F},
                        Key{0.61F, thrust ? 0.332F : 0.407F},
                        Key{0.69F, thrust ? 0.344F : 0.416F},
                        Key{0.96F, 0.12F},
                        Key{1.0F, 0.10F}};
  return sample_pose_channel(keys, phase, [](const Key& key) { return key.pose; });
}

auto turned_swing_phase(float contact, float phase) noexcept -> float {
  if (contact <= 0.0F || contact >= 1.0F || phase <= contact) {
    return phase;
  }
  struct Key {
    float phase;
    float pose;
  };
  float const left = 1.0F - contact;
  float const home = std::min(0.08F, contact);
  std::array const keys{Key{contact, contact},
                        Key{contact + (0.30F * left), std::max(home, contact - 0.075F)},
                        Key{contact + (0.48F * left), std::max(home, contact - 0.060F)},
                        Key{1.0F, home}};
  return sample_pose_channel(keys, phase, [](const Key& key) { return key.pose; });
}

auto melee_lunge_offset(CombatAttackFamily family,
                        float attack_phase,
                        MeleeExchangeOutcome outcome,
                        bool formation_member) noexcept -> float {
  float const p = clamp01(attack_phase);
  float amplitude = lunge_amplitude(family);
  if (formation_member) {
    amplitude *= 0.55F;
  }
  float return_end = 0.95F;
  switch (outcome) {
  case MeleeExchangeOutcome::Evaded:
    amplitude *= 1.40F;
    return_end = 1.0F;
    break;
  case MeleeExchangeOutcome::Heavy:
    amplitude *= 1.15F;
    break;
  case MeleeExchangeOutcome::Blocked:
    amplitude *= 0.74F;
    break;
  case MeleeExchangeOutcome::Clean:
  case MeleeExchangeOutcome::Plain:
    break;
  }

  constexpr float k_load_back = -0.035F;
  if (p < 0.14F) {
    return k_load_back * smooth01(p / 0.14F);
  }
  if (p < 0.30F) {
    return k_load_back - 0.01F * smooth01((p - 0.14F) / 0.16F);
  }
  if (outcome == MeleeExchangeOutcome::Blocked) {
    if (p < 0.50F) {
      return std::lerp(
          k_load_back - 0.01F, amplitude, ease_in(segment(p, 0.30F, 0.50F)));
    }
    return amplitude * (1.0F - smooth01(segment(p, 0.50F, 0.72F))) -
           0.035F * impact_response(HitReactionKind::Recoil, segment(p, 0.54F, 0.94F));
  }
  if (p < 0.55F) {
    float const t = ease_in(segment(p, 0.30F, 0.55F));
    return (k_load_back - 0.01F) + (amplitude - (k_load_back - 0.01F)) * t;
  }
  if (p < 0.70F) {
    return amplitude * (1.0F - 0.08F * segment(p, 0.55F, 0.70F));
  }
  return amplitude * 0.92F * (1.0F - smooth01(segment(p, 0.70F, return_end)));
}

auto resolve_combat_root_motion(const CombatRootMotionInputs& inputs) noexcept
    -> CombatRootMotionSample {
  CombatRootMotionSample sample{};

  if (inputs.attacking && inputs.melee &&
      inputs.phase != CombatTransactionPhase::None &&
      inputs.phase != CombatTransactionPhase::ExitBlend) {
    float const p = clamp01(inputs.attack_phase);

    sample.forward_offset = inputs.simulation_owns_lunge
                                ? 0.0F
                                : melee_lunge_offset(inputs.attack_family,
                                                     p,
                                                     inputs.swing_outcome,
                                                     inputs.formation_member);

    float const windup = smooth01(segment(p, 0.08F, 0.30F)) *
                         (1.0F - smooth01(segment(p, 0.30F, 0.48F)));
    float const drive = smooth01(segment(p, 0.34F, 0.58F)) *
                        (1.0F - smooth01(segment(p, 0.66F, 0.94F)));
    float lean = 8.0F;
    if (inputs.swing_outcome == MeleeExchangeOutcome::Heavy) {
      lean = 11.0F;
    } else if (inputs.swing_outcome == MeleeExchangeOutcome::Evaded) {
      lean = 12.0F;
    }
    if (inputs.swing_outcome == MeleeExchangeOutcome::Blocked) {
      lean = 6.0F -
             11.0F * impact_response(HitReactionKind::Recoil, segment(p, 0.50F, 0.92F));
    }
    if (inputs.formation_member) {
      lean *= 0.7F;
    }
    sample.pitch_degrees = -3.0F * windup + lean * drive;
  }

  float const blow = std::hypot(inputs.recoil_dir_x, inputs.recoil_dir_z);
  if (inputs.hit_reacting && blow > 1.0e-4F) {
    auto const body = reaction_body(inputs.reaction);
    float const q = clamp01(inputs.reaction_progress);
    float const strength = std::clamp(inputs.reaction_intensity, 0.5F, 2.0F);
    float const shock = strength * impact_response(inputs.reaction, q);
    float const back =
        body.back * shock + body.stumble * strength * settle(q, body.stumble_peak);
    float const across = body.across * shock * seed_sign(inputs.seed);
    float const dir_x = inputs.recoil_dir_x / blow;
    float const dir_z = inputs.recoil_dir_z / blow;
    sample.world_offset_x = dir_x * back + dir_z * across;
    sample.world_offset_z = dir_z * back - dir_x * across;
    float const bend = std::min(body.trunk_degrees * shock, k_most_a_trunk_bends);
    sample.give_x_degrees = dir_x * bend;
    sample.give_z_degrees = dir_z * bend;
    sample.turn_degrees = body.turn_degrees * inputs.recoil_twist * shock;
  }

  return sample;
}

} // namespace Animation
