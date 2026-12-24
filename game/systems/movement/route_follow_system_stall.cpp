#include "route_follow_system_stall.h"

#include <algorithm>

#include "movement_orders_assignment.h"
#include "movement_orders_targets.h"
#include "order_service.h"
#include "route_follow_system_progress.h"
#include "util/planar_vector.h"

namespace Game::Systems::ObjectiveStall {

namespace {

using Engine::Core::MovementRecoveryRung;

// The share of its pace that counts as getting on.
constexpr float k_least_share_of_pace = 0.20F;
constexpr float k_replan_seconds = 1.5F;
constexpr float k_sidestep_seconds = 4.0F;
constexpr float k_abandon_seconds = 12.0F;
constexpr std::uint32_t k_blocked_step_budget = 12U;
// Further than a new plan or a step aside takes it from the place where it got stuck.
constexpr float k_left_behind_metres = 2.5F;
// One that needed help this often on one order is going round in circles.
constexpr std::uint32_t k_most_attempts = 24U;
constexpr float k_objective_change_metres = 1.5F;
constexpr float k_same_goal_metres = 6.0F;

[[nodiscard]] auto
rung_for(const Engine::Core::MovementProgressFacts& progress) -> MovementRecoveryRung {
  using Rung = MovementRecoveryRung;
  auto const& stall = progress.stall;
  float const seconds = progress.stalled_seconds;
  // A run of completely rejected steps is stronger evidence than slow
  // progress. Spend one rung per failed route, never one per tick.
  bool const exhausted = progress.blocked_steps >= k_blocked_step_budget;
  if (seconds >= k_abandon_seconds || (exhausted && stall.rung == Rung::Sidestep)) {
    return Rung::Abandoned;
  }
  if (seconds >= k_sidestep_seconds || (exhausted && stall.rung == Rung::Replan)) {
    return Rung::Sidestep;
  }
  return seconds >= k_replan_seconds || exhausted ? Rung::Replan : Rung::None;
}

} // namespace

void forget(Engine::Core::MovementProgressFacts& progress) {
  progress.stalled_seconds = 0.0F;
  progress.blocked_steps = 0;
  if (!progress.stall.abandoned()) {
    progress.stall.rung = MovementRecoveryRung::None;
  }
}

void abandon(Engine::Core::Entity& entity,
             Engine::Core::MovementComponent& movement,
             Engine::Core::MovementFactsComponent& facts,
             const QVector3D& objective) {
  movement.stop();
  OrderService::finish_walk(&entity);

  auto& progress = facts.progress;
  progress.enter(Engine::Core::MovementOrderState::Unreachable);
  progress.stalled_seconds = 0.0F;
  progress.blocked_steps = 0;
  progress.holding_seconds = 0.0F;
  progress.remaining_arclength = 0.0F;

  auto& stall = progress.stall;
  stall.abandon_count += stall.abandoned() ? 0U : 1U;
  stall.rung = MovementRecoveryRung::Abandoned;
  stall.objective_x = objective.x();
  stall.objective_z = objective.z();
}

namespace {

void note_objective(Engine::Core::MovementProgressFacts& progress,
                    const Engine::Core::MovementComponent& movement,
                    const QVector3D& objective) {
  auto& stall = progress.stall;
  bool const new_order = progress.tracked_order != movement.get_order_sequence();
  float const moved = Game::Systems::planar_length(objective.x() - stall.objective_x,
                                                   objective.z() - stall.objective_z);
  bool const objective_moved =
      !stall.objective_valid || moved > k_objective_change_metres;
  if (!new_order && !objective_moved) {
    return;
  }

  // An escort's post can be re-issued a metre away every few seconds.
  // Keep the time already spent pinned, up to (but never past) a sidestep.
  bool const same_place = stall.objective_valid && moved <= k_same_goal_metres;
  progress.stalled_seconds =
      same_place ? std::min(progress.stalled_seconds,
                            0.5F * (k_sidestep_seconds + k_abandon_seconds))
                 : 0.0F;
  progress.blocked_steps = 0;
  stall.rung = MovementRecoveryRung::None;
  stall.recovery_attempts = 0;
  if (objective_moved) {
    stall = {.objective_valid = true,
             .objective_x = objective.x(),
             .objective_z = objective.z()};
  }
  if (!new_order) {
    return;
  }
  progress.tracked_order = movement.get_order_sequence();
  progress.enter(Engine::Core::MovementOrderState::Following);
  progress.order_seconds = 0.0F;
  progress.route_advance = 0.0F;
  progress.repath_reason = Engine::Core::MovementRepathReason::None;
  progress.repath_count = 0;
  progress.arrived_short = false;
  progress.short_route_replans = 0;
  progress.holding_seconds = 0.0F;
}

auto apply_rung(FollowFrame& frame,
                Engine::Core::MovementRecoveryRung wanted,
                const QVector3D& objective,
                const QVector3D& here) -> bool {
  using Engine::Core::MovementOrderState;
  using Engine::Core::MovementRecoveryRung;
  using Engine::Core::MovementRepathReason;
  auto& facts = frame.facts;

  if (wanted == MovementRecoveryRung::Abandoned) {
    abandon(frame.entity, frame.movement, facts, objective);
    return true;
  }

  if (wanted == MovementRecoveryRung::Replan &&
      facts.progress.blocked_steps >= k_blocked_step_budget &&
      MovementSystem::Assignment::skip_blocked_corner(here, frame.movement)) {
    RouteProgress::record_repath(facts.progress, MovementRepathReason::Blocked);
    return false;
  }
  if (wanted == MovementRecoveryRung::Sidestep &&
      MovementSystem::Assignment::step_aside(
          frame.world, frame.entity, here, objective)) {
    facts.progress.blocked_steps = 0;
    facts.progress.enter(MovementOrderState::Recovering);
    facts.progress.repath_reason = MovementRepathReason::RecoveryEscalation;
    return false;
  }

  RouteProgress::repath_to(frame, objective, MovementRepathReason::Blocked);
  return false;
}

} // namespace

auto track(FollowFrame& frame, float max_speed) -> bool {
  auto& movement = frame.movement;
  auto& progress = frame.facts.progress;
  auto& stall = progress.stall;

  if (!movement.get_has_target()) {
    stall.objective_valid = false;
    forget(progress);
    return false;
  }

  QVector3D const objective = level(movement.get_destination());
  QVector3D const here(frame.transform.position.x, 0.0F, frame.transform.position.z);
  note_objective(progress, movement, objective);

  bool const getting_on =
      progress.route_advance >= max_speed * frame.delta_time * k_least_share_of_pace;
  progress.stalled_seconds =
      getting_on ? 0.0F : progress.stalled_seconds + frame.delta_time;

  bool const left_behind =
      Game::Systems::planar_length(here.x() - stall.stuck_x, here.z() - stall.stuck_z) >
      k_left_behind_metres;
  if (left_behind) {
    stall.rung = MovementRecoveryRung::None;
  }

  auto wanted = rung_for(progress);
  if (wanted <= stall.rung) {
    return false;
  }
  if (stall.recovery_attempts >= k_most_attempts) {
    wanted = MovementRecoveryRung::Abandoned;
  }
  if (progress.holding_at_obstruction() && wanted != MovementRecoveryRung::Abandoned) {
    return false;
  }

  if (stall.rung == MovementRecoveryRung::None) {
    stall.stuck_x = here.x();
    stall.stuck_z = here.z();
  }
  stall.rung = wanted;
  stall.recovery_attempts += wanted != MovementRecoveryRung::Abandoned;
  return apply_rung(frame, wanted, objective, here);
}

} // namespace Game::Systems::ObjectiveStall
