#include <numbers>

#include "render/creature/humanoid/pipeline/humanoid_animation_selection_internal.h"

namespace Render::Creature::Pipeline {

using namespace humanoid_animation_selection_detail;

namespace {

auto apply_ambient_idle_crossfade(HumanoidAnimationSelection& selection,
                                  const Render::GL::HumanoidAnimationContext& anim,
                                  const UnitVisualSpec& spec,
                                  std::uint32_t seed,
                                  const Render::GL::HumanoidVariant* variant) noexcept
    -> bool {
  if (anim.ambient_idle_type == Render::GL::AmbientIdleType::None) {
    return false;
  }
  if (selection.state != Render::Creature::AnimationStateId::Idle &&
      selection.state != Render::Creature::AnimationStateId::RidingIdle) {
    return false;
  }
  float const blend = std::clamp(anim.ambient_idle_blend, 0.0F, 1.0F);
  if (blend >= 0.999F) {
    return true;
  }

  HumanoidAnimationSelection const ambient = selection;

  Render::GL::HumanoidAnimationContext resting = anim;
  resting.ambient_idle_type = Render::GL::AmbientIdleType::None;
  resting.ambient_idle_phase = 0.0F;
  resting.ambient_idle_blend = 0.0F;
  selection = build_selection_for_pose(
      spec, resting, Render::Creature::resolve_pose(resting.inputs), seed, variant);

  if (blend > 0.001F && ambient.clip_id.has_value()) {
    selection.full_body_blend = playback_layer_from_selection(
        ambient, blend, Render::Creature::PlaybackLayerMode::FullBodyBlend);
  }
  return true;
}

auto locomotion_pose_intent(Render::Creature::AnimationStateId state) noexcept
    -> Animation::PoseIntent {
  switch (state) {
  case Render::Creature::AnimationStateId::Walk:
    return Animation::PoseIntent::Walk;
  case Render::Creature::AnimationStateId::Run:
    return Animation::PoseIntent::Run;
  case Render::Creature::AnimationStateId::WalkStrafeLeft:
    return Animation::PoseIntent::WalkStrafeLeft;
  case Render::Creature::AnimationStateId::WalkStrafeRight:
    return Animation::PoseIntent::WalkStrafeRight;
  case Render::Creature::AnimationStateId::RunStrafeLeft:
    return Animation::PoseIntent::RunStrafeLeft;
  case Render::Creature::AnimationStateId::RunStrafeRight:
    return Animation::PoseIntent::RunStrafeRight;
  default:
    return Animation::PoseIntent::Idle;
  }
}

auto is_locomotion_state(Render::Creature::AnimationStateId state) noexcept -> bool {
  return state == Render::Creature::AnimationStateId::Idle ||
         Animation::is_stride_state(state);
}

// A kneeling soldier who steps up to a nearer enemy rises over the stride and
// sinks back as he plants his feet. Both sides of the switch meet at the same
// mix, so neither takes a single frame.
auto apply_hold_step_crossfade(HumanoidAnimationSelection& selection,
                               const Render::GL::HumanoidAnimationContext& anim,
                               const UnitVisualSpec& spec,
                               std::uint32_t seed,
                               const Render::GL::HumanoidVariant* variant) noexcept
    -> bool {
  using State = Render::Creature::AnimationStateId;
  auto const& in = anim.inputs;
  if (!in.is_in_hold_mode || in.is_exiting_hold || in.is_mounted || in.is_attacking ||
      in.is_casting || in.is_hit_reacting || in.is_healing || in.is_constructing ||
      in.is_dying || in.is_dead || in.has_body_clip() ||
      Render::GL::in_defensive_shell(in) ||
      Render::GL::hold_transition_amount(in) < 0.999F) {
    return false;
  }
  bool const striding = Animation::is_stride_state(selection.state);
  if (!striding && selection.state != State::Hold) {
    return false;
  }
  float const stride = std::clamp(anim.gait.locomotion_presence, 0.0F, 1.0F);
  float const weight = striding ? 1.0F - stride : stride;
  if (weight <= 0.01F) {
    return false;
  }
  auto const other = build_selection_for_pose(
      spec,
      anim,
      Render::Creature::resolve_pose_for_intent(striding ? Animation::PoseIntent::Hold
                                                         : Animation::PoseIntent::Walk),
      seed,
      variant);
  if (!other.clip_id.has_value() || other.clip_id == selection.clip_id) {
    return false;
  }
  selection.full_body_blend = playback_layer_from_selection(
      other, weight, Render::Creature::PlaybackLayerMode::FullBodyBlend);
  return true;
}

// Backpedalling plays the entire gait backwards. Mirror the side clip
// as well, or the planted foot travels with a diagonal retreat.
auto lateral_clip_share(const Render::GL::HumanoidAnimationContext& anim) noexcept
    -> float {
  if (!anim.inputs.visual_movement.facing_independent_of_travel) {
    return 0.0F;
  }
  return anim.gait.reverse_gait ? -anim.gait.turn_amount : anim.gait.turn_amount;
}

auto apply_locomotion_crossfade(HumanoidAnimationSelection& selection,
                                const Render::GL::HumanoidAnimationContext& anim,
                                const UnitVisualSpec& spec,
                                std::uint32_t seed,
                                const Render::GL::HumanoidVariant* variant) noexcept
    -> bool {

  bool const guard_stance_held =
      (anim.inputs.is_guarding || anim.inputs.is_exiting_guard) &&
      !steps_over_ground(anim);
  if (!is_locomotion_state(selection.state) || anim.inputs.is_attacking ||
      anim.inputs.is_casting || anim.inputs.is_mounted || anim.inputs.has_body_clip() ||
      anim.inputs.is_in_hold_mode || anim.inputs.is_exiting_hold || guard_stance_held ||
      anim.inputs.is_hit_reacting || anim.inputs.is_healing ||
      anim.inputs.is_constructing || anim.inputs.is_dying || anim.inputs.is_dead) {
    return false;
  }

  // Batch callers can supply a walk or run phase without sampling a gait.
  // A sampled stop has a cycle duration even when its stride weight is zero.
  if (anim.gait.cycle_time <= 0.0F && anim.gait.locomotion_presence <= 0.0F) {
    return false;
  }

  auto const crossfade = Animation::resolve_locomotion_crossfade({
      .resolved = selection.state,
      .locomotion_presence = anim.gait.locomotion_presence,
      .run_presence = anim.gait.run_presence,
      .lateral_share = lateral_clip_share(anim),
  });
  if (!crossfade.active && crossfade.primary == selection.state) {
    return false;
  }

  auto const build = [&](Render::Creature::AnimationStateId state) {
    return build_selection_for_pose(
        spec,
        anim,
        Render::Creature::resolve_pose_for_intent(locomotion_pose_intent(state)),
        seed,
        variant);
  };
  auto const primary = build(crossfade.primary);
  if (!primary.clip_id.has_value()) {
    return false;
  }
  if (!crossfade.active) {
    selection = primary;
    return true;
  }
  auto const secondary = build(crossfade.secondary);
  if (!secondary.clip_id.has_value() || primary.clip_id == secondary.clip_id) {
    return false;
  }

  selection = primary;
  selection.full_body_blend =
      playback_layer_from_selection(secondary,
                                    crossfade.secondary_weight,
                                    Render::Creature::PlaybackLayerMode::FullBodyBlend);
  return true;
}

auto apply_hold_stance_crossfade(HumanoidAnimationSelection& selection,
                                 const Render::GL::HumanoidAnimationContext& anim,
                                 const UnitVisualSpec& spec,
                                 std::uint32_t seed,
                                 const Render::GL::HumanoidVariant* variant) noexcept
    -> bool {
  bool const holding = anim.inputs.is_in_hold_mode || anim.inputs.is_exiting_hold;
  bool const guarding = anim.inputs.is_guarding || anim.inputs.is_exiting_guard;
  if (!holding && !guarding) {
    return false;
  }
  if (selection.state != Render::Creature::AnimationStateId::Hold) {
    return false;
  }

  float const blend = holding ? Render::GL::hold_transition_amount(anim.inputs)
                              : Render::GL::guard_pose_amount(anim.inputs);
  if (blend >= 0.999F) {
    return false;
  }

  HumanoidAnimationSelection const kneeling = selection;

  Render::GL::HumanoidAnimationContext standing = anim;
  standing.inputs.is_in_hold_mode = false;
  standing.inputs.is_exiting_hold = false;
  standing.inputs.hold_entry_progress = 0.0F;
  standing.inputs.hold_exit_progress = 0.0F;
  standing.inputs.is_guarding = false;
  standing.inputs.is_exiting_guard = false;
  standing.inputs.guard_pose_progress = 0.0F;
  selection = build_selection_for_pose(
      spec, standing, Render::Creature::resolve_pose(standing.inputs), seed, variant);

  if (blend > 0.001F && kneeling.clip_id.has_value()) {
    selection.full_body_blend = playback_layer_from_selection(
        kneeling, blend, Render::Creature::PlaybackLayerMode::FullBodyBlend);
  }
  return true;
}

auto apply_construction_crossfade(HumanoidAnimationSelection& selection,
                                  const Render::GL::HumanoidAnimationContext& anim,
                                  const UnitVisualSpec& spec,
                                  std::uint32_t seed,
                                  const Render::GL::HumanoidVariant* variant) noexcept
    -> bool {
  float const blend = std::clamp(anim.construction_blend, 0.0F, 1.0F);
  if (anim.construction_role == Animation::HumanoidConstructionRole::None ||
      anim.inputs.is_attacking || anim.inputs.is_hit_reacting ||
      anim.inputs.is_mounted || anim.inputs.is_dying || anim.inputs.is_dead) {
    return false;
  }

  auto const build_rest_selection = [&]() {
    Render::GL::HumanoidAnimationContext resting = anim;
    resting.inputs.is_constructing = false;
    resting.construction_role = Animation::HumanoidConstructionRole::None;
    resting.construction_blend = 0.0F;
    return build_selection_for_pose(
        spec, resting, Render::Creature::resolve_pose(resting.inputs), seed, variant);
  };
  if (blend <= 0.001F) {
    selection = build_rest_selection();
    return true;
  }

  Render::GL::HumanoidAnimationContext working = anim;
  working.inputs.is_constructing = true;
  HumanoidAnimationSelection const work_selection = build_selection_for_pose(
      spec, working, Render::Creature::resolve_pose(working.inputs), seed, variant);
  if (!work_selection.clip_id.has_value()) {
    return false;
  }

  selection = work_selection;
  if (blend >= 0.999F) {
    return true;
  }

  HumanoidAnimationSelection const rest_selection = build_rest_selection();
  if (rest_selection.clip_id.has_value()) {
    selection.full_body_blend = playback_layer_from_selection(
        rest_selection,
        1.0F - blend,
        Render::Creature::PlaybackLayerMode::FullBodyBlend);
  }
  return true;
}

} // namespace

void blend_out_interrupted_clip(HumanoidAnimationSelection& selection,
                                std::uint16_t outgoing_clip,
                                float outgoing_phase,
                                float weight) noexcept {
  if (outgoing_clip == Animation::k_unmapped_clip || weight <= 0.001F ||
      !selection.clip_id.has_value() || selection.clip_id == outgoing_clip) {
    return;
  }
  HumanoidAnimationSelection outgoing = selection;
  outgoing.clip_id = outgoing_clip;
  outgoing.phase = std::clamp(outgoing_phase, 0.0F, 1.0F);
  outgoing.clip_variant = 0U;
  outgoing.full_body_blend = {};
  outgoing.upper_body_overlay = {};
  selection.full_body_blend =
      playback_layer_from_selection(outgoing,
                                    std::clamp(weight, 0.0F, 1.0F),
                                    Render::Creature::PlaybackLayerMode::FullBodyBlend);
}

namespace {

auto resolve_selection_layers(const UnitVisualSpec& spec,
                              const Render::GL::HumanoidAnimationContext& anim,
                              std::uint32_t seed,
                              const Render::GL::HumanoidVariant* variant) noexcept
    -> HumanoidAnimationSelection;

auto gesture_rides_locomotion(const Render::GL::HumanoidAnimationContext& anim) noexcept
    -> bool {
  auto const clip = anim.inputs.body_clip;
  return clip >= Animation::k_humanoid_gesture_first_clip &&
         clip < Animation::k_humanoid_gesture_first_clip +
                    Animation::k_humanoid_gesture_clip_count &&
         Render::Creature::is_moving_animation(anim.inputs.movement_state) &&
         !anim.inputs.is_mounted && !anim.inputs.is_attacking &&
         !anim.inputs.is_dying && !anim.inputs.is_dead;
}

auto resolve_saddle_layers(const UnitVisualSpec& spec,
                           const Render::GL::HumanoidAnimationContext& anim,
                           std::uint32_t seed,
                           const Render::GL::HumanoidVariant* variant) noexcept
    -> HumanoidAnimationSelection;

} // namespace

auto resolve_humanoid_animation_selection(
    const UnitVisualSpec& spec,
    const Render::GL::HumanoidAnimationContext& anim,
    std::uint32_t seed,
    const Render::GL::HumanoidVariant* variant) noexcept -> HumanoidAnimationSelection {
  if (anim.inputs.astride) {
    return resolve_saddle_layers(spec, anim, seed, variant);
  }
  if (!gesture_rides_locomotion(anim)) {
    return resolve_selection_layers(spec, anim, seed, variant);
  }
  Render::GL::HumanoidAnimationContext walking = anim;
  walking.inputs.body_clip = Animation::k_unmapped_clip;
  HumanoidAnimationSelection selection =
      resolve_selection_layers(spec, walking, seed, variant);
  HumanoidAnimationSelection gesture = selection;
  gesture.clip_id = anim.inputs.body_clip;
  gesture.clip_variant = 0U;
  gesture.phase = std::clamp(anim.inputs.body_clip_phase, 0.0F, 1.0F);
  selection.upper_body_overlay = playback_layer_from_selection(
      gesture, 1.0F, Render::Creature::PlaybackLayerMode::UpperBodyOverlay);
  return selection;
}

namespace {

void keep_weapon_ready_while_stepping(HumanoidAnimationSelection& selection,
                                      const Render::GL::HumanoidAnimationContext& anim,
                                      std::uint32_t seed) noexcept {
  bool const strides = Animation::is_stride_state(selection.state);
  bool const guarding = (anim.inputs.is_guarding || anim.inputs.is_exiting_guard) &&
                        !anim.inputs.is_attacking;
  if (!steps_over_ground(anim) || (!anim.inputs.keeps_weapon_ready() && !guarding) ||
      !strides || selection.upper_body_overlay.active() ||
      anim.inputs.is_hit_reacting || !body_is_free(anim.inputs)) {
    return;
  }
  HumanoidAnimationSelection ready = selection;
  ready.clip_variant = 0U;
  if (guarding) {
    // Keep the guard through a step without applying the planted lower body.
    ready.state = Render::Creature::AnimationStateId::Hold;
    update_clip_id(ready);
  } else {
    ready.clip_id = Animation::k_humanoid_combat_ready_clip;
  }
  if (Render::GL::on_his_own_guard(anim.inputs)) {
    ready.clip_id = Animation::k_humanoid_guard_clip;
  }
  ready.phase = ready_breath_phase(anim, seed);
  float const amount = guarding ? Render::GL::guard_pose_amount(anim.inputs) : 1.0F;
  selection.upper_body_overlay = playback_layer_from_selection(
      ready, amount, Render::Creature::PlaybackLayerMode::ArmsOverlay);
}

// Both feet sample the existing gait clock. Leave the authored pelvis
// and its hand path alone, even during a sidestep or a reversal.
auto combat_stride(const HumanoidAnimationSelection& action,
                   const Render::GL::HumanoidAnimationContext& anim) noexcept
    -> HumanoidPlaybackLayerSelection {
  auto const& in = anim.inputs;
  if (action.clip_id == Animation::k_humanoid_rpg_sword_spin_clip || in.is_mounted ||
      in.visual_movement.forced_displacement || in.is_in_hold_mode ||
      anim.gait.is_airborne || anim.gait.locomotion_presence <= 0.0F) {
    return {};
  }
  // A diagonal step can change pace mid-swing. Resolve the same direction
  // at both speeds before blending them, so neither foot changes tracks.
  auto const direction_at = [&](bool running) {
    return Animation::resolve_locomotion_crossfade({
        .locomotion_presence = 1.0F,
        .run_presence = running ? 1.0F : 0.0F,
        .lateral_share = lateral_clip_share(anim),
    });
  };
  auto const resolve = [&](AnimationStateId state) -> StrideClip {
    return {state,
            ArchetypeRegistry::instance().resolve_bpat_clip(action.resolved_archetype,
                                                            state)};
  };
  float const run = std::clamp(anim.gait.run_presence, 0.0F, 1.0F);
  bool const running = run > 0.5F;
  auto const mix = direction_at(running);
  auto const primary = resolve(mix.primary);
  if (primary.clip_id == Animation::k_unmapped_clip) {
    return {};
  }
  StrideBlend blend;
  if (mix.active) {
    blend.direction = resolve(mix.secondary);
    blend.direction_weight = mix.secondary_weight;
  }
  float const pace = std::min(run, 1.0F - run);
  if (pace > Animation::k_locomotion_crossfade_epsilon) {
    auto const other = direction_at(!running);
    blend.pace = resolve(other.primary);
    blend.pace_weight = pace;
    if (other.active) {
      blend.pace_direction = resolve(other.secondary);
    }
  }
  return {.archetype = action.resolved_archetype,
          .state = mix.primary,
          .phase = anim.gait.cycle_phase,
          .weight = anim.gait.locomotion_presence,
          .clip_id = primary.clip_id,
          .mode = PlaybackLayerMode::LegsOverlay,
          .stride_blend = blend};
}

void apply_hit_reaction_while_moving_or_mounted(
    HumanoidAnimationSelection& selection,
    const Render::GL::HumanoidAnimationContext& anim) noexcept {
  if (!anim.inputs.is_hit_reacting || anim.inputs.is_attacking ||
      anim.inputs.is_dying || anim.inputs.is_dead || anim.inputs.is_in_hold_mode ||
      anim.inputs.is_exiting_hold || Render::GL::in_defensive_shell(anim.inputs) ||
      anim.inputs.has_body_clip()) {
    return;
  }
  if (!anim.inputs.is_mounted && !steps_over_ground(anim)) {
    return;
  }
  auto const clip = reaction_clip_for(anim.inputs);
  if (clip == Animation::k_unmapped_clip || selection.clip_id == clip) {
    return;
  }
  float const progress = std::clamp(anim.inputs.hit_reaction_progress, 0.0F, 1.0F);
  float const bell = std::sin(std::numbers::pi_v<float> * progress);
  float const peak_weight =
      anim.inputs.is_mounted
          ? std::clamp(anim.inputs.hit_reaction_intensity * 0.95F, 0.45F, 0.78F)
          : 0.85F;
  float const weight = bell * peak_weight;
  if (weight <= 0.01F) {
    return;
  }
  HumanoidAnimationSelection reaction = selection;
  reaction.clip_id = clip;
  reaction.clip_variant = 0U;
  reaction.phase = progress;
  selection.upper_body_overlay = playback_layer_from_selection(
      reaction, weight, Render::Creature::PlaybackLayerMode::UpperBodyOverlay);
}

auto resolve_action_layers(const UnitVisualSpec& spec,
                           const Render::GL::HumanoidAnimationContext& anim,
                           std::uint32_t seed,
                           const Render::GL::HumanoidVariant* variant) noexcept
    -> HumanoidAnimationSelection;

// A player moves his man's feet whatever the arms are about: a blow he takes, his
// guard, his weapon at the ready.
auto arms_and_feet_apart(const Render::GL::HumanoidAnimationContext& anim) noexcept
    -> bool {
  auto const& in = anim.inputs;
  if (!in.visual_movement.facing_independent_of_travel || in.is_mounted ||
      in.is_attacking || !body_is_free(in) || anim.gait.is_airborne ||
      anim.gait.locomotion_presence <= 0.0F) {
    return false;
  }
  if (in.is_hit_reacting) {
    // A dodge takes the legs along.
    return in.hit_reaction_kind != Engine::Core::HitReactionKind::Evade;
  }
  bool const ready_at_a_walk =
      in.in_direct_fight && !Render::Creature::is_running_animation(in.movement_state);
  return in.is_guarding || in.is_exiting_guard || ready_at_a_walk;
}

// What his arms would do if he stood.
auto resolve_standing_layers(const UnitVisualSpec& spec,
                             const Render::GL::HumanoidAnimationContext& anim,
                             std::uint32_t seed,
                             const Render::GL::HumanoidVariant* variant) noexcept
    -> HumanoidAnimationSelection {
  auto standing = anim;
  standing.inputs.movement_state = Render::Creature::MovementAnimationState::Idle;
  standing.gait.locomotion_presence = 0.0F;
  standing.gait.run_presence = 0.0F;
  return resolve_action_layers(spec, standing, seed, variant);
}

// Where a man on foot would only stand, a rider holds the reins: at an easy pace and at
// a gallop. Whoever does anything else has other clips for it.
struct ReinClips {
  std::uint16_t easy;
  std::uint16_t gallop;
};

auto rein_clips_for(std::optional<std::uint16_t> standing) noexcept
    -> std::optional<ReinClips> {
  if (standing == Animation::k_humanoid_idle_clip) {
    return ReinClips{Animation::k_humanoid_astride_idle_clip,
                     Animation::k_humanoid_astride_gallop_clip};
  }
  if (standing == Animation::k_humanoid_idle_bow_rest_clip) {
    return ReinClips{Animation::k_humanoid_astride_idle_bow_clip,
                     Animation::k_humanoid_astride_gallop_bow_clip};
  }
  return std::nullopt;
}

auto resolve_saddle_layers(const UnitVisualSpec& spec,
                           const Render::GL::HumanoidAnimationContext& anim,
                           std::uint32_t seed,
                           const Render::GL::HumanoidVariant* variant) noexcept
    -> HumanoidAnimationSelection {
  using State = Render::Creature::AnimationStateId;
  auto selection = resolve_standing_layers(spec, anim, seed, variant);
  auto& over = selection.full_body_blend;
  if (selection.upper_body_overlay.active()) {
    // His legs are the saddle's, so what lies over his trunk lies over all that is his.
    over = selection.upper_body_overlay;
    over.mode = PlaybackLayerMode::FullBodyBlend;
  }
  float const gallop = std::clamp(anim.gait.run_presence, 0.0F, 1.0F);
  auto const reins = rein_clips_for(selection.clip_id);
  if (reins && !over.active()) {
    selection.state = State::RidingIdle;
    selection.clip_id = reins->easy;
    over = {.archetype = selection.resolved_archetype,
            .state = State::RidingCharge,
            .phase = anim.gait.cycle_phase,
            .weight = gallop,
            .clip_id = reins->gallop,
            .mode = PlaybackLayerMode::FullBodyBlend};
  } else if (reins) {
    selection.clip_id = gallop < 0.5F ? reins->easy : reins->gallop;
  } else if (auto const under = rein_clips_for(over.clip_id)) {
    over.clip_id = gallop < 0.5F ? under->easy : under->gallop;
  }
  selection.upper_body_overlay = {.archetype = selection.resolved_archetype,
                                  .state = State::RidingIdle,
                                  .phase = anim.idle_breath_phase,
                                  .weight = 1.0F,
                                  .clip_id = Animation::k_humanoid_astride_idle_clip,
                                  .mode = PlaybackLayerMode::SeatOverlay};
  return selection;
}

auto resolve_selection_layers(const UnitVisualSpec& spec,
                              const Render::GL::HumanoidAnimationContext& anim,
                              std::uint32_t seed,
                              const Render::GL::HumanoidVariant* variant) noexcept
    -> HumanoidAnimationSelection {
  if (arms_and_feet_apart(anim)) {
    // The stride goes on under his arms.
    auto selection = resolve_standing_layers(spec, anim, seed, variant);
    selection.upper_body_overlay = combat_stride(selection, anim);
    return selection;
  }
  HumanoidAnimationSelection selection =
      resolve_action_layers(spec, anim, seed, variant);
  apply_hit_reaction_while_moving_or_mounted(selection, anim);
  keep_weapon_ready_while_stepping(selection, anim, seed);
  return selection;
}

auto resolve_action_layers(const UnitVisualSpec& spec,
                           const Render::GL::HumanoidAnimationContext& anim,
                           std::uint32_t seed,
                           const Render::GL::HumanoidVariant* variant) noexcept
    -> HumanoidAnimationSelection {
  HumanoidAnimationSelection selection = build_selection_for_pose(
      spec, anim, Render::Creature::resolve_pose(anim.inputs), seed, variant);

  // With the bow selected the commander keeps the next arrow nocked.
  // This is the first and last frame of the draw, so neither a quick
  // release nor a walking start has to blend up from the hip.
  auto const& in = anim.inputs;
  if (in.simulation_owns_root_motion && body_is_free(in) && !in.weapons_slung &&
      !in.is_attacking && !in.is_guarding && !in.is_exiting_guard &&
      !in.is_hit_reacting && !in.is_mounted && !in.astride && !in.off_his_feet &&
      ArchetypeRegistry::instance().resolve_bpat_clip(selection.resolved_archetype,
                                                      AnimationStateId::Idle) ==
          Animation::k_humanoid_idle_bow_rest_clip) {
    selection.state = AnimationStateId::Idle;
    selection.clip_id = Animation::k_humanoid_attack_bow_clip;
    selection.clip_variant = 0U;
    selection.phase = 0.0F;
    selection.upper_body_overlay = combat_stride(selection, anim);
    return selection;
  }

  // A man takes his place in the shell by degrees: the amount is how far he has
  // raised his shield, so the shell goes up and comes down rank by rank instead
  // of appearing in one frame.
  float const shell_amount =
      std::clamp(anim.inputs.defensive_layout_amount, 0.0F, 1.0F);
  auto const defensive_clip =
      shell_amount > 0.0F ? defensive_layout_clip_for(anim.inputs.shield_formation_pose)
                          : Animation::k_unmapped_clip;
  auto const apply_defensive_overlay = [&](HumanoidAnimationSelection& target) {
    if (defensive_clip == Animation::k_unmapped_clip) {
      return;
    }
    // Both moving and planted ranks follow the same eased raise and lower.
    HumanoidAnimationSelection defensive = target;
    defensive.clip_id = defensive_clip;
    defensive.clip_variant = 0U;
    target.upper_body_overlay = playback_layer_from_selection(
        defensive, shell_amount, Render::Creature::PlaybackLayerMode::UpperBodyOverlay);
  };
  auto const apply_resource_carry_overlay = [&](HumanoidAnimationSelection& target) {
    if (!anim.inputs.is_carrying_load || anim.inputs.is_attacking ||
        anim.inputs.is_casting || anim.inputs.is_mounted ||
        anim.inputs.has_body_clip() || anim.inputs.has_authored_action_clip ||
        anim.inputs.is_in_hold_mode || anim.inputs.is_exiting_hold ||
        anim.inputs.is_guarding || anim.inputs.is_exiting_guard ||
        anim.inputs.is_hit_reacting || anim.inputs.is_healing ||
        anim.inputs.is_constructing || anim.inputs.is_dying || anim.inputs.is_dead) {
      return false;
    }

    HumanoidAnimationSelection carry = target;
    carry.clip_id = Animation::k_humanoid_resource_carry_clip;
    carry.clip_variant = 0U;
    carry.phase = std::fmod(std::max(anim.inputs.time, 0.0F), 1.8F) / 1.8F;
    target.upper_body_overlay = playback_layer_from_selection(
        carry, 1.0F, Render::Creature::PlaybackLayerMode::UpperBodyOverlay);
    return true;
  };

  auto const apply_wade_overlay = [&](HumanoidAnimationSelection& target) {
    if (!anim.inputs.is_wading || anim.inputs.wade_amount <= 0.0F ||
        anim.inputs.is_attacking || anim.inputs.is_casting || anim.inputs.is_mounted ||
        anim.inputs.has_body_clip() || anim.inputs.has_authored_action_clip ||
        anim.inputs.is_guarding || anim.inputs.is_exiting_guard ||
        anim.inputs.is_in_hold_mode || anim.inputs.is_exiting_hold ||
        Render::GL::in_defensive_shell(anim.inputs) ||
        anim.ambient_idle_type != Render::GL::AmbientIdleType::None ||
        anim.inputs.is_hit_reacting || anim.inputs.is_healing ||
        anim.inputs.is_constructing || anim.inputs.is_dying || anim.inputs.is_dead) {
      return false;
    }

    HumanoidAnimationSelection wade = target;
    wade.clip_id = Animation::k_humanoid_wade_clip;
    wade.clip_variant = 0U;

    wade.phase = anim.gait.cycle_phase;
    target.upper_body_overlay = playback_layer_from_selection(
        wade,
        std::clamp(anim.inputs.wade_amount, 0.0F, 1.0F),
        Render::Creature::PlaybackLayerMode::UpperBodyOverlay);
    return true;
  };

  if (apply_construction_crossfade(selection, anim, spec, seed, variant)) {
    return selection;
  }

  if (apply_hold_step_crossfade(selection, anim, spec, seed, variant)) {
    return selection;
  }

  if (apply_locomotion_crossfade(selection, anim, spec, seed, variant)) {
    if (!apply_wade_overlay(selection)) {
      apply_resource_carry_overlay(selection);
      apply_defensive_overlay(selection);
    }
    return selection;
  }

  if (apply_wade_overlay(selection)) {
    return selection;
  }

  if (defensive_clip != Animation::k_unmapped_clip) {

    bool const holding_still =
        (selection.state == Render::Creature::AnimationStateId::Idle ||
         selection.state == Render::Creature::AnimationStateId::Hold) &&
        !Render::Creature::is_moving_animation(anim.inputs.movement_state) &&
        !anim.inputs.is_attacking && !anim.inputs.is_dying && !anim.inputs.is_dead;
    if (holding_still) {
      HumanoidAnimationSelection defensive = selection;
      defensive.clip_id = defensive_clip;
      defensive.clip_variant = 0U;
      defensive.phase = k_formed_shield_hold_phase;
      defensive.full_body_blend = {};
      defensive.upper_body_overlay = {};
      if (shell_amount >= 0.999F) {
        return defensive;
      }
      selection.full_body_blend = playback_layer_from_selection(
          defensive, shell_amount, Render::Creature::PlaybackLayerMode::FullBodyBlend);
      selection.upper_body_overlay = {};
      return selection;
    }
    apply_defensive_overlay(selection);
    return selection;
  }

  if (apply_resource_carry_overlay(selection)) {
    return selection;
  }

  if (apply_ambient_idle_crossfade(selection, anim, spec, seed, variant)) {
    return selection;
  }

  if (apply_hold_stance_crossfade(selection, anim, spec, seed, variant)) {
    return selection;
  }

  auto const* combat =
      anim.inputs.combat_visual.authoritative ? &anim.inputs.combat_visual : nullptr;
  if (combat == nullptr || anim.inputs.is_hit_reacting || anim.inputs.is_dying ||
      anim.inputs.is_dead || anim.inputs.is_constructing || anim.inputs.is_healing) {
    return selection;
  }

  // Blending idle arms into a draw pulls the fingers off the string.
  // Crossfade into the shot once and let the stride drive just the legs.
  if (anim.inputs.is_attacking &&
      Animation::is_humanoid_bow_shot_clip(
          selection.clip_id.value_or(Animation::k_unmapped_clip))) {
    selection.upper_body_overlay = combat_stride(selection, anim);
    return selection;
  }

  bool const action_owns_the_body = anim.inputs.action_owns_the_body();
  if (action_owns_the_body && selection.clip_id == anim.inputs.authored_action_clip) {
    // The traced edge already returns to guard at the end of the clip.
    // Blending to a second guard pose between cuts rolls the wrist twice.
    // He walks into the blow and strikes it from his lunge.
    auto stride = combat_stride(selection, anim);
    stride.weight *=
        1.0F - Animation::planted_in_blow(
                   Animation::authored_humanoid_clip_markers(*selection.clip_id),
                   selection.phase);
    selection.upper_body_overlay = stride;
    return selection;
  }

  auto const base_anim = locomotion_only_context(anim);
  auto const action_anim = action_only_context(anim);
  auto const base_selection = build_selection_for_pose(
      spec, base_anim, Render::Creature::resolve_pose(base_anim.inputs), seed, variant);
  auto const action_selection =
      build_selection_for_pose(spec,
                               action_anim,
                               Render::Creature::resolve_pose(action_anim.inputs),
                               seed,
                               variant);
  if (action_owns_the_body) {
    selection = action_selection;
  }
  bool const moving =
      Render::Creature::is_moving_animation(anim.inputs.movement_state) &&
      base_selection.state != Render::Creature::AnimationStateId::Idle;
  bool const action_keeps_hold_stance =
      action_selection.clip_id.has_value() &&
      Animation::is_humanoid_hold_attack_clip(*action_selection.clip_id);

  auto const policy = Animation::resolve_combat_playback_layer_policy({
      .has_authoritative_combat = true,
      .phase = combat->phase,
      .phase_progress = combat->phase_progress,
      .exit_blend_progress = combat->exit_blend_progress,
      .attack_emphasis = combat->attack_emphasis,
      .finisher_attack = combat->finisher_attack,
      .mounted = anim.inputs.is_mounted,
      .moving = moving,
      .forced_displacement = anim.inputs.visual_movement.forced_displacement,
      .preserve_base_stance = anim.inputs.is_in_hold_mode && !action_keeps_hold_stance,
      .rooted_action = !action_owns_the_body &&
                       (anim.inputs.is_in_melee_lock || steps_over_ground(anim)),
      .action_state_differs_from_base = action_selection.state != base_selection.state,
      .selection_state_differs_from_base = selection.state != base_selection.state,
      .action_state_differs_from_selection = action_selection.state != selection.state,
      .melee_gesture_phase =
          anim.inputs.timed_melee_gesture() ? anim.inputs.authored_action_phase : -1.0F,
  });

  if (policy.use_base_selection) {
    selection = base_selection;
    if (policy.full_body_source == Animation::PlaybackLayerSource::None &&
        !apply_hold_step_crossfade(selection, base_anim, spec, seed, variant) &&
        (steps_over_ground(anim) ||
         anim.inputs.visual_movement.facing_independent_of_travel)) {
      // A directly driven commander still has a lateral stride while the
      // weapon returns to guard, even without an RTS ground measurement.
      (void)apply_locomotion_crossfade(selection, base_anim, spec, seed, variant);
    }
  }

  if (auto const* full_body = selection_from_layer_source(
          policy.full_body_source, base_selection, action_selection);
      full_body != nullptr) {
    selection.full_body_blend = playback_layer_from_selection(
        *full_body,
        policy.full_body_weight,
        Render::Creature::PlaybackLayerMode::FullBodyBlend);
  }

  if (auto const* upper_body = selection_from_layer_source(
          policy.upper_body_source, base_selection, action_selection);
      upper_body != nullptr) {
    using Render::Creature::PlaybackLayerMode;
    auto const mode = policy.overlay_includes_legs
                          ? PlaybackLayerMode::UpperBodyAndLegsOverlay
                          : PlaybackLayerMode::UpperBodyOverlay;
    selection.upper_body_overlay =
        playback_layer_from_selection(*upper_body, policy.upper_body_weight, mode);
  }

  return selection;
}

} // namespace

} // namespace Render::Creature::Pipeline
