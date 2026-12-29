#include "selection_manifest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace Animation {

namespace {

[[nodiscard]] auto smooth01(float t) noexcept -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

[[nodiscard]] auto variant_index_for_table(
    const VariantTableResolveInputs& inputs) noexcept -> std::pair<bool, std::size_t> {
  if (inputs.table == nullptr || inputs.table->variant_stride == 0U) {
    return {false, 0U};
  }

  auto const max_idx = static_cast<std::size_t>(inputs.table->variant_stride) - 1U;
  if (inputs.has_forced_variant_index) {
    return {true, std::min<std::size_t>(inputs.forced_variant_index, max_idx)};
  }

  if (inputs.table->variant_is_seed_based) {
    auto const seed_stride =
        (inputs.table->seed_variant_limit > 0U &&
         inputs.table->seed_variant_limit < inputs.table->variant_stride)
            ? inputs.table->seed_variant_limit
            : inputs.table->variant_stride;
    return {true, seeded_visual_variant_index(inputs.seed, seed_stride)};
  }

  if (inputs.has_variant_index_hint) {
    return {true, std::min<std::size_t>(inputs.variant_index_hint, max_idx)};
  }

  return {false, 0U};
}

} // namespace

ArchetypeVariantTable::ArchetypeVariantTable() noexcept {
  archetype_for_pose.fill(k_invalid_visual_archetype);
  state_for_pose.fill(StateId::Count);
  archetype_for_variant.fill(k_invalid_visual_archetype);
  state_for_variant.fill(StateId::Count);
}

auto seeded_visual_variant_index(std::uint32_t seed,
                                 std::uint8_t stride) noexcept -> std::uint8_t {
  if (stride == 0U) {
    return 0U;
  }

  seed ^= seed >> 16U;
  seed *= 0x7FEB352DU;
  seed ^= seed >> 15U;
  seed *= 0x846CA68BU;
  seed ^= seed >> 16U;
  return static_cast<std::uint8_t>(seed % stride);
}

auto resolve_archetype_variant_override(
    const VariantTableResolveInputs& inputs) noexcept -> VariantTableResolution {
  VariantTableResolution resolved{};
  if (inputs.table == nullptr) {
    return resolved;
  }

  auto const pose_idx = static_cast<std::size_t>(inputs.pose_intent);
  auto const pose_archetype = inputs.table->archetype_for_pose[pose_idx];
  if (pose_archetype != k_invalid_visual_archetype) {
    resolved.archetype = pose_archetype;
    resolved.archetype_changed = true;
  }

  auto const pose_state = inputs.table->state_for_pose[pose_idx];
  if (pose_state != StateId::Count) {
    resolved.state = pose_state;
    resolved.state_changed = true;
  }

  bool const trigger_matches =
      (inputs.table->variant_trigger_pose == PoseIntent::Count) ||
      (inputs.pose_intent == inputs.table->variant_trigger_pose);
  if (!trigger_matches) {
    return resolved;
  }

  auto const [has_variant_idx, variant_idx] = variant_index_for_table(inputs);
  if (!has_variant_idx) {
    return resolved;
  }

  auto const variant_archetype = inputs.table->archetype_for_variant[variant_idx];
  if (variant_archetype != k_invalid_visual_archetype) {
    resolved.archetype = variant_archetype;
    resolved.archetype_changed = true;
  }

  auto const variant_state = inputs.table->state_for_variant[variant_idx];
  if (variant_state != StateId::Count) {
    resolved.state = variant_state;
    resolved.state_changed = true;
  }

  return resolved;
}

auto combat_attack_visual_weight(CombatTransactionPhase phase,
                                 float phase_progress,
                                 float exit_blend_progress) noexcept -> float {
  switch (phase) {
  case CombatTransactionPhase::None:
    return 0.0F;
  case CombatTransactionPhase::Enter:
    return 0.28F * smooth01(phase_progress);
  case CombatTransactionPhase::Anticipation:
    return 0.28F + 0.42F * smooth01(phase_progress);
  case CombatTransactionPhase::Strike:
    return 0.70F + 0.25F * smooth01(phase_progress);
  case CombatTransactionPhase::FollowThrough:
    return 0.95F;
  case CombatTransactionPhase::Recover:
    return 0.95F - 0.15F * smooth01(phase_progress);
  case CombatTransactionPhase::ExitBlend:
    return 0.80F * (1.0F - smooth01(exit_blend_progress));
  }
  return 0.0F;
}

