#include "transition_manifest.h"

#include <algorithm>
#include <cmath>

#include "pose_interpolation.h"

namespace Animation {

namespace {

constexpr float k_hit_reaction_seconds = 0.22F;
constexpr float k_death_seconds = 0.14F;
// Lift the weapon with the first step. A shorter fade flips the wrist
// while the blade is still moving back into the chamber.
constexpr float k_attack_entry_seconds = 0.26F;
constexpr float k_attack_chain_seconds = 0.16F;
// A shield is in the way as soon as a guard counts.
constexpr float k_stance_entry_seconds = 0.18F;
constexpr float k_work_entry_seconds = 0.24F;
constexpr float k_riding_seconds = 0.20F;
constexpr float k_locomotion_seconds = 0.22F;
constexpr float k_attack_recovery_seconds = 0.26F;
constexpr float k_stance_exit_seconds = 0.28F;
constexpr float k_work_exit_seconds = 0.24F;
constexpr float k_hit_recovery_seconds = 0.24F;
constexpr float k_hit_reaction_footing_seconds = 0.28F;
// A man struck hard is out of his pose at once. A blow in the ranks only eases him
// out of his.
constexpr float k_struck_hard_seconds = 0.06F;
constexpr float k_struck_hard_footing_seconds = 0.12F;
constexpr float k_eased_strength = 1.25F;
constexpr float k_struck_hard_strength = 1.6F;
// He is in the air at once, and his feet take his weight at once.
constexpr float k_traversal_entry_seconds = 0.10F;
constexpr float k_landing_entry_seconds = 0.06F;
constexpr float k_traversal_exit_seconds = 0.18F;
constexpr float k_midair_seconds = 0.20F;

constexpr float k_snap_floor = 0.15F;
constexpr float k_snap_ceiling = 0.95F;
constexpr float k_smooth_source_tau = 0.12F;
constexpr float k_smooth_source_margin = 1.25F;

} // namespace

auto transition_family(StateId state,
                       bool hit_reaction,
                       bool dying,
                       bool working) noexcept -> TransitionFamily {
  if (dying || state == StateId::Die || state == StateId::Dead) {
    return TransitionFamily::Death;
  }
  if (hit_reaction) {
    return TransitionFamily::HitReaction;
  }
  if (working) {
    return TransitionFamily::Work;
  }
  switch (state) {
  case StateId::Hold:
    return TransitionFamily::Stance;
  case StateId::AttackMelee:
  case StateId::AttackRanged:
  case StateId::AttackSword:
  case StateId::AttackSpear:
  case StateId::AttackBow:
  case StateId::Cast:
  case StateId::RpgSwordSlashLeft:
  case StateId::RpgSwordSlashRight:
  case StateId::RpgSwordOverhead:
  case StateId::RpgSwordThrust:
  case StateId::RpgSwordFinisher:
    return TransitionFamily::Attack;
  case StateId::RidingIdle:
  case StateId::RidingCharge:
  case StateId::RidingReining:
  case StateId::RidingBowShot:
    return TransitionFamily::Riding;
  default:
    return TransitionFamily::Locomotion;
  }
}

auto traversal_flows_on(TraversalMove from, TraversalMove to) noexcept -> bool {
  return (from == TraversalMove::WallRun &&
          (to == TraversalMove::Climb || to == TraversalMove::Mantle)) ||
         (from == TraversalMove::Climb && to == TraversalMove::Mantle);
}

namespace {

auto traversal_seconds(TraversalMove to) noexcept -> float {
  switch (to) {
  case TraversalMove::None:
    return k_traversal_exit_seconds;
  case TraversalMove::Land:
  case TraversalMove::Tumble:
    return k_landing_entry_seconds;
  case TraversalMove::Fall:
    return k_midair_seconds;
  default:
    return k_traversal_entry_seconds;
  }
}

} // namespace

auto humanoid_transition_timing(const HumanoidTransitionInputs& inputs) noexcept
    -> HumanoidTransitionTiming {
  bool const traverses =
      inputs.from_move != TraversalMove::None || inputs.to_move != TraversalMove::None;
  if (traverses && !inputs.to_hit_reaction && !inputs.to_dying) {
    float const seconds = traversal_seconds(inputs.to_move);
    return {.upper_body_seconds = seconds, .lower_body_seconds = seconds};
  }
  auto const from = transition_family(inputs.from_state, false, false, false);
  auto const to = transition_family(
      inputs.to_state, inputs.to_hit_reaction, inputs.to_dying, inputs.to_working);

  float upper = k_locomotion_seconds;
  float lower = -1.0F;
  switch (to) {
  case TransitionFamily::HitReaction: {
    float const hard = std::clamp((inputs.hit_strength - k_eased_strength) /
                                      (k_struck_hard_strength - k_eased_strength),
                                  0.0F,
                                  1.0F);
    upper = std::lerp(k_hit_reaction_seconds, k_struck_hard_seconds, hard);
    lower =
        std::lerp(k_hit_reaction_footing_seconds, k_struck_hard_footing_seconds, hard);
    break;
  }
  case TransitionFamily::Death:
    upper = k_death_seconds;
    break;
  case TransitionFamily::Attack:
    upper = from == TransitionFamily::Attack ? k_attack_chain_seconds
                                             : k_attack_entry_seconds;
    break;
  case TransitionFamily::Stance:
    upper = k_stance_entry_seconds;
    break;
  case TransitionFamily::Work:
    upper = k_work_entry_seconds;
    break;
  case TransitionFamily::Riding:
    upper = k_riding_seconds;
    break;
  case TransitionFamily::Locomotion:
    switch (from) {
    case TransitionFamily::Attack:
      upper = k_attack_recovery_seconds;
      break;
    case TransitionFamily::Stance:
      upper = k_stance_exit_seconds;
      break;
    case TransitionFamily::Work:
      upper = k_work_exit_seconds;
      break;
    case TransitionFamily::HitReaction:
      upper = k_hit_recovery_seconds;
      break;
    default:
      upper = k_locomotion_seconds;
      break;
    }
    break;
  }
  auto const bounded = [](float seconds) {
    return std::clamp(
        seconds, k_humanoid_transition_min_seconds, k_humanoid_transition_max_seconds);
  };
  return {.upper_body_seconds = bounded(upper),
          .lower_body_seconds = bounded(lower > 0.0F ? lower : upper)};
}

auto clip_phase_continues(float before,
                          float after,
                          bool loops,
                          float tolerance,
                          float delta_seconds) noexcept -> bool {
  // A sprint can turn over nearly five cycles per second during stance.
  // Allow the distance covered in a long frame, including reverse strides.
  constexpr float k_max_phase_rate = 5.0F;
  float const limit = std::max(tolerance, delta_seconds * k_max_phase_rate);
  if (!loops) {
    // A one-shot can advance during a hitch, but it cannot wrap or run backwards.
    return after - before <= limit && before - after <= tolerance;
  }
  float const delta = std::fmod(std::abs(after - before), 1.0F);
  return std::min(delta, 1.0F - delta) <= limit;
}

auto same_clip_instance(const ClipMixEntry& before,
                        const ClipMixEntry& after,
                        float delta_seconds) noexcept -> bool {
  return before.clip == after.clip &&
         (after.loops || before.phase - after.phase <= k_transition_phase_rewind) &&
         clip_phase_continues(before.phase,
                              after.phase,
                              after.loops,
                              k_transition_phase_break,
                              delta_seconds);
}

auto clip_mix_discontinuity(const ClipMix& before,
                            const ClipMix& after,
                            float delta_seconds) noexcept -> float {
  float total = 0.0F;
  std::array<bool, 3> before_matched{false, false, false};
  for (auto const& now : after) {
    if (now.clip == k_unmapped_clip || now.weight <= 0.0F) {
      continue;
    }
    float matched_weight = 0.0F;
    for (std::size_t index = 0; index < before.size(); ++index) {
      auto const& then = before[index];
      if (before_matched[index] || then.weight <= 0.0F ||
          !same_clip_instance(then, now, delta_seconds)) {
        continue;
      }
      before_matched[index] = true;
      matched_weight = then.weight;
      break;
    }
    total += std::abs(now.weight - matched_weight);
  }
  for (std::size_t index = 0; index < before.size(); ++index) {
    if (!before_matched[index] && before[index].clip != k_unmapped_clip) {
      total += std::max(0.0F, before[index].weight);
    }
  }
  return 0.5F * total;
}

auto humanoid_transition_snap_threshold(float delta_seconds) noexcept -> float {
  float const smooth_step =
      k_smooth_source_margin * std::max(0.0F, delta_seconds) / k_smooth_source_tau;
  // Even on a long frame a complete replacement must start a transition.
  return std::clamp(smooth_step, k_snap_floor, k_snap_ceiling);
}

void ClipFade::advance(float delta_seconds) noexcept {
  m_remaining = std::max(0.0F, m_remaining - std::max(0.0F, delta_seconds));
}

void ClipFade::start(float duration_seconds, bool reverse) noexcept {
  // Mirroring the fraction swaps the two smoothstep weights, even when
  // the return takes a different amount of time.
  float const fraction = reverse && active() ? 1.0F - m_remaining / m_duration : 1.0F;
  m_duration = std::max(0.0F, duration_seconds);
  m_remaining = m_duration * fraction;
}

auto ClipFade::outgoing_weight() const noexcept -> float {
  return active() ? PoseInterpolation::smoothstep(m_remaining / m_duration) : 0.0F;
}

auto humanoid_transition_link_weight(float elapsed_seconds,
                                     float duration_seconds) noexcept -> float {
  if (duration_seconds <= 0.0F) {
    return 0.0F;
  }
  return PoseInterpolation::smoothstep(1.0F - elapsed_seconds / duration_seconds);
}

} // namespace Animation
