#include "render/creature/pipeline/humanoid_transition_continuity.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

#include "animation/bpat/bpat_format.h"
#include "animation/bpat/bpat_playback.h"
#include "animation/pose_manifest.h"

namespace Render::Creature::Pipeline {

namespace {

constexpr float k_max_sample_gap_seconds = 0.25F;
constexpr float k_negligible_weight = 1.0e-3F;
constexpr std::size_t k_loop_cache_size = 256U;

auto humanoid_clip_loops(std::uint16_t clip) noexcept -> bool {
  constexpr std::int8_t k_unknown = 0;
  constexpr std::int8_t k_looping = 1;
  constexpr std::int8_t k_one_shot = 2;
  static std::array<std::atomic<std::int8_t>, k_loop_cache_size> cache{};
  if (clip >= k_loop_cache_size) {
    return true;
  }
  std::int8_t const known = cache[clip].load(std::memory_order_relaxed);
  if (known != k_unknown) {
    return known == k_looping;
  }
  auto const playback =
      resolve_bpat_playback(Render::Creature::Bpat::k_species_humanoid, clip, 0.0F);
  if (!playback.valid()) {
    return true;
  }
  cache[clip].store(playback.loops ? k_looping : k_one_shot, std::memory_order_relaxed);
  return playback.loops;
}

auto blend_weight_of(const HumanoidPlaybackLayerSelection& layer) noexcept -> float {
  return layer.active() && layer.clip_id.has_value()
             ? std::clamp(layer.weight, 0.0F, 1.0F)
             : 0.0F;
}

// These follow something that is smooth already, the step or the saddle. A fade of
// their own would leave a foot behind it.
auto follows_at_once(Render::Creature::PlaybackLayerMode mode) noexcept -> bool {
  using Render::Creature::PlaybackLayerMode;
  return mode == PlaybackLayerMode::LegsOverlay ||
         mode == PlaybackLayerMode::SeatOverlay;
}

auto requested_state(const HumanoidAnimationSelection& selection) noexcept
    -> Render::Creature::AnimationStateId {
  return blend_weight_of(selection.full_body_blend) >= 0.5F
             ? selection.full_body_blend.state
             : selection.state;
}

auto same_source(const Render::Creature::TransitionSource& lhs,
                 const Render::Creature::TransitionSource& rhs) noexcept -> bool {
  constexpr float k_same_phase = 0.02F;
  return lhs.clip_id == rhs.clip_id &&
         Animation::clip_phase_continues(
             lhs.phase, rhs.phase, humanoid_clip_loops(lhs.clip_id), k_same_phase);
}

} // namespace

auto advance_humanoid_overlay(const Render::Creature::PlaybackLayerRequest& requested,
                              HumanoidOverlayMemory& memory,
                              const HumanoidOverlayFrame& frame) noexcept
    -> Render::Creature::PlaybackLayerRequest {
  using Render::Creature::PlaybackLayerRequest;
  constexpr float k_phase_jump = 0.2F;
  constexpr float k_weight_spring = 20.0F;

  PlaybackLayerRequest target = requested;
  if (!target.active() || target.clip_id == Animation::k_unmapped_clip) {
    target = {};
  }
  target.weight = std::clamp(target.weight, 0.0F, 1.0F);
  float const elapsed = frame.time - memory.sample_time;
  bool const continuous =
      memory.valid && elapsed >= 0.0F && elapsed <= k_max_sample_gap_seconds;

  PlaybackLayerRequest next = memory.shown;
  float velocity = memory.weight_velocity;
  // Leg presence and cadence are already filtered by the motor gait.
  // Fading a previous overlay here would hold the outgoing foot in place
  // for several frames across a direction change or a long frame.
  using Render::Creature::PlaybackLayerMode;
  if (!continuous || follows_at_once(target.mode) || follows_at_once(next.mode)) {
    next = frame.full_body_takeover ? PlaybackLayerRequest{} : target;
    velocity = 0.0F;
  } else if (elapsed > 0.0F) {
    // A formation exchanges two clips in one slot. The outgoing arms have
    // to clear before the next gesture can start. At the ambient fade rate
    // that handoff takes nearly a second and can hide a whole gesture.
    constexpr float k_formation_blend_seconds = 0.14F;
    float const rate = frame.formation_fight && !frame.full_body_takeover
                           ? 1.0F / k_formation_blend_seconds
                           : k_overlay_weight_rate_per_second;
    float const max_step = rate * elapsed;
    // Starting or stopping a step changes which bones the attack drives.
    // The torso still follows the same clip and blend.
    auto const continuity_mode = [](PlaybackLayerMode mode) {
      return mode == PlaybackLayerMode::UpperBodyAndLegsOverlay
                 ? PlaybackLayerMode::UpperBodyOverlay
                 : mode;
    };
    bool const same_mode = continuity_mode(next.mode) == continuity_mode(target.mode);
    bool const same_clip = next.active() && target.active() &&
                           next.clip_id == target.clip_id &&
                           next.archetype == target.archetype &&
                           next.clip_variant == target.clip_variant && same_mode;
    if (frame.timed_melee_gesture) {
      // This weight is already eased on the strike's clock. A second
      // spring can hold a previous clip through the next point of impact.
      // A hit pause can also leave the old swing mid-cut when a new one
      // starts. Clear that pose during the beginning of the windup.
      bool const restarted = !same_clip || next.phase - target.phase > k_phase_jump;
      if (next.active() && restarted && (!target.active() || target.phase < 0.16F)) {
        constexpr float k_release_seconds = 0.105F;
        next.weight = std::max(0.0F, next.weight - elapsed / k_release_seconds);
      } else {
        next = target;
      }
      velocity = 0.0F;
    } else if (frame.full_body_takeover && next.active() && !memory.shown_combat) {
      next.weight =
          std::max(0.0F, next.weight - elapsed / k_overlay_takeover_release_seconds);
      velocity = 0.0F;
    } else if (!next.active() || next.weight <= k_negligible_weight) {
      next = {};
      velocity = 0.0F;
      if (target.active()) {
        next = target;
        next.weight = std::min(target.weight, max_step);
        velocity = std::min(rate, k_weight_spring * (target.weight - next.weight));
      }
    } else if (same_clip &&
               Animation::clip_phase_continues(next.phase,
                                               target.phase,
                                               humanoid_clip_loops(target.clip_id),
                                               k_phase_jump,
                                               elapsed)) {
      float const weight = next.weight;
      next = target;
      // Exact critically damped step. Euler integration can alternate between
      // lifting and dropping the arms when an animation frame runs long.
      float const offset = weight - target.weight;
      float const slope = velocity + k_weight_spring * offset;
      float const decay = std::exp(-k_weight_spring * elapsed);
      float const desired = target.weight + (offset + slope * elapsed) * decay;
      velocity = std::clamp(
          (velocity - k_weight_spring * slope * elapsed) * decay, -rate, rate);
      next.weight = std::clamp(desired,
                               std::max(0.0F, weight - max_step),
                               std::min(1.0F, weight + max_step));
    } else {

      next.weight = std::max(0.0F, next.weight - max_step);
      velocity = 0.0F;
    }
  }
  if (next.weight <= k_negligible_weight) {
    next = {};
    velocity = 0.0F;
  }
  if (frame.persist) {
    if (target.active() && next.active() && next.clip_id == target.clip_id) {
      memory.shown_combat = frame.combat_pose;
    } else if (!next.active()) {
      memory.shown_combat = false;
    }
    memory.shown = next;
    memory.weight_velocity = velocity;
    memory.sample_time = frame.time;
    memory.valid = true;
  }
  return next;
}

auto advance_humanoid_full_body(const Render::Creature::PlaybackLayerRequest& requested,
                                HumanoidFullBodyMemory& memory,
                                float time,
                                bool persist) noexcept
    -> Render::Creature::PlaybackLayerRequest {
  Render::Creature::PlaybackLayerRequest next = requested;
  if (!next.active() || next.clip_id == Animation::k_unmapped_clip) {
    next = {};
  }
  float const elapsed = time - memory.sample_time;
  bool const continuous =
      memory.valid && elapsed >= 0.0F && elapsed <= k_max_sample_gap_seconds;
  auto const& shown = memory.shown;
  bool const same_source =
      continuous && shown.active() && next.active() && shown.clip_id == next.clip_id &&
      shown.archetype == next.archetype && shown.clip_variant == next.clip_variant &&
      shown.state == next.state && shown.mode == next.mode;
  if (same_source) {
    float const max_step = k_full_body_weight_rate_per_second * std::max(elapsed, 0.0F);
    next.weight =
        shown.weight + std::clamp(next.weight - shown.weight, -max_step, max_step);
  }
  if (persist) {
    memory.shown = next;
    memory.sample_time = time;
    memory.valid = true;
  }
  return next;
}

auto requested_clip_mix(const HumanoidAnimationSelection& selection) noexcept
    -> Animation::ClipMix {
  float const blend = blend_weight_of(selection.full_body_blend);
  return {{
      {.clip = selection.clip_id.value_or(Animation::k_unmapped_clip),
       .phase = selection.phase,
       .weight = 1.0F - blend,
       .loops =
           humanoid_clip_loops(selection.clip_id.value_or(Animation::k_unmapped_clip))},
      {.clip = blend > 0.0F ? *selection.full_body_blend.clip_id
                            : Animation::k_unmapped_clip,
       .phase = selection.full_body_blend.phase,
       .weight = blend,
       .loops = blend > 0.0F ? humanoid_clip_loops(*selection.full_body_blend.clip_id)
                             : true},
      {},
  }};
}

auto displayed_clip_mix(const HumanoidAnimationSelection& selection) noexcept
    -> HumanoidShownMix {
  constexpr std::size_t k_candidates = 3U + Render::Creature::k_transition_source_count;
  std::array<Render::Creature::TransitionSource, k_candidates> candidates{};
  std::size_t count = 0U;
  auto add = [&](const Render::Creature::TransitionSource& source) {
    if (source.clip_id == Animation::k_unmapped_clip ||
        std::max(source.upper_body_share, source.lower_body_share) <= 0.0F) {
      return;
    }
    for (std::size_t index = 0; index < count; ++index) {
      if (same_source(candidates[index], source)) {
        candidates[index].upper_body_share += source.upper_body_share;
        candidates[index].lower_body_share += source.lower_body_share;
        return;
      }
    }
    candidates[count++] = source;
  };

  auto const& outgoing = selection.transition;
  bool const transitioning = outgoing.active();
  float const upper_out =
      transitioning ? std::clamp(outgoing.upper_body_weight, 0.0F, 1.0F) : 0.0F;
  float const lower_out =
      transitioning ? std::clamp(outgoing.lower_body_weight, 0.0F, 1.0F) : 0.0F;
  float const blend = blend_weight_of(selection.full_body_blend);
  auto const& overlay = selection.upper_body_overlay;
  // A seat has the legs whatever the arms are doing over it.
  float const seat =
      overlay.mode == PlaybackLayerMode::SeatOverlay ? blend_weight_of(overlay) : 0.0F;
  float const own_legs = (1.0F - lower_out) * (1.0F - seat);
  add({.state = selection.state,
       .clip_id = selection.clip_id.value_or(Animation::k_unmapped_clip),
       .clip_variant = selection.clip_variant,
       .phase = selection.phase,
       .upper_body_share = (1.0F - upper_out) * (1.0F - blend),
       .lower_body_share = own_legs * (1.0F - blend)});
  if (blend > 0.0F) {
    auto const& layer = selection.full_body_blend;
    add({.state = layer.state,
         .clip_id = *layer.clip_id,
         .clip_variant = layer.clip_variant,
         .phase = layer.phase,
         .upper_body_share = (1.0F - upper_out) * blend,
         .lower_body_share = own_legs * blend});
  }
  if (seat > 0.0F) {
    add({.state = overlay.state,
         .clip_id = *overlay.clip_id,
         .clip_variant = overlay.clip_variant,
         .phase = overlay.phase,
         .lower_body_share = (1.0F - lower_out) * seat});
  }
  if (transitioning) {
    for (auto const& source : outgoing.sources) {
      auto scaled = source;
      scaled.upper_body_share *= upper_out;
      scaled.lower_body_share *= lower_out;
      add(scaled);
    }
  }

  if (count > 1U) {
    // Unused entries have zero weight and sort behind every active source.
    std::sort(
        candidates.begin(), candidates.end(), [](const auto& lhs, const auto& rhs) {
          return lhs.upper_body_share + lhs.lower_body_share >
                 rhs.upper_body_share + rhs.lower_body_share;
        });
  }
  HumanoidShownMix shown{};
  float upper_total = 0.0F;
  float lower_total = 0.0F;
  for (std::size_t index = 0; index < shown.size() && index < count; ++index) {
    shown[index] = candidates[index];
    upper_total += shown[index].upper_body_share;
    lower_total += shown[index].lower_body_share;
  }
  for (auto& source : shown) {
    source.upper_body_share =
        upper_total > 0.0F ? source.upper_body_share / upper_total : 0.0F;
    source.lower_body_share =
        lower_total > 0.0F ? source.lower_body_share / lower_total : 0.0F;
  }
  if (seat > 0.0F) {
    // The first of them names the pose, and a man in the saddle is named by his arms.
    std::iter_swap(
        shown.begin(),
        std::max_element(
            shown.begin(), shown.end(), [](const auto& lhs, const auto& rhs) {
              return lhs.upper_body_share < rhs.upper_body_share;
            }));
  }
  return shown;
}

auto apply_humanoid_transition_continuity(HumanoidAnimationSelection& selection,
                                          HumanoidTransitionMemory& memory,
                                          const HumanoidTransitionFrame& frame) noexcept
    -> HumanoidTransitionResult {
  HumanoidTransitionResult result{};
  selection.transition = {};
  if (!selection.clip_id.has_value()) {
    return result;
  }

  auto const requested = requested_clip_mix(selection);
  float const delta = memory.valid ? frame.time - memory.sample_time : 0.0F;
  bool const continuous_history =
      memory.valid && delta >= 0.0F && delta <= k_max_sample_gap_seconds;

  HumanoidTransitionLink link =
      continuous_history ? memory.link : HumanoidTransitionLink{};
  auto const from_move = Animation::humanoid_traversal_move(memory.shown[0].clip_id);
  auto const to_move = Animation::humanoid_traversal_move(*selection.clip_id);
  if (continuous_history && memory.shown[0].clip_id != Animation::k_unmapped_clip &&
      !Animation::traversal_flows_on(from_move, to_move) &&
      Animation::clip_mix_discontinuity(memory.requested, requested, delta) >
          Animation::humanoid_transition_snap_threshold(delta)) {
    link.outgoing = memory.shown;
    link.started_at = frame.time;
    // An attack and the walk it returns to can already share a stride.
    // Carry the footwork through the torso blend instead of planting both
    // feet in the outgoing strike's baked stance.
    link.stride_weight =
        Animation::is_stride_state(selection.state) ? memory.stride_weight : 0.0F;
    link.timing = Animation::humanoid_transition_timing({
        .from_state = memory.shown[0].state,
        .to_state = requested_state(selection),
        .to_hit_reaction = frame.hit_reaction,
        .hit_strength = frame.hit_strength,
        .to_dying = frame.dying,
        .to_working = frame.working,
        .from_move = from_move,
        .to_move = to_move,
    });
    result.started = true;
  }

  float upper = 0.0F;
  float lower = 0.0F;
  if (link.active()) {
    float const elapsed = frame.time - link.started_at;
    upper = Animation::humanoid_transition_link_weight(elapsed,
                                                       link.timing.upper_body_seconds);
    // At the first traced frame the hand belongs wholly to the incoming
    // weapon clip. A short windup can end before a normal crossfade would.
    upper = std::min(
        upper,
        Animation::humanoid_transition_link_weight(frame.melee_windup_progress, 1.0F));
    lower = Animation::humanoid_transition_link_weight(elapsed,
                                                       link.timing.lower_body_seconds);
  }
  if (std::max(upper, lower) > k_negligible_weight) {
    selection.transition.archetype = selection.resolved_archetype;
    selection.transition.sources = link.outgoing;
    selection.transition.upper_body_weight = upper;
    selection.transition.lower_body_weight = lower;
    selection.transition.stride_weight = link.stride_weight;
  } else {
    upper = 0.0F;
    lower = 0.0F;
    link = {};
  }
  result.link_weight = upper;
  result.lower_body_link_weight = lower;

  if (frame.persist) {
    memory.link = link;
    memory.valid = true;
    memory.sample_time = frame.time;
    memory.requested = requested;
    memory.shown = displayed_clip_mix(selection);
    auto const& overlay = selection.upper_body_overlay;
    memory.stride_weight = overlay.mode == PlaybackLayerMode::LegsOverlay
                               ? blend_weight_of(overlay)
                               : 0.0F;
  }
  return result;
}

} // namespace Render::Creature::Pipeline
