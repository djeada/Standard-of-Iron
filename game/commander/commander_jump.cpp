#include <algorithm>
#include <cmath>

#include "game/commander/commander_runtime.h"
#include "game/commander/commander_traversal.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/rigid_bodies.h"

namespace Game::Commander {
namespace {

namespace Ground = Game::Systems::LedGround;

auto hands_free(const CommanderInputSnapshot& tick) -> bool {
  return !tick.guard_held && !tick.primary_pressed && !tick.primary_held &&
         !tick.heavy_pressed && !tick.shield_bash_pressed &&
         !tick.vanguard_rush_pressed && !tick.second_wind_pressed &&
         !tick.special_pressed;
}

// Only plan a leap at an actual drop. Sample the same flight and contacts as
// the motor, leaving room for both feet on the far side. Steering stays live.
auto has_gap_landing(Engine::Core::World& world,
                     const CommanderHandles& body,
                     const QVector3D& velocity,
                     float launch) -> bool {
  constexpr float k_probe = 0.32F;
  constexpr float k_min_drop = 0.60F;
  constexpr float k_max_drop = 0.90F;
  constexpr float k_horizon = 1.5F;
  constexpr float radius = Ground::k_body_radius;
  auto const& p = body.transform.position;
  QVector3D const from(p.x, feet_height(body.commander_data, body.transform), p.z);
  auto const step = velocity.normalized() * k_probe;
  auto const edge = from + step;
  auto const ahead = Ground::contact(edge.x(), edge.z(), radius, from.y());
  if (ahead.depth > 0.0F || ahead.support > from.y() - k_min_drop) {
    return false;
  }

  auto const bodies = Game::Systems::solid_bodies_near(
      &world, from, from + velocity * k_horizon, radius);
  Engine::Core::CommanderComponent arc;
  begin_flight(arc, launch);
  auto prev = from;
  float low = from.y();
  constexpr float dt = 1.0F / 45.0F;
  for (float t = dt; t <= k_horizon; t += dt) {
    auto at = from + velocity * t;
    auto const floor =
        Ground::ledge_height(at.x(), at.z(), radius, prev.y(), Ground::k_step_height);
    if (!floor || Game::Systems::GateService::blocks_line(prev, at)) {
      return false;
    }
    low = std::min(low, *floor);
    at.setY(*floor + advance_flight(arc, prev.y() - *floor, dt));
    if (Game::Systems::rigid_body_clear_fraction(bodies, prev, at, radius) < 1.0F) {
      return false;
    }
    if (!arc.jump_active) {
      auto const beyond = at + step;
      auto const landing = Ground::ledge_height(
          beyond.x(), beyond.z(), radius, at.y(), Ground::k_step_height);
      return at.y() >= from.y() - k_max_drop && at.y() - low >= k_min_drop && landing &&
             std::abs(*landing - at.y()) <= Ground::k_step_height &&
             !Ground::slope_at(at.x(), at.z()).too_steep;
    }
    prev = at;
  }
  return false;
}

} // namespace

auto CommanderRuntime::advance_jump_stage(Engine::Core::World& world,
                                          const CommanderHandles& body,
                                          const TickFacts& facts,
                                          const MoveBasis& basis,
                                          bool slipping) -> bool {
  auto const& tick = m_input_port.tick();
  auto& move = m_locomotion;
  auto const* data = body.commander_data;
  bool const in_air = CommanderLocomotion::airborne(body);
  if (!tick.jump_held || tick.jump_pressed) {
    move.m_wait_for_jump_release = false;
  }
  bool const held = tick.jump_held && !move.m_wait_for_jump_release;
  bool const buffered = tick.jump_pressed && move.m_edge_grace <= 0.0F &&
                        (facts.recovering_soon() ||
                         move.frees_within(body, k_commander_movement_buffer_seconds));
  bool const pressed = tick.jump_pressed && !buffered;
  bool const reaching = in_air && data->airborne_velocity > 0.0F;
  bool const free = hands_free(tick) && !tick.dodge_pressed &&
                    !facts.attack_animation_active && !facts.drawing_bow &&
                    !facts.staggered() && !move.jump_followup_pending() &&
                    move.dodge_state() == DodgeState::None;
  bool const exploring = data && data->fpv_controlled && !buffered &&
                         (pressed || held || reaching) && !basis.move.isNull() && free;
  std::optional<Traversal::Climb> hold;
  bool leap = false;
  if (exploring) {
    auto const& velocity = move.m_planar_velocity;
    float const along = QVector3D::dotProduct(velocity, basis.move.normalized());
    bool const running = move.running_start(body) && along > 0.85F * velocity.length();
    // A held jump keeps the hands out just past the apex. A long fall
    // can't turn into a catch without a fresh press.
    if (pressed || !in_air || data->airborne_velocity >= -k_commander_jump_speed_mps) {
      hold = Traversal::find_hold(
          world, body, basis.move, running && (!in_air || reaching));
    }
    if (!pressed && !in_air && !hold && !slipping && along > 1.8F &&
        along > 0.96F * velocity.length() && !CommanderMotor::is_on_wall(body.entity) &&
        !world.has<Engine::Core::RaftRiderComponent>(body.entity.get_id())) {
      leap = has_gap_landing(world, body, velocity, move.takeoff_speed(body));
    }
  }
  auto const jump = move.advance_jump(
      body,
      {.jump_pressed = pressed,
       .primary_held = tick.primary_held,
       .guard_held = tick.guard_held,
       .ability_requested = tick.shield_bash_pressed || tick.vanguard_rush_pressed ||
                            tick.second_wind_pressed,
       .staggered = facts.staggered(),
       .slipping = slipping,
       .gap_ahead = leap,
       .hold = hold ? &*hold : nullptr});
  m_input_port.record_jump(jump.edge);
  if (jump.edge == EdgeOutcome::Exhausted) {
    m_abilities.refuse("commander.jump", body.unit.owner_id);
  }
  if (buffered) {
    m_input_port.carry_jump_edge();
  } else {
    m_input_port.clear_jump_edge();
  }
  return jump.active;
}

void CommanderRuntime::advance_climb(const CommanderHandles& body,
                                     Traversal::Climb& hold,
                                     const TickFacts& facts,
                                     const QVector3D& direction,
                                     MotionOutcome& motion,
                                     float dt) {
  auto& tick = m_input_port.tick();
  auto& move = m_locomotion;
  auto& report = motion.report;
  report.source = CommanderDisplacementSource::Climb;
  report.move = hold.to - hold.from;
  report.move.setY(0.0F);
  float const toward =
      QVector3D::dotProduct(direction.normalized(), report.move.normalized());
  bool const release = tick.dodge_pressed || facts.staggered();
  if (tick.dodge_pressed) {
    m_input_port.record_dodge(EdgeOutcome::Consumed);
    m_input_port.clear_dodge_edge();
  }
  bool const spring = tick.jump_pressed && !release && hands_free(tick) &&
                      hold.can_push_off() && toward < -0.35F;
  bool const queue =
      !release && !spring && tick.jump_pressed &&
      Traversal::remaining_seconds(hold) <= k_commander_movement_buffer_seconds;
  if (hold.is_vault() && (release || toward < 0.5F)) {
    move.m_planar_velocity = {};
  }
  m_abilities.reset();
  if (spring) {
    auto const edge = move.push_off(body, direction);
    m_input_port.record_jump(edge);
    m_input_port.clear_jump_edge();
    if (edge == EdgeOutcome::Consumed) {
      report.source = CommanderDisplacementSource::Airborne;
      report.move = direction;
      motion.jump_active = true;
      move.commit_motion(report, 0, 0, dt);
      m_input_port.discard_edges(tick);
      return;
    }
    m_abilities.refuse("commander.jump", body.unit.owner_id);
  }
  m_input_port.discard_edges(tick, queue);
  if (release) {
    move.m_wait_for_jump_release = tick.jump_held;
  }
  Traversal::advance(body, hold, release, dt);
  motion.jump_active = CommanderLocomotion::airborne(body);
  move.commit_motion(report, 0, 0, dt);
}

} // namespace Game::Commander