auto resolve_combat_playback_layer_policy(
    const CombatPlaybackLayerPolicyInputs& inputs) noexcept
    -> CombatPlaybackLayerPolicy {
  CombatPlaybackLayerPolicy policy{};
  if (!inputs.has_authoritative_combat || inputs.blocked_by_action_state) {
    return policy;
  }

  float const emphasis =
      std::clamp(inputs.attack_emphasis, 0.72F, inputs.finisher_attack ? 1.35F : 1.18F);
  policy.combat_weight =
      std::clamp(combat_attack_visual_weight(
                     inputs.phase, inputs.phase_progress, inputs.exit_blend_progress) *
                     emphasis,
                 0.0F,
                 1.0F);
  if (inputs.melee_gesture_phase >= 0.0F) {
    // Let the weapon own the hands throughout the cut. Ease into the
    // chamber and leave the follow-through for guard before the next beat.
    float const phase = inputs.melee_gesture_phase;
    policy.combat_weight =
        smooth01(phase / 0.30F) * (1.0F - smooth01((phase - 0.63F) / 0.32F));
  }

  if (inputs.phase == CombatTransactionPhase::ExitBlend &&
      policy.combat_weight <= 0.01F) {
    policy.use_base_selection = true;
    return policy;
  }

  if (inputs.preserve_base_stance) {
    policy.use_base_selection = true;
    return policy;
  }

  // Keep the gait underneath the action until its last frame. Switching to
  // a full-body clip at recovery would plant both feet mid-stride.
  bool const travelling =
      !inputs.mounted && inputs.moving && !inputs.forced_displacement;
  if ((inputs.rooted_action || travelling) && inputs.action_state_differs_from_base &&
      inputs.phase != CombatTransactionPhase::None) {
    policy.use_base_selection = true;
    if (policy.combat_weight > 0.01F) {
      policy.upper_body_source = PlaybackLayerSource::Action;
      policy.upper_body_weight = policy.combat_weight;
      // Stationary infantry step inside the attack while keeping the ready
      // stance at the pelvis. Moving infantry keep their feet on the gait.
      policy.overlay_includes_legs =
          !inputs.moving && !inputs.forced_displacement && !inputs.mounted;
    }
    return policy;
  }

  float const stance_weight = 1.0F - policy.combat_weight;
  if (inputs.selection_state_differs_from_base) {
    // The stance fades out of the whole body continuously: tapered to nothing
    // below twice the epsilon instead of dropped from 6% to zero in one frame,
    // which jerked the chest and turned the swinging hands back.
    float const taper_span = 2.0F * k_combat_stance_blend_epsilon;
    float const taper = std::clamp(stance_weight / taper_span, 0.0F, 1.0F);
    float const faded = stance_weight * taper * taper * (3.0F - 2.0F * taper);
    if (faded > 0.001F) {
      policy.full_body_source = PlaybackLayerSource::Base;
      policy.full_body_weight = faded;
    }
  } else if (inputs.phase == CombatTransactionPhase::ExitBlend &&
             inputs.action_state_differs_from_selection) {
    policy.full_body_source = PlaybackLayerSource::Action;
    policy.full_body_weight = policy.combat_weight;
  }

  return policy;
}

auto resolve_locomotion_crossfade(const LocomotionCrossfadeInputs& inputs) noexcept
    -> LocomotionCrossfade {
  float const locomotion = std::clamp(inputs.locomotion_presence, 0.0F, 1.0F);
  float const run = std::clamp(inputs.run_presence, 0.0F, 1.0F);
  float const lateral = std::clamp(std::abs(inputs.lateral_share), 0.0F, 1.0F);
  bool const strafing_left = inputs.lateral_share < 0.0F;
  StateId const walk_strafe =
      strafing_left ? StateId::WalkStrafeLeft : StateId::WalkStrafeRight;
  StateId const run_strafe =
      strafing_left ? StateId::RunStrafeLeft : StateId::RunStrafeRight;

  struct Candidate {
    StateId state;
    float weight;
  };
  std::array<Candidate, 5> const candidates{{
      {StateId::Idle, 1.0F - locomotion},
      {StateId::Walk, locomotion * (1.0F - run) * (1.0F - lateral)},
      {walk_strafe, locomotion * (1.0F - run) * lateral},
      {StateId::Run, locomotion * run * (1.0F - lateral)},
      {run_strafe, locomotion * run * lateral},
  }};

  // Keep the two largest contributions. The movement order can name a
  // forward walk even when all the weight belongs to idle and a side step.
  Candidate first{inputs.resolved, -1.0F};
  Candidate second = first;
  for (auto const& candidate : candidates) {
    if (candidate.weight > first.weight) {
      second = first;
      first = candidate;
    } else if (candidate.weight > second.weight) {
      second = candidate;
    }
  }

  // Keep the layer order stable as a stride fades through half weight.
  // When the requested clip didn't make the pair, prefer a moving base.
  if (second.weight > 0.0F &&
      (second.state == inputs.resolved ||
       (first.state == StateId::Idle && inputs.resolved != StateId::Idle))) {
    std::swap(first, second);
  }
  float const weight = second.weight / (first.weight + second.weight);
  return {.active = weight > k_locomotion_crossfade_epsilon,
          .primary = first.state,
          .secondary = second.state,
          .secondary_weight = weight};
}

} // namespace Animation
