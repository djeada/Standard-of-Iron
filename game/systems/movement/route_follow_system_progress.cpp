#include "route_follow_system_progress.h"

#include "movement_orders_assignment.h"
#include "order_service.h"

namespace Game::Systems::RouteProgress {

namespace {

constexpr float k_launch_grace_seconds = 0.60F;
constexpr float k_block_declare_seconds = 0.35F;
constexpr float k_repath_settle_seconds = 0.60F;

} // namespace

void record_repath(Engine::Core::MovementProgressFacts& progress,
                   Engine::Core::MovementRepathReason reason) {
  progress.blocked_steps = 0;
  ++progress.repath_count;
  progress.repath_reason = reason;
  progress.enter(Engine::Core::MovementOrderState::Repathing);
}

void repath_to(FollowFrame& frame,
               const QVector3D& goal,
               Engine::Core::MovementRepathReason reason) {
  MovementSystem::Assignment::send(frame.world, frame.entity, goal);
  record_repath(frame.facts.progress, reason);
}

void settle_arrival(Engine::Core::Entity& entity,
                    Engine::Core::MovementComponent& movement,
                    Engine::Core::MovementFactsComponent& facts,
                    bool short_of_the_order) {
  movement.stop();
  OrderService::finish_walk(&entity);
  auto& progress = facts.progress;
  progress.enter(Engine::Core::MovementOrderState::Arrived);
  progress.arrived_short = short_of_the_order;
  progress.stalled_seconds = 0.0F;
  progress.remaining_arclength = 0.0F;
}

namespace {

auto state_after(const Engine::Core::MovementProgressFacts& progress)
    -> Engine::Core::MovementOrderState {
  using Engine::Core::MovementOrderState;
  if (progress.stalled_seconds == 0.0F) {
    return MovementOrderState::Following;
  }
  bool blocked = false;
  switch (progress.state) {
  case MovementOrderState::LocallyBlocked:
    return progress.state;
  case MovementOrderState::Repathing:
  case MovementOrderState::Recovering:
    blocked = progress.state_seconds > k_repath_settle_seconds;
    return blocked ? MovementOrderState::LocallyBlocked : progress.state;
  default:
    blocked = progress.order_seconds > k_launch_grace_seconds &&
              progress.stalled_seconds > k_block_declare_seconds;
    return blocked ? MovementOrderState::LocallyBlocked : MovementOrderState::Following;
  }
}

} // namespace

void note_road(Engine::Core::MovementProgressFacts& progress,
               const Engine::Core::Route& route) {
  if (route.remaining() == progress.remaining_arclength) {
    return;
  }
  progress.remaining_arclength = route.remaining();
  progress.blocked_steps = 0;
  progress.holding_seconds = 0.0F;
}

void note_progress(Engine::Core::MovementProgressFacts& progress,
                   float remaining,
                   float delta_time) {
  progress.route_advance = progress.remaining_arclength - remaining;
  progress.remaining_arclength = remaining;
  progress.order_seconds += delta_time;
  progress.state_seconds += delta_time;
  progress.enter(state_after(progress));
}

} // namespace Game::Systems::RouteProgress
