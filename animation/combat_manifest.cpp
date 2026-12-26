#include "combat_manifest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace Animation {

namespace {

constexpr float k_recover_entry_phase = 0.60F;
constexpr float k_recover_catch_up_seconds = 0.10F;
constexpr float k_strike_commit_phase = 0.34F;
constexpr float k_visual_catch_up_speed = 2.5F;
constexpr float k_abort_resume_seconds = 0.5F;
constexpr float k_late_join_after_hit_phase = 0.55F;
constexpr float k_terminal_pose_phase = 0.92F;
constexpr float k_max_continuous_visual_cycle_seconds = 0.95F;
constexpr float k_max_terminal_pose_seconds = 0.10F;
constexpr float k_end_phase = 0.995F;

// Each segment starts where its predecessor ends. Scrubbing and forward
// playback both read the same boundaries, including the inclusive end.
struct PhaseEnd {
  float end;
  float weight;
};

using Timeline = std::array<PhaseEnd, 6>;

constexpr Timeline k_normal{{
    {0.14F, 0.90F},
    {k_strike_commit_phase, 0.75F},
    {0.52F, 0.25F},
    {k_recover_entry_phase, 0.15F},
    {0.86F, 0.80F},
    {k_end_phase, 0.70F},
}};
constexpr Timeline k_amplified{{
    {0.10F, 0.95F},
    {0.38F, 0.80F},
    {0.58F, 0.26F},
    {0.68F, 0.16F},
    {0.90F, 0.85F},
    {k_end_phase, 0.70F},
}};
constexpr Timeline k_finisher{{
    {0.14F, 0.95F},
    {0.46F, 0.82F},
    {0.68F, 0.22F},
    {0.78F, 0.16F},
    {0.94F, 0.88F},
    {k_end_phase, 0.70F},
}};
static_assert(static_cast<std::size_t>(CombatPhase::Reposition) == k_normal.size());

auto timeline(bool amplified, bool finisher) noexcept -> const Timeline& {
  if (!amplified) {
    return k_normal;
  }
  return finisher ? k_finisher : k_amplified;
}

auto window_at(const Timeline& track, std::size_t index) noexcept -> CombatPhaseWindow {
  auto const [end, weight] = track[index];
  return {index == 0 ? 0.0F : track[index - 1].end, end, weight};
}

// Transaction phases are visual. A swing can follow through after the
// simulation has entered recovery. Round each authored span only once.
struct TransactionSegment {
  CombatTransactionPhase phase;
  double end;
};

constexpr auto k_segments = std::to_array<TransactionSegment>({
    {CombatTransactionPhase::Enter, 0.14},
    {CombatTransactionPhase::Anticipation, 0.34},
    {CombatTransactionPhase::Strike, 0.52},
    {CombatTransactionPhase::FollowThrough, 0.74},
    {CombatTransactionPhase::Recover, 0.995},
});
static_assert(static_cast<float>(k_segments[1].end) == k_strike_commit_phase);
static_assert(static_cast<float>(k_segments.back().end) == k_end_phase);

void set_playhead(auto& state, float phase) noexcept {
  state.attack_phase = std::clamp(phase, 0.0F, k_end_phase);
  double start = 0.0;
  for (auto const& segment : k_segments) {
    if (state.attack_phase <= static_cast<float>(segment.end) ||
        segment.phase == CombatTransactionPhase::Recover) {
      state.phase = segment.phase;
      float const width = static_cast<float>(segment.end - start);
      state.phase_progress = std::clamp(
          (state.attack_phase - static_cast<float>(start)) / width, 0.0F, 1.0F);
      return;
    }
    start = segment.end;
  }
}

auto swing_family(CombatAttackFamily family,
                  bool is_melee) noexcept -> CombatAttackFamily {
  return is_melee && family == CombatAttackFamily::Bow ? CombatAttackFamily::None
                                                       : family;
}

auto resume_phase_after_abort(const CombatPersistentState& state,
                              const CombatRawInputs& raw,
                              float hint) noexcept -> float {
  bool const recent = state.aborted_at >= 0.0F &&
                      raw.sample_time - state.aborted_at <= k_abort_resume_seconds;
  bool const same_target =
      state.aborted_target_id == 0U || raw.attack_target_id == state.aborted_target_id;
  bool const same_mode = state.aborted_is_melee == raw.is_melee;
  return recent && same_target && same_mode ? state.aborted_phase : hint;
}

auto wrap_phase(float phase) noexcept -> float {
  float wrapped = std::fmod(phase, 1.0F);
  if (wrapped < 0.0F) {
    wrapped += 1.0F;
  }
  return wrapped;
}

auto smooth01(float t) noexcept -> float {
  t = std::clamp(t, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

auto eased_combat_phase_progress(CombatPhase phase, float progress) noexcept -> float {
  float const t = std::clamp(progress, 0.0F, 1.0F);
  switch (phase) {
  case CombatPhase::Advance:
    return smooth01(t);
  case CombatPhase::WindUp:
    return t * t * (2.4F - 1.4F * t);
  case CombatPhase::Strike:
    return 1.0F - ((1.0F - t) * (1.0F - t));
  case CombatPhase::Impact:
    return smooth01(t);
  case CombatPhase::Recover:
  case CombatPhase::Reposition:
    return t * t * (3.0F - 2.0F * t);
  case CombatPhase::Idle:
    break;
  }
  return t;
}

auto attack_lane(const CombatLaneProfile& requested,
                 SoldierCombatLane fallback,
                 const CombatRawInputs& raw) noexcept -> CombatLaneProfile {
  if (!lane_blocks_attack_request(requested.lane)) {
    return requested;
  }
  if (!lane_uses_attack_pose(fallback)) {
    fallback = default_attack_lane_for_request(
        requested.lane, raw.is_mounted, raw.attack_family);
  }
  return profile_with_lane(requested, fallback);
}

auto raw_attack_phase_hint(const CombatRawInputs& raw,
                           const CombatLaneProfile& lane) noexcept -> float {
  if (!raw.attack_requested) {
    return 0.0F;
  }

  if (raw.has_authored_action_phase) {
    return std::clamp(raw.authored_action_phase, 0.0F, k_end_phase);
  }

  if (raw.combat_phase != CombatPhase::Idle) {
    auto const window = attack_phase_window(
        raw.combat_phase, raw.amplified_attack, raw.finisher_attack);
    float const progress =
        eased_combat_phase_progress(raw.combat_phase, raw.combat_phase_progress);
    float const authored_phase = window.start + (window.end - window.start) * progress;

    constexpr float k_visual_cadence_scale = 0.65F;
    return std::clamp(
        authored_phase + lane.phase_bias * k_visual_cadence_scale, 0.0F, k_end_phase);
  }

  float const attack_offset = raw.has_attack_offset ? raw.attack_offset : 0.0F;
  return wrap_phase(raw.sample_time + attack_offset + lane.phase_bias);
}

auto attack_cycle_entry_phase(const CombatLaneProfile& lane) noexcept -> float {
  return std::clamp(0.045F + lane.phase_bias * 0.30F, 0.0F, 0.13F);
}

auto interrupt_reason_for_exit_policy(CombatExitPolicy policy) noexcept
    -> CombatInterruptReason {
  switch (policy) {
  case CombatExitPolicy::NormalComplete:
    return CombatInterruptReason::NormalComplete;
  case CombatExitPolicy::TargetDied:
    return CombatInterruptReason::TargetDied;
  case CombatExitPolicy::ChaseResumes:
    return CombatInterruptReason::ChaseResumes;
  case CombatExitPolicy::Retarget:
    return CombatInterruptReason::Retarget;
  case CombatExitPolicy::None:
    break;
  }
  return CombatInterruptReason::None;
}

auto begin_transaction(const CombatRawInputs& raw,
                       const CombatLaneProfile& lane,
                       const CombatTimingConfig& config,
                       std::uint32_t transaction_id,
                       float phase) noexcept -> CombatPersistentState {
  CombatPersistentState state{};
  state.active = true;
  state.is_melee = raw.is_melee;
  state.is_mounted = raw.is_mounted;
  state.is_casting = raw.is_casting;
  state.finisher_attack = raw.finisher_attack;
  state.amplified_attack = raw.amplified_attack;
  state.locked_lane = lane.lane;
  set_playhead(state, phase);
  state.last_sample_time = raw.sample_time;
  state.phase_start_time = raw.sample_time;
  state.transaction_start_time = raw.sample_time;
  state.minimum_hold_until = raw.sample_time + config.minimum_hold_duration;
  state.attack_emphasis =
      lane.emphasis_scale *
      (raw.finisher_attack ? 1.30F : (raw.amplified_attack ? 1.12F : 1.0F));
  state.locked_variant = next_attack_variant_for_lane(raw.attack_variant,
                                                      raw.attack_family,
                                                      lane.lane,
                                                      lane.local_enemy_pressure,
                                                      lane.variant_bias,
                                                      lane.lane_seed,
                                                      transaction_id);
  state.transaction_id = transaction_id;
  state.source_target_id = raw.attack_target_id;
  state.locked_family = raw.attack_family;
  return state;
}

auto start_requested_attack(const CombatPersistentState& idle,
                            const CombatRawInputs& raw,
                            const CombatLaneProfile& lane,
                            const CombatTimingConfig& config,
                            const CombatPersistentState& previous) noexcept
    -> CombatPersistentState {
  auto const startup = attack_lane(lane, previous.locked_lane, raw);
  float const hint = raw_attack_phase_hint(raw, startup);
  if (idle.interruption_reason == CombatInterruptReason::HitReaction &&
      hint >= k_late_join_after_hit_phase) {
    return idle;
  }
  return begin_transaction(raw,
                           startup,
                           config,
                           previous.transaction_id + 1U,
                           resume_phase_after_abort(idle, raw, hint));
}

void queue_followup_attack(CombatPersistentState& state,
                           const CombatRawInputs& raw,
                           const CombatLaneProfile& lane) noexcept {
  // A queued swing may reuse a locked lane even without a new lane request.
  auto const queued = lane.lane == SoldierCombatLane::None
                          ? state.locked_lane
                          : attack_lane(lane, state.locked_lane, raw).lane;
  if (lane_uses_attack_pose(queued)) {
    state.queued_next = {true, raw.attack_target_id, raw.attack_family, queued};
  }
}

auto queued_followup_valid(const CombatQueuedAttack& queued,
                           const CombatRawInputs& raw) noexcept -> bool {
  if (!queued.pending || !raw.attack_requested) {
    return false;
  }

  bool const family_matches = queued.family == CombatAttackFamily::None ||
                              raw.attack_family == CombatAttackFamily::None ||
                              queued.family == raw.attack_family;
  if (!family_matches) {
    return false;
  }

  if (queued.target_id == 0U) {
    return true;
  }

  return raw.attack_target_id == queued.target_id && raw.attack_target_alive;
}

auto build_resolved_state(const CombatPersistentState& state,
                          const CombatRawInputs& raw,
                          const CombatLaneProfile& lane) noexcept
    -> CombatResolvedState {
  CombatResolvedState resolved{};
  resolved.interruption_reason = state.interruption_reason;
  resolved.transaction_id = state.transaction_id;
  if (state.active) {
    resolved.authoritative = true;
    resolved.active = lane_uses_attack_pose(state.locked_lane);
    resolved.prioritize_action_over_locomotion =
        resolved.active && state.phase != CombatTransactionPhase::ExitBlend;
    resolved.is_melee = state.is_melee;
    resolved.is_mounted = state.is_mounted;
    resolved.is_casting = state.is_casting;
    resolved.finisher_attack = state.finisher_attack;
    resolved.amplified_attack = state.amplified_attack;
    resolved.phase = state.phase;
    resolved.exit_policy = state.exit_policy;
    resolved.lane = state.locked_lane;
    resolved.attack_phase = state.attack_phase;
    resolved.phase_progress = state.phase_progress;
    resolved.exit_blend_progress = state.exit_blend_progress;
    resolved.attack_emphasis = state.attack_emphasis;
    resolved.attack_variant = state.locked_variant;
    resolved.source_target_id = state.source_target_id;
    resolved.attack_family = state.locked_family;
  } else {
    resolved.authoritative =
        raw.attack_requested || raw.is_hit_reacting || raw.is_dying || raw.is_dead;
    resolved.is_melee = raw.is_melee;
    resolved.is_mounted = raw.is_mounted;
    resolved.is_casting = raw.is_casting;
    resolved.finisher_attack = raw.finisher_attack;
    resolved.amplified_attack = raw.amplified_attack;
    resolved.lane = lane.lane;
    resolved.attack_emphasis = lane.emphasis_scale;
    resolved.attack_variant = raw.attack_variant;
    resolved.source_target_id = raw.attack_target_id;
    resolved.attack_family = raw.attack_family;
  }

  if (raw.has_authored_action_phase) {
    resolved.authoritative = true;
    resolved.active = true;
    resolved.prioritize_action_over_locomotion = true;
    set_playhead(resolved, raw.authored_action_phase);
    resolved.exit_blend_progress = 0.0F;
    resolved.is_melee = raw.is_melee;
    resolved.attack_family = raw.attack_family;
    resolved.finisher_attack = raw.finisher_attack;
    resolved.attack_variant = raw.attack_variant;
  }
  return resolved;
}

auto viable_attack(const CombatRawInputs& raw) noexcept -> bool {
  return raw.attack_requested && !raw.is_healing && !raw.is_constructing &&
         (raw.attack_target_id == 0U || raw.attack_target_alive);
}

auto target_died(const CombatPersistentState& state,
                 const CombatRawInputs& raw) noexcept -> bool {
  return state.source_target_id != 0U && !raw.attack_target_alive &&
         (raw.attack_target_id == 0U || raw.attack_target_id == state.source_target_id);
}

auto retarget_required(CombatPersistentState& state,
                       const CombatRawInputs& raw) noexcept -> bool {
  bool const viable = viable_attack(raw);
  if (viable && state.is_melee != raw.is_melee) {
    return true;
  }

  // A change during wind-up can reuse this transaction. Retarget before
  // comparing families, so even a queued weapon change sees the new target.
  if (state.source_target_id != 0U && raw.attack_target_id != 0U &&
      state.source_target_id != raw.attack_target_id) {
    if (!viable || state.strike_committed ||
        state.exit_policy != CombatExitPolicy::None ||
        state.attack_phase >= k_strike_commit_phase) {
      return true;
    }
    state.source_target_id = raw.attack_target_id;
  }

  auto const locked = swing_family(state.locked_family, state.is_melee);
  auto const requested = swing_family(raw.attack_family, raw.is_melee);
  return locked != CombatAttackFamily::None && requested != CombatAttackFamily::None &&
         locked != requested;
}

auto active_phase_hint(const CombatPersistentState& state,
                       const CombatRawInputs& raw,
                       const CombatLaneProfile& lane) noexcept -> float {
  if (!state.presentation_driven_followup) {
    return raw_attack_phase_hint(raw, lane);
  }
  float const elapsed = raw.sample_time - state.transaction_start_time;
  return std::clamp(attack_cycle_entry_phase(lane) +
                        elapsed / k_max_continuous_visual_cycle_seconds,
                    0.0F,
                    k_end_phase);
}

auto cycle_expired(const CombatPersistentState& state,
                   const CombatTimingConfig& config,
                   float sample_time,
                   float hint) noexcept -> bool {
  if (state.phase == CombatTransactionPhase::ExitBlend ||
      state.attack_phase < k_terminal_pose_phase) {
    return false;
  }
  float const elapsed = sample_time - state.transaction_start_time;
  return hint + config.new_transaction_reset_threshold < state.attack_phase ||
         elapsed >= k_max_continuous_visual_cycle_seconds ||
         (state.terminal_pose_start_time >= 0.0F &&
          sample_time - state.terminal_pose_start_time >= k_max_terminal_pose_seconds);
}

void advance_swing(CombatPersistentState& state, float hint, float dt) noexcept {
  float const catch_up = k_visual_catch_up_speed * dt /
                         k_max_continuous_visual_cycle_seconds;
  float const wanted = std::max(state.attack_phase, hint);
  set_playhead(state, std::min(wanted, state.attack_phase + catch_up));
  if (state.attack_phase < k_terminal_pose_phase) {
    state.terminal_pose_start_time = -1.0F;
  } else if (state.terminal_pose_start_time < 0.0F) {
    state.terminal_pose_start_time = state.last_sample_time;
  }
  state.exit_blend_progress = 0.0F;
}

auto exit_policy(const CombatPersistentState& state,
                 const CombatRawInputs& raw,
                 bool retarget) noexcept -> CombatExitPolicy {
  if (retarget) {
    return CombatExitPolicy::Retarget;
  }
  if (target_died(state, raw)) {
    return CombatExitPolicy::TargetDied;
  }
  if (!viable_attack(raw) && raw.locomotion != MovementState::Idle) {
    return CombatExitPolicy::ChaseResumes;
  }
  return CombatExitPolicy::NormalComplete;
}

void recover_swing(CombatPersistentState& state, float duration, float dt) noexcept {
  float const phase_step = (dt / std::max(0.05F, duration)) * 0.40F;
  float const catch_up = std::max(0.0F, k_recover_entry_phase - state.attack_phase) *
                         std::min(1.0F, dt / k_recover_catch_up_seconds);
  state.attack_phase = std::clamp(state.attack_phase + std::max(phase_step, catch_up),
                                  state.attack_phase,
                                  k_end_phase);
  if (state.attack_phase >= k_end_phase) {
    state.phase = CombatTransactionPhase::ExitBlend;
    state.phase_progress = 0.0F;
    state.exit_blend_progress = 0.0F;
    return;
  }
  state.phase = CombatTransactionPhase::Recover;
  state.phase_progress =
      std::clamp((state.attack_phase - k_recover_entry_phase) / 0.395F, 0.0F, 1.0F);
}

// Recovery and blending occupy separate frames. Return true only after the
// final blend frame has been sampled, even when dt spans both stages.
auto advance_exit(CombatPersistentState& state,
                  const CombatTimingConfig& config,
                  float recover_scale,
                  float dt) noexcept -> bool {
  if (!state.strike_committed && state.exit_policy != CombatExitPolicy::TargetDied &&
      state.attack_phase < k_strike_commit_phase &&
      state.phase != CombatTransactionPhase::Recover) {
    state.phase = CombatTransactionPhase::ExitBlend;
    state.aborting = true;
  }
  if (state.attack_phase < k_end_phase &&
      state.phase != CombatTransactionPhase::ExitBlend) {
    recover_swing(state, config.recover_duration * recover_scale, dt);
    return false;
  }

  state.phase = CombatTransactionPhase::ExitBlend;
  state.exit_blend_progress =
      std::clamp(state.exit_blend_progress +
                     (dt / std::max(0.05F, config.exit_blend_duration)),
                 0.0F,
                 1.0F);
  state.phase_progress = state.exit_blend_progress;
  return state.exit_blend_progress >= 0.999F;
}

auto after_exit(const CombatPersistentState& finished,
                const CombatRawInputs& raw,
                const CombatLaneProfile& lane,
                const CombatTimingConfig& config) noexcept -> CombatPersistentState {
  if (queued_followup_valid(finished.queued_next, raw)) {
    auto const queued = profile_with_lane(lane, finished.queued_next.lane);
    auto next = begin_transaction(raw,
                                  queued,
                                  config,
                                  finished.transaction_id + 1U,
                                  attack_cycle_entry_phase(queued));
    next.presentation_driven_followup = true;
    return next;
  }

  CombatPersistentState idle{};
  idle.transaction_id = finished.transaction_id;
  idle.interruption_reason = interrupt_reason_for_exit_policy(finished.exit_policy);
  idle.locked_lane = finished.locked_lane;
  if (finished.aborting) {
    idle.aborted_phase = finished.attack_phase;
    idle.aborted_at = raw.sample_time;
    idle.aborted_target_id = finished.source_target_id;
    idle.aborted_is_melee = finished.is_melee;
  }
  if (viable_attack(raw) && !target_died(finished, raw)) {
    return start_requested_attack(idle, raw, lane, config, finished);
  }
  return idle;
}

auto advance_transaction(CombatPersistentState& state,
                         const CombatRawInputs& raw,
                         const CombatLaneProfile& lane,
                         const CombatTimingConfig& config) noexcept -> bool {
  if (raw.has_authored_action_phase) {
    // The fallback clock must stop as soon as the timeline is available.
    state.presentation_driven_followup = false;
    set_playhead(state, raw.authored_action_phase);
  }

  auto const active_lane = profile_with_lane(lane, state.locked_lane);
  float const hint = active_phase_hint(state, raw, active_lane);
  float const dt = std::max(0.0F, raw.sample_time - state.last_sample_time);
  bool const retarget = retarget_required(state, raw);
  bool const followup = retarget || cycle_expired(state, config, raw.sample_time, hint);
  bool const viable = viable_attack(raw);
  bool const continuing = viable && !followup;
  if (viable && followup) {
    queue_followup_attack(state, raw, lane);
  }

  state.last_sample_time = raw.sample_time;
  if (raw.combat_phase == CombatPhase::Strike ||
      raw.combat_phase == CombatPhase::Impact ||
      raw.combat_phase == CombatPhase::Recover ||
      state.attack_phase >= k_strike_commit_phase) {
    state.strike_committed = true;
  }

  bool const resuming = continuing && state.exit_policy != CombatExitPolicy::None &&
                        state.phase == CombatTransactionPhase::ExitBlend &&
                        !state.strike_committed &&
                        state.attack_phase < k_strike_commit_phase;
  if (resuming) {
    state.exit_policy = CombatExitPolicy::None;
    state.aborting = false;
  }
  if (continuing && (resuming || !state.queued_next.pending) &&
      state.exit_policy == CombatExitPolicy::None) {
    advance_swing(state, hint, dt);
    return false;
  }

  if (state.exit_policy == CombatExitPolicy::None &&
      raw.sample_time >= state.minimum_hold_until) {
    state.exit_policy = exit_policy(state, raw, retarget);
  }
  return advance_exit(state, config, active_lane.recover_scale, dt);
}

} // namespace

auto default_combat_timing_config() noexcept -> const CombatTimingConfig& {
  static const CombatTimingConfig config{};
  return config;
}

auto attack_phase_window(CombatPhase phase,
                         bool amplified_attack,
                         bool finisher_attack) noexcept -> CombatPhaseWindow {
  auto const& track = timeline(amplified_attack, finisher_attack);
  auto const id = static_cast<std::size_t>(phase);
  if (id == 0 || id > track.size()) {
    return {};
  }
  return window_at(track, id - 1);
}

auto scrubbed_combat_phase_from_attack_phase(float attack_phase,
                                             bool amplified_attack,
                                             bool finisher_attack) noexcept
    -> ScrubbedCombatPhase {
  auto const& track = timeline(amplified_attack, finisher_attack);
  float const t = std::clamp(attack_phase, 0.0F, k_end_phase);
  for (std::size_t i = 0; i < track.size(); ++i) {
    auto const window = window_at(track, i);
    if (t <= window.end || i + 1 == track.size()) {
      float const progress = (t - window.start) / (window.end - window.start);
      return {static_cast<CombatPhase>(i + 1), std::clamp(progress, 0.0F, 1.0F)};
    }
  }
  return {};
}

auto resolve_combat_transaction_state(const CombatPersistentState& previous,
                                      const CombatRawInputs& raw,
                                      const CombatLaneProfile& lane,
                                      const CombatTimingConfig& config) noexcept
    -> CombatStateResolution {
  if (raw.is_dying || raw.is_dead || raw.is_hit_reacting) {
    CombatPersistentState interrupted{};
    interrupted.interruption_reason = raw.is_dying || raw.is_dead
                                          ? CombatInterruptReason::Death
                                          : CombatInterruptReason::HitReaction;
    return {interrupted, build_resolved_state(interrupted, raw, lane)};
  }

  CombatPersistentState next = previous;
  if (raw.sample_time < previous.last_sample_time) {
    next = {};
    next.interruption_reason = CombatInterruptReason::Invalidated;
  }
  bool const viable = viable_attack(raw);
  if (!viable) {
    next.queued_next = {};
  }

  if (!next.active && viable) {
    next = start_requested_attack(next, raw, lane, config, previous);
  } else if (next.active && advance_transaction(next, raw, lane, config)) {
    // Present the last frame of the outgoing swing while persisting the
    // successor for the next sample. They may have different targets.
    return {after_exit(next, raw, lane, config), build_resolved_state(next, raw, lane)};
  }
  return {next, build_resolved_state(next, raw, lane)};
}

} // namespace Animation
