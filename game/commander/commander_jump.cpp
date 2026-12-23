#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

#include "game/audio/cue_ids.h"
#include "game/commander/commander_runtime.h"
#include "game/commander/commander_traversal.h"
#include "game/commander/commander_wall_deck.h"
#include "game/core/component.h"
#include "game/core/fighter_cue.h"
#include "game/core/world.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/rigid_bodies.h"

namespace Game::Commander {
namespace {

namespace Ground = Game::Systems::LedGround;

auto hands_free(const CommanderInputSnapshot& tick) -> bool {
  return !tick.guard_held && !tick.primary_pressed && !tick.primary_held &&
         !tick.heavy_pressed && !tick.special_pressed && !tick.abilities.any();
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
    at.setY(fly(arc, prev.y(), *floor, dt));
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

// The share of `velocity` nearest to `wish` that ends the flight on footing this
// caller accepts.
template <typename Accepts>
auto landing_share(Engine::Core::World& world,
                   const QVector3D& from,
                   const QVector3D& velocity,
                   float launch,
                   float wish,
                   Accepts accepts) -> std::optional<float> {
  auto const bodies = Game::Systems::solid_bodies_near(
      &world, from, from + velocity * k_horizon, Ground::k_body_radius);
  Engine::Core::CommanderComponent arc;
  begin_flight(arc, launch);
  std::array shares{1.0F, 0.85F, 0.70F, 0.55F};
  std::ranges::sort(shares, {}, [&](float share) { return std::abs(share - wish); });
  for (float const share : shares) {
    auto const landing = landing_of(bodies, from, velocity * share, arc);
    if (landing && accepts(*landing)) {
      return share;
    }
  }
  return std::nullopt;
}

// The boards of a wall walk are no edge, however deep the street beside them lies.
auto at_edge(const std::vector<WallDeck::Node>& boards,
             const QVector3D& from,
             const QVector3D& direction) -> bool {
  auto const edge = from + direction * k_probe;
  if (WallDeck::surface_at(boards, edge.x(), edge.z())) {
    return false;
  }

  auto const ahead =
      Ground::contact(edge.x(), edge.z(), Ground::k_body_radius, from.y());
  return ahead.depth <= 0.0F && ahead.support <= from.y() - k_min_drop;
}

auto edge_within(const std::vector<WallDeck::Node>& boards,
                 QVector3D from,
                 const QVector3D& direction,
                 float reach) -> bool {
  for (float run = 0.0F; run <= reach; run += k_probe) {
    if (at_edge(boards, from, direction)) {
      return true;
    }
    from += direction * k_probe;
    if (!WallDeck::surface_at(boards, from.x(), from.z())) {
      from.setY(
          Ground::contact(from.x(), from.z(), Ground::k_body_radius, from.y()).support);
    }
  }
  return false;
}

// His steps keep to the boards of a wall walk, so there a leap takes him down as well.
constexpr float k_down_from_a_walk = 2.6F;

// How far from the edge a press of the jump key still means the gap beyond it. A key
// held on the run takes the gap at its edge.
constexpr float k_run_up = 1.6F;

// Standing still, a press goes for whatever he is looking at.
auto jumps_toward(const MoveBasis& basis, bool pressed) -> const QVector3D& {
  return basis.move.isNull() && pressed ? basis.forward : basis.move;
}

} // namespace

// The take-off that carries him from where he stands across the gap before him, if
// its edge is within `run_up` and he can make it. He finds the speed it needs, or
// goes at his own `pace` if that lands him too.
auto CommanderRuntime::leap_across(Engine::Core::World& world,
                                   const CommanderHandles& body,
                                   const QVector3D& toward,
                                   float pace,
                                   float run_up) -> std::optional<QVector3D> {
  constexpr float k_launch = CommanderLocomotion::k_running_takeoff_mps;
  auto const from = Traversal::feet_of(body);
  auto const direction = toward.normalized();
  auto const boards =
      CommanderMotor::is_on_wall(body.entity)
          ? WallDeck::gather(
                world, body.unit.owner_id, from.x(), from.z(), k_run_up + k_probe)
          : std::vector<WallDeck::Node>{};
  if (direction.isNull() ||
      world.has<Engine::Core::RaftRiderComponent>(body.entity.get_id()) ||
      !edge_within(boards, from, direction, run_up)) {
    return std::nullopt;
  }
  float const fastest = CommanderLocomotion::full_run_speed(body);
  auto const share = landing_share(
      world,
      from,
      direction * fastest,
      k_launch,
      pace / fastest,
      [&](const Landing& landing) {
        float const drop = from.y() - landing.height;
        return boards.empty()
                   ? drop <= k_max_drop && landing.height - landing.lowest >= k_min_drop
                   : drop <= k_down_from_a_walk;
      });
  return share ? std::optional((direction * (fastest * *share)) +
                               QVector3D(0.0F, k_launch, 0.0F))
               : std::nullopt;
}

auto CommanderRuntime::jump_offered(Engine::Core::World& world,
                                    const CommanderHandles& body,
                                    const QVector3D& toward,
                                    float pace) -> bool {
  if (auto const* climb = world.try_get<Traversal::Climb>(body.entity.get_id())) {
    return Traversal::moment_of(body, *climb).can_push_off();
  }
  return !CommanderLocomotion::airborne(body) &&
         (Traversal::find_hold(world, body, toward) ||
          leap_across(world, body, toward, pace, k_run_up));
}

auto CommanderRuntime::air_speed_share(Engine::Core::World& world,
                                       const CommanderHandles& body) const -> float {
  // From the top of his leap the roof he set out for lies this much further down.
  constexpr float k_leap_rise = 0.8F;
  auto const& velocity = m_locomotion.m_planar_velocity;
  if (!m_input_port.tick().jump_held || velocity.isNull()) {
    return 1.0F;
  }
  // A man in the air can hold back but not hurry.
  auto const from = Traversal::feet_of(body);
  return landing_share(world,
                       from,
                       velocity,
                       body.commander_data->airborne_velocity,
                       1.0F,
                       [&](const Landing& landing) {
                         return landing.height >= from.y() - k_max_drop - k_leap_rise;
                       })
      .value_or(1.0F);
}

auto CommanderRuntime::hold_in_reach(Engine::Core::World& world,
                                     const CommanderHandles& body,
                                     const MoveBasis& basis,
                                     bool pressed) const
    -> std::optional<Traversal::Climb> {
  auto const& data = *body.commander_data;
  auto const& move = m_locomotion;
  bool const asks =
      pressed || (m_input_port.tick().jump_held && !move.m_wait_for_jump_release);
  if (!CommanderLocomotion::airborne(body)) {
    return asks ? Traversal::find_hold(world, body, jumps_toward(basis, pressed))
                : std::nullopt;
  }
  // He catches what he steers into, or else what he flies at. Once the fall has
  // gathered speed only the jump key still brings his hands out. A kerb he steps
  // off is not a fall, and nothing is caught from it.
  bool const off_the_ground =
      data.airborne_velocity > 0.0F || data.air_clearance > Ground::k_step_height;
  bool const catches = asks || data.airborne_velocity >= -k_commander_jump_speed_mps;
  if (move.m_wait_for_jump_release || !off_the_ground || !catches) {
    return std::nullopt;
  }
  auto const steered = Traversal::find_hold(world, body, basis.move);
  return steered ? steered : Traversal::find_hold(world, body, move.m_planar_velocity);
}

auto CommanderRuntime::advance_jump_stage(Engine::Core::World& world,
                                          const CommanderHandles& body,
                                          const TickFacts& facts,
                                          const MoveBasis& basis,
                                          bool slipping) -> bool {
  auto const& tick = m_input_port.tick();
  auto& move = m_locomotion;
  bool const in_air = CommanderLocomotion::airborne(body);
  // Letting go lasts until he lands or asks again with a fresh press.
  if (tick.jump_pressed || (!tick.jump_held && !in_air)) {
    move.m_wait_for_jump_release = false;
  }
  bool const hands =
      body.commander_data->fpv_controlled && hands_free(tick) && !tick.dodge_pressed &&
      !facts.attack_animation_active && !facts.drawing_bow && !facts.staggered() &&
      !move.jump_followup_pending() && move.dodge_state() == DodgeState::None;
  auto const hold =
      hands ? hold_in_reach(world, body, basis, tick.jump_pressed) : std::nullopt;
  bool const leaps =
      hands && !hold && !in_air && !slipping &&
      (tick.jump_pressed || (tick.jump_held && !move.m_wait_for_jump_release));

  bool const buffered =
      !hold && tick.jump_pressed && move.m_edge_grace <= 0.0F &&
      (facts.recovering_soon() || worth_waiting_for(move.busy_seconds(body)));
  if (buffered) {
    m_input_port.carry_jump_edge();
    return in_air;
  }
  auto const jump = move.advance_jump(
      body,
      {.jump_pressed = tick.jump_pressed,
       .primary_held = tick.primary_held,
       .guard_held = tick.guard_held,
       .ability_requested = tick.abilities.any(),
       .staggered = facts.staggered(),
       .slipping = slipping,
       .leap = leaps ? leap_across(world,
                                   body,
                                   jumps_toward(basis, tick.jump_pressed),
                                   move.planar_speed(),
                                   tick.jump_pressed ? k_run_up : 0.0F)
                     : std::nullopt,
       .hold = hold ? &*hold : nullptr});
  m_input_port.record_jump(jump.edge);
  if (jump.edge == EdgeOutcome::Exhausted) {
    m_abilities.refuse("commander.jump", body.unit.owner_id);
  }
  m_input_port.clear_jump_edge();
  return jump.active;
}

// What a press of the jump key does to a man on a wall. In an alley he is thrown to
// the face at his back, a little along the way he steers. Elsewhere he leaps to
// what he steers at, or kicks himself on up the wall he steers into, or springs off
// into the open. With the edge at hand he pulls himself up unless he steers
// elsewhere. False while the press has to wait for his hands.
auto CommanderRuntime::jump_off_wall(Engine::Core::World& world,
                                     const CommanderHandles& body,
                                     const Traversal::Climb& climb,
                                     const QVector3D& steering) -> bool {
  constexpr float k_into_the_wall = 0.35F;
  constexpr float k_drift_across = 0.55F;
  // Leaping along the wall he keeps clear of it.
  constexpr float k_clear_of_the_wall = 0.40F;
  constexpr float k_spring = 4.6F;
  constexpr float k_spring_rise = 3.2F;
  constexpr float k_bound = 4.4F;
  auto const now = Traversal::moment_of(body, climb);
  auto const into = climb.inward();
  float const inward = QVector3D::dotProduct(steering, into);
  bool const on_up = inward > k_into_the_wall;
  bool const pulls_up = now.edge_at_hand() && (on_up || steering.isNull());
  if (pulls_up || !now.can_push_off()) {
    return false;
  }
  auto const along = steering - (into * inward);
  auto const away = (steering - (into * k_clear_of_the_wall)).normalized();
  auto across = Traversal::find_across(
      world, body, (along * k_drift_across) - into, Traversal::Climb::k_alley);
  if (!across && !on_up) {
    across = Traversal::find_across(world, body, away, Traversal::Climb::k_max_leap);
  }
  if (across) {
    m_locomotion.take_hold(body, *across);
  } else if (!on_up) {
    m_locomotion.leave_hold(body,
                            (away * k_spring) + QVector3D(0.0F, k_spring_rise, 0.0F));
  } else if (now.can_bound()) {
    auto again = climb;
    again.from = now.feet;
    again.elapsed = 0.0F;
    m_locomotion.leave_hold(body, QVector3D(0.0F, k_bound, 0.0F));
    m_locomotion.take_hold(body, again);
  } else {
    return false;
  }
  publish_cue(body.entity, Game::Audio::Cue::k_combat_jump);
  return true;
}

void CommanderRuntime::advance_climb(Engine::Core::World& world,
                                     const CommanderHandles& body,
                                     const Traversal::Climb climb,
                                     const TickFacts& facts,
                                     const QVector3D& steering,
                                     MotionOutcome& motion,
                                     float dt) {
  auto& tick = m_input_port.tick();
  auto& move = m_locomotion;
  auto const now = Traversal::moment_of(body, climb);
  auto const velocity = Engine::Core::climb_velocity(climb, body.transform.scale.y);
  m_abilities.reset();
  if (!Traversal::still_there(body, climb)) {
    move.leave_hold(body, velocity);
  } else if (now.can_let_go() && (tick.dodge_pressed || facts.staggered())) {
    // From a wall he drops clear of it. Out of a leap he flies on.
    constexpr float k_clear_of_the_wall = 0.8F;
    bool const leaping = now.move == Animation::TraversalMove::Leap;
    move.leave_hold(body, leaping ? velocity : climb.inward() * -k_clear_of_the_wall);
    move.m_wait_for_jump_release = true;
    if (tick.dodge_pressed) {
      m_input_port.record_dodge(EdgeOutcome::Consumed);
      m_input_port.clear_dodge_edge();
    }
  } else if (tick.jump_pressed && jump_off_wall(world, body, climb, steering)) {
    m_input_port.record_jump(EdgeOutcome::Consumed);
    m_input_port.clear_jump_edge();
  }
  // What he cannot do yet he does as soon as he has a foot or a hand for it.
  DodgeStartInput const dodge{.has_direction = tick.has_dodge_direction,
                              .direction = tick.dodge_direction,
                              .move = steering,
                              .forward = climb.inward()};
  m_input_port.carry_jump_edge();
  m_input_port.carry_dodge_edge(dodge.resolved_direction());
  m_input_port.drop_combat_edges(tick);

  auto& report = motion.report;
  if (auto* on = world.try_get<Traversal::Climb>(body.entity.get_id())) {
    report.source = CommanderDisplacementSource::Climb;
    report.move = on->inward();
    if (!Traversal::advance(body, *on, dt)) {
      // He goes on at the pace of the move if that is where he is heading.
      bool const goes_on =
          QVector3D::dotProduct(steering.normalized(), report.move) > 0.5F;
      move.m_planar_velocity =
          goes_on ? QVector3D(velocity.x(), 0.0F, velocity.z()) : QVector3D();
    }
  } else {
    report.source = CommanderDisplacementSource::Airborne;
    report.move = steering;
  }
  motion.jump_active = CommanderLocomotion::airborne(body);
  move.commit_motion(report, 0, 0, dt);
}

} // namespace Game::Commander
