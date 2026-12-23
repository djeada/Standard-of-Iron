#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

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

constexpr float k_probe = 0.32F;
constexpr float k_min_drop = 0.60F;
constexpr float k_max_drop = 2.0F;
constexpr float k_horizon = 1.5F;

struct Landing {
  float height{0.0F};
  // The lowest ground passed over on the way.
  float lowest{0.0F};
};

// Where a flight comes down with room for both feet, or nothing. It samples the same
// arc and contacts as the motor.
auto landing_of(const std::vector<Game::Systems::RigidBodyBox>& bodies,
                const QVector3D& from,
                const QVector3D& velocity,
                Engine::Core::CommanderComponent arc) -> std::optional<Landing> {
  constexpr float radius = Ground::k_body_radius;
  constexpr float dt = 1.0F / 45.0F;
  auto const step = velocity.normalized() * k_probe;
  auto prev = from;
  float low = from.y();
  for (float t = dt; t <= k_horizon; t += dt) {
    auto at = from + velocity * t;
    auto const floor =
        Ground::ledge_height(at.x(), at.z(), radius, prev.y(), Ground::k_step_height);
    if (!floor || Game::Systems::GateService::blocks_line(prev, at)) {
      return std::nullopt;
    }
    low = std::min(low, *floor);
    at.setY(*floor + advance_flight(arc, prev.y() - *floor, dt));
    if (Game::Systems::rigid_body_clear_fraction(bodies, prev, at, radius) < 1.0F) {
      return std::nullopt;
    }
    if (!arc.jump_active) {
      auto const beyond = at + step;
      auto const footing = Ground::ledge_height(
          beyond.x(), beyond.z(), radius, at.y(), Ground::k_step_height);
      bool const stands = footing &&
                          std::abs(*footing - at.y()) <= Ground::k_step_height &&
                          !Ground::slope_at(at.x(), at.z()).too_steep;
      return stands ? std::optional(Landing{at.y(), low}) : std::nullopt;
    }
    prev = at;
  }
  return std::nullopt;
}

// A man in the air can hold back but not hurry: the largest share of his speed that
// ends on footing this caller accepts.
template <typename Accepts>
auto landing_share(Engine::Core::World& world,
                   const QVector3D& from,
                   const QVector3D& velocity,
                   float launch,
                   Accepts accepts) -> std::optional<float> {
  auto const bodies = Game::Systems::solid_bodies_near(
      &world, from, from + velocity * k_horizon, Ground::k_body_radius);
  Engine::Core::CommanderComponent arc;
  begin_flight(arc, launch);
  for (float const share : {1.0F, 0.85F, 0.70F, 0.55F}) {
    auto const landing = landing_of(bodies, from, velocity * share, arc);
    if (landing && accepts(*landing)) {
      return share;
    }
  }
  return std::nullopt;
}

auto feet_of(const CommanderHandles& body) -> QVector3D {
  auto const& p = body.transform.position;
  return {p.x, feet_height(body.commander_data, body.transform), p.z};
}

auto at_edge(const QVector3D& from, const QVector3D& direction) -> bool {
  auto const edge = from + direction * k_probe;
  auto const ahead =
      Ground::contact(edge.x(), edge.z(), Ground::k_body_radius, from.y());
  return ahead.depth <= 0.0F && ahead.support <= from.y() - k_min_drop;
}

// Only plan a leap at an actual drop. Steering stays live.
auto has_gap_landing(Engine::Core::World& world,
                     const QVector3D& from,
                     const QVector3D& velocity,
                     float launch) -> bool {
  return at_edge(from, velocity.normalized()) &&
         landing_share(world, from, velocity, launch, [&](const Landing& landing) {
           return landing.height >= from.y() - k_max_drop &&
                  landing.height - landing.lowest >= k_min_drop;
         }).has_value();
}

} // namespace

auto CommanderRuntime::jump_offer(Engine::Core::World& world,
                                  const CommanderHandles& body,
                                  const QVector3D& toward) const
    -> Engine::Core::JumpOffer {
  using Offer = Engine::Core::JumpOffer;
  constexpr float k_run_up = 1.6F;
  if (toward.isNull() || CommanderLocomotion::airborne(body)) {
    return Offer::None;
  }
  if (auto const hold = Traversal::find_hold(world, body, toward)) {
    return hold->is_vault() ? Offer::Vault : Offer::Climb;
  }
  auto const direction = toward.normalized();
  auto from = feet_of(body);
  for (float run = 0.0F; run <= k_run_up && !at_edge(from, direction); run += k_probe) {
    from += direction * k_probe;
    from.setY(
        Ground::contact(from.x(), from.z(), Ground::k_body_radius, from.y()).support);
  }
  return has_gap_landing(world,
                         from,
                         direction * CommanderLocomotion::full_run_speed(body),
                         CommanderLocomotion::k_running_takeoff_mps)
             ? Offer::Leap
             : Offer::None;
}

auto CommanderRuntime::air_speed_share(Engine::Core::World& world,
                                       const CommanderHandles& body) const -> float {
  // From the top of his leap the roof he set out for lies this much further down.
  constexpr float k_leap_rise = 0.8F;
  auto const& velocity = m_locomotion.m_planar_velocity;
  if (!m_input_port.tick().jump_held || velocity.isNull()) {
    return 1.0F;
  }
  auto const from = feet_of(body);
  return landing_share(world,
                       from,
                       velocity,
                       body.commander_data->airborne_velocity,
                       [&](const Landing& landing) {
                         return landing.height >= from.y() - k_max_drop - k_leap_rise;
                       })
      .value_or(1.0F);
}

auto CommanderRuntime::advance_jump_stage(Engine::Core::World& world,
                                          const CommanderHandles& body,
                                          const TickFacts& facts,
                                          const MoveBasis& basis,
                                          bool slipping) -> bool {
  auto const& tick = m_input_port.tick();
  auto& move = m_locomotion;
  auto const* data = body.commander_data;
  bool const in_air = CommanderLocomotion::airborne(body);
  // Letting go lasts until he lands or asks again with a fresh press.
  if (tick.jump_pressed || (!tick.jump_held && !in_air)) {
    move.m_wait_for_jump_release = false;
  }
  bool const held = tick.jump_held && !move.m_wait_for_jump_release;
  bool const buffered = tick.jump_pressed && move.m_edge_grace <= 0.0F &&
                        (facts.recovering_soon() ||
                         move.frees_within(body, k_commander_movement_buffer_seconds));
  bool const pressed = tick.jump_pressed && !buffered;
  bool const reaching = in_air && data->airborne_velocity > 0.0F;
  // Until the fall gathers speed, a face he is steered into is one he catches.
  // A kerb he steps off is not a fall, and nothing is caught from it.
  bool const catching = in_air && !move.m_wait_for_jump_release &&
                        data->airborne_velocity >= -k_commander_jump_speed_mps &&
                        (data->airborne_velocity > 0.0F ||
                         data->jump_height_offset > Ground::k_step_height);
  bool const free = hands_free(tick) && !tick.dodge_pressed &&
                    !facts.attack_animation_active && !facts.drawing_bow &&
                    !facts.staggered() && !move.jump_followup_pending() &&
                    move.dodge_state() == DodgeState::None;
  // Standing still, a press reaches for whatever he is looking at.
  auto const toward =
      basis.move.isNull() && pressed && !in_air ? basis.forward : basis.move;
  bool const exploring = data && data->fpv_controlled && !buffered &&
                         (pressed || held || catching) && !toward.isNull() && free;
  std::optional<Traversal::Climb> hold;
  bool leap = false;
  if (exploring) {
    auto const& velocity = move.m_planar_velocity;
    float const along = QVector3D::dotProduct(velocity, toward.normalized());
    bool const running = move.running_start(body) && along > 0.85F * velocity.length();
    // A held jump keeps the hands out just past the apex. A long fall
    // can't turn into a catch without a fresh press.
    if (pressed || !in_air || catching) {
      hold =
          Traversal::find_hold(world, body, toward, running && (!in_air || reaching));
    }
    if (!pressed && !in_air && !hold && !slipping && along > 1.8F &&
        along > 0.96F * velocity.length() && !CommanderMotor::is_on_wall(body.entity) &&
        !world.has<Engine::Core::RaftRiderComponent>(body.entity.get_id())) {
      leap = has_gap_landing(world, feet_of(body), velocity, move.takeoff_speed(body));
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
    move.m_wait_for_jump_release = true;
  }
  Traversal::advance(body, hold, release, dt);
  motion.jump_active = CommanderLocomotion::airborne(body);
  move.commit_motion(report, 0, 0, dt);
}

} // namespace Game::Commander
