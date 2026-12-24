#include "game/commander/commander_runtime.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "game/audio/cue_ids.h"
#include "game/commander/commander_entity_access.h"
#include "game/commander/commander_heading.h"
#include "game/commander/commander_tick_trace.h"
#include "game/commander/commander_traversal.h"
#include "game/commander/commander_wall_deck.h"
#include "game/core/component.h"
#include "game/core/fighter_cue.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/combat_actions/melee_intent_solver.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/rpg_combat_system/rpg_bow_aim.h"
#include "game/systems/rpg_combat_system/rpg_commander_damage.h"
#include "game/util/checkpoint_values.h"
#include "game/util/planar_math.h"

namespace Game::Commander {
namespace LedGround = Game::Systems::LedGround;

namespace {
constexpr float k_turn_speed_degrees = 105.0F;
} // namespace

void CommanderRuntime::set_view_yaw(float yaw) {
  m_view_yaw = yaw;
}

void CommanderRuntime::set_view_pitch(float pitch) {
  m_view_pitch = std::clamp(pitch,
                            -k_commander_view_pitch_limit_degrees,
                            k_commander_view_pitch_limit_degrees);
}

void CommanderRuntime::set_view(float yaw, float pitch) {
  set_view_yaw(yaw);
  set_view_pitch(pitch);
}

void CommanderRuntime::set_trace_enabled(bool enabled) {
  m_trace_enabled = enabled;
  if (!enabled) {
    m_trace = {};
  }
}

template <typename Runtime>
auto CommanderRuntime::checkpoint_fields(Runtime& runtime) {
  auto& move = runtime.m_locomotion;
  auto& facing = runtime.m_body_facing;
  auto& lunge = runtime.m_lunge;
  auto& targets = runtime.m_targeting;
  auto& guard = runtime.m_defence;
  auto& strike = runtime.m_strike;
  auto& input = runtime.m_input_port;
  return std::tie(runtime.m_view_yaw,
                  runtime.m_view_pitch,
                  runtime.m_previous_yaw,
                  runtime.m_previous_pitch,
                  runtime.m_camera_fov,
                  runtime.m_rally_view_yaw,
                  runtime.m_rally_look_idle,
                  runtime.m_rally_view_valid,
                  move.m_move_speed,
                  move.m_accepted_speed_smooth,
                  move.m_move_right_axis,
                  move.m_move_forward_axis,
                  move.m_move_running,
                  move.m_dodge_state,
                  move.m_dodge_timer,
                  move.m_jump_followup_pending,
                  facing.m_body_yaw,
                  facing.m_body_yaw_valid,
                  lunge.m_carry.sequence,
                  lunge.m_carry.on_target,
                  lunge.m_carry.aim_offset,
                  targets.m_locked_target_id,
                  targets.m_locked_target_slot,
                  targets.m_soft_target_id,
                  targets.m_soft_target_slot,
                  targets.m_primary_target_slot,
                  targets.m_lock_lost_timer,
                  targets.m_lock_spring_yaw,
                  targets.m_lock_spring_yaw_valid,
                  targets.m_lock_manual_override_timer,
                  guard.m_guard_press_consumed,
                  guard.m_blows_adopted,
                  guard.m_blow_sequence_seen,
                  strike.m_primary_held_duration,
                  strike.m_held_restart_delay,
                  input.m_carried_primary_press,
                  input.m_carried_jump_press,
                  input.m_carried_dodge_press,
                  input.m_carried_dodge_has_direction);
}

auto CommanderRuntime::capture_checkpoint() const -> QJsonObject {
  auto const& rush = m_abilities.m_rush;
  auto const& waiting = m_input_port.m_carried_abilities;
  const auto vector = [](const QVector3D& value) {
    return Game::CheckpointValues::write(value.x(), value.y(), value.z());
  };
  return {{"state", Game::CheckpointValues::write_tuple(checkpoint_fields(*this))},
          {"lock_bearing",
           m_targeting.m_lock_bearing ? QJsonValue(*m_targeting.m_lock_bearing)
                                      : QJsonValue(QJsonValue::Null)},
          {"velocity", vector(m_locomotion.m_planar_velocity)},
          {"jump_window",
           Game::CheckpointValues::write(m_locomotion.m_edge_grace,
                                         m_locomotion.m_wait_for_jump_release)},
          {"rush",
           Game::CheckpointValues::write(rush.travel.x(),
                                         rush.travel.z(),
                                         rush.duration,
                                         rush.elapsed,
                                         rush.target_id,
                                         rush.target_slot)},
          {"dodge", vector(m_locomotion.m_dodge_direction)},
          {"leap",
           Game::CheckpointValues::write(
               m_locomotion.m_dodge_span, m_locomotion.m_dodge_reach, 0.0F)},
          {"carried_dodge", vector(m_input_port.m_carried_dodge_direction)},
          {"carried_abilities",
           Game::CheckpointValues::write(
               waiting.shield_bash, waiting.vanguard_rush, waiting.second_wind)}};
}

auto CommanderRuntime::restore_checkpoint(const QJsonObject& state) -> bool {
  const auto vector = [](const QJsonValue& value, QVector3D& out) {
    float x = 0.0F;
    float y = 0.0F;
    float z = 0.0F;
    if (!Game::CheckpointValues::read(value, x, y, z)) {
      return false;
    }
    out = QVector3D(x, y, z);
    return true;
  };
  // Checkpoints from before the dodge became a leap carry no span or reach; the
  // short leap's stand in for them.
  QVector3D leap(m_locomotion.m_dodge_span, m_locomotion.m_dodge_reach, 0.0F);
  if (state.contains("leap") && vector(state.value("leap"), leap)) {
    m_locomotion.m_dodge_span = leap.x();
    m_locomotion.m_dodge_reach = leap.y();
  }
  auto const bearing = state.value("lock_bearing");
  m_targeting.m_lock_bearing.reset();
  if (bearing.isDouble()) {
    m_targeting.m_lock_bearing = static_cast<float>(bearing.toDouble());
  }
  auto& rush = m_abilities.m_rush;
  rush = {};
  if (state.contains("rush")) {
    float dx = 0.0F;
    float dz = 0.0F;
    if (!Game::CheckpointValues::read(state.value("rush"),
                                      dx,
                                      dz,
                                      rush.duration,
                                      rush.elapsed,
                                      rush.target_id,
                                      rush.target_slot) ||
        rush.elapsed < 0.0F || rush.duration < rush.elapsed) {
      return false;
    }
    rush.travel = {dx, 0.0F, dz};
  }
  m_locomotion.m_edge_grace = 0.0F;
  m_locomotion.m_wait_for_jump_release = false;
  if (state.contains("jump_window") &&
      !Game::CheckpointValues::read(state.value("jump_window"),
                                    m_locomotion.m_edge_grace,
                                    m_locomotion.m_wait_for_jump_release)) {
    return false;
  }
  auto& waiting = m_input_port.m_carried_abilities;
  waiting = {};
  if (state.contains("carried_abilities") &&
      !Game::CheckpointValues::read(state.value("carried_abilities"),
                                    waiting.shield_bash,
                                    waiting.vanguard_rush,
                                    waiting.second_wind)) {
    return false;
  }
  auto row = state.value("state").toArray();
  if (row.size() == 46) {
    row.removeAt(41); // Contact speed is consumed directly now.
    row.removeAt(40);
    row.removeAt(37); // Older runtimes also measured time since the last press.
  }
  if (row.size() == 43) {
    row.removeAt(24); // Travel and aim now share the same strike sequence.
  }
  if (row.size() == 42) {
    row.removeAt(21); // A step into a blow has nothing left over to give back.
    row.removeAt(20);
    row.removeAt(15); // How far a leap opens the lens is the camera's business.
  }
  return Game::CheckpointValues::read_tuple(row, checkpoint_fields(*this)) &&
         vector(state.value("velocity"), m_locomotion.m_planar_velocity) &&
         vector(state.value("dodge"), m_locomotion.m_dodge_direction) &&
         vector(state.value("carried_dodge"), m_input_port.m_carried_dodge_direction);
}

void CommanderRuntime::release_all_input() {
  m_input_port.release_all();
  m_locomotion.release_input();
  m_strike.release_input();
  m_abilities.reset();
  m_cancel_held_draw = true;
}

void CommanderRuntime::reset() {
  release_all_input();
  m_body_facing.reset();
  m_view_yaw = m_view_pitch = m_previous_yaw = m_previous_pitch = 0.0F;
  m_camera_push = {};
  m_rally_view_valid = false;
  m_tick_aim_ray.reset();
  m_locomotion.reset();
  m_lunge.reset();
  m_targeting.reset();
  m_defence.reset();
  m_strike.reset();
}

void CommanderRuntime::release_for_rally() {
  release_all_input();
  m_body_facing.reset();
  m_rally_view_valid = false;
  m_tick_aim_ray.reset();
  m_lunge.reset();
  m_targeting.reset();
  m_defence.reset();
  m_strike.reset();
}

void CommanderRuntime::toggle_close_camera_mode(Engine::Core::World& world,
                                                Engine::Core::EntityID commander_id,
                                                int owner) const {
  auto* commander = controlled_commander(world, commander_id, owner);
  if (commander == nullptr) {
    return;
  }
  if (auto* cmd = commander->get_component<Engine::Core::CommanderComponent>()) {
    cmd->close_camera_mode = !cmd->close_camera_mode;
  }
}

void CommanderRuntime::toggle_weapon_stance(Engine::Core::World& world,
                                            Engine::Core::EntityID commander_id,
                                            int owner) {
  auto* commander = controlled_commander(world, commander_id, owner);
  if (commander == nullptr) {
    return;
  }
  if (!Game::Systems::RpgCombat::toggle_weapon_stance(*commander)) {
    publish_cue(*commander, Game::Audio::Cue::k_combat_ability_refused);
    return;
  }
  if (auto* intents =
          Engine::Core::get_or_add_component<Engine::Core::CombatIntentQueueComponent>(
              commander)) {
    Engine::Core::CombatActionIntent transition;
    transition.type = Engine::Core::CommanderCombatIntentType::WeaponSwitch;
    transition.pressed_at = intents->clock;
    intents->push(transition);
  }
  publish_cue(*commander, Game::Audio::Cue::k_combat_guard_raise);
}

void CommanderRuntime::cycle_lock_on_target(Engine::Core::World& world,
                                            Engine::Core::EntityID commander_id,
                                            int owner) {
  if (!m_targeting.cycle_lock(world, commander_id, owner, m_view_yaw)) {
    m_abilities.refuse("commander.cycle_lock_on", owner);
  }
}

void CommanderRuntime::toggle_lock_on_target(Engine::Core::World& world,
                                             Engine::Core::EntityID commander_id,
                                             int owner) {
  if (m_targeting.toggle_lock(world, commander_id, owner, m_view_yaw) ==
      CommanderTargeting::LockToggle::NoTarget) {
    m_abilities.refuse("commander.cycle_lock_on", owner);
  }
}

void CommanderRuntime::switch_lock_on_target(Engine::Core::World& world,
                                             Engine::Core::EntityID commander_id,
                                             int owner,
                                             int direction) {
  if (!m_targeting.switch_lock(world, commander_id, owner, direction)) {
    m_abilities.refuse("commander.cycle_lock_on", owner);
  }
}

void CommanderRuntime::note_refusal(const char* action) {
  m_abilities.refuse(action);
}

auto CommanderRuntime::controlled_commander(Engine::Core::World& world,
                                            Engine::Core::EntityID commander_id,
                                            int owner) -> Engine::Core::Entity* {
  return Game::Commander::controlled_commander(world, commander_id, owner);
}

auto CommanderRuntime::find_primary_target(Engine::Core::World& world,
                                           Engine::Core::EntityID commander_id,
                                           int owner,
                                           float extra_reach)
    -> Engine::Core::EntityID {
  return m_targeting.find_primary_target(
      world, commander_id, owner, m_view_yaw, extra_reach);
}

auto CommanderRuntime::hold_for_rally(const CommanderHandles& body, float dt) -> bool {
  body.commander_data->fpv_motion_vx = 0.0F;
  body.commander_data->fpv_motion_vz = 0.0F;
  body.commander_data->fpv_motion_requested = false;

  m_input_port.release_for_rally();
  m_abilities.reset();
  m_locomotion.hold_for_rally();
  follow_body_while_rallying(wrap_angle_degrees(body.transform.rotation.y), dt);

  if (body.movement != nullptr) {
    body.movement->set_manual_velocity(0.0F, 0.0F);
  }
  m_defence.hold_for_rally(body.entity, dt);

  return true;
}

void CommanderRuntime::follow_body_while_rallying(float body_yaw, float dt) {
  constexpr float k_idle_before_follow_seconds = 0.8F;
  constexpr float k_follow_rate = 2.5F;
  float const yaw = m_view_yaw;
  bool const looked =
      !m_rally_view_valid ||
      std::abs(Game::Systems::signed_yaw_delta(m_rally_view_yaw, yaw)) > 0.01F;
  m_rally_look_idle = looked ? 0.0F : m_rally_look_idle + dt;
  if (m_rally_look_idle >= k_idle_before_follow_seconds) {
    set_view_yaw(
        wrap_angle_degrees(yaw + (Game::Systems::signed_yaw_delta(yaw, body_yaw) *
                                  (1.0F - std::exp(-k_follow_rate * dt)))));
  }
  m_rally_view_yaw = m_view_yaw;
  m_rally_view_valid = true;
}

void CommanderRuntime::steer_view(Engine::Core::World& world,
                                  Engine::Core::Entity& commander,
                                  float dt) {
  auto const& tick = m_input_port.tick();
  set_view_yaw(m_targeting.steer_view_toward_lock(
      world,
      commander,
      {.view_yaw = m_view_yaw, .run = tick.run, .backward = tick.backward, .dt = dt}));

  if (m_targeting.locked_id() == 0) {

    if (tick.turn_left) {
      set_view_yaw(m_view_yaw + k_turn_speed_degrees * dt);
    }
    if (tick.turn_right) {
      set_view_yaw(m_view_yaw - k_turn_speed_degrees * dt);
    }
  }
  set_view_yaw(wrap_angle_degrees(m_view_yaw));
}

void CommanderRuntime::start_dodge_stage(const CommanderHandles& body,
                                         const TickFacts& facts,
                                         const MoveBasis& basis) {
  auto const& tick = m_input_port.tick();
  if (!tick.dodge_pressed) {
    return;
  }
  float const strike_wait = facts.attack_animation_active
                                ? body_allows_now(body.entity).dodge_wait_fraction *
                                      facts.active_action->action_duration
                                : 0.0F;
  bool const hold_press = facts.recovering_soon() || worth_waiting_for(strike_wait) ||
                          worth_waiting_for(m_locomotion.busy_seconds(body));
  DodgeStartInput const dodge{.pressed = true,
                              .staggered = facts.staggered(),
                              .has_direction = tick.has_dodge_direction,
                              .direction = tick.dodge_direction,
                              .move = basis.move,
                              .forward = basis.forward};
  if (hold_press) {
    // Keep the intended escape vector even if the player releases the key
    // or the lock swings around before the weapon clears.
    m_input_port.carry_dodge_edge(dodge.resolved_direction());
  } else {
    auto const edge = m_locomotion.try_start_dodge(body, dodge, m_latency_probe);
    m_input_port.record_dodge(edge);
    if (edge == EdgeOutcome::Exhausted) {
      m_abilities.refuse("commander.dodge", body.unit.owner_id);
    }
    m_input_port.clear_dodge_edge();
  }
}

auto CommanderRuntime::advance_motion(Engine::Core::World& world,
                                      const CommanderHandles& body,
                                      const TickFacts& facts,
                                      float dt) -> MotionOutcome {
  auto const& tick = m_input_port.tick();
  MotionOutcome out;
  out.forward_axis = tick.forward_axis();
  out.right_axis = tick.right_axis();
  out.previous_position = position_of(body.transform);

  auto const basis =
      CommanderLocomotion::move_basis(m_view_yaw,
                                      out.forward_axis,
                                      out.right_axis,
                                      body.transform,
                                      m_targeting.locked_position(world));
  auto const deck = Traversal::deck_elevation(body);
  bool const was_airborne = CommanderLocomotion::airborne(body);
  auto const slope =
      deck || was_airborne
          ? LedGround::Slope{}
          : LedGround::slope_at(out.previous_position.x(), out.previous_position.z());
  float const ground_before =
      LedGround::surface_height(out.previous_position.x(), out.previous_position.z()) +
      deck.value_or(0.0F);

  if (!world.has<Traversal::Climb>(body.entity.get_id())) {
    out.jump_active = advance_jump_stage(world, body, facts, basis, slope.too_steep);
  }
  body.commander_data->jump_offered =
      jump_offered(world,
                   body,
                   basis.move.isNull() ? basis.forward : basis.move,
                   m_locomotion.planar_speed());
  if (auto const* climb = world.try_get<Traversal::Climb>(body.entity.get_id())) {
    advance_climb(world, body, *climb, facts, basis.move, out, dt);
    return out;
  }
  CommanderDefence::advance_upkeep(body.entity, tick.guard_held, dt);
  start_dodge_stage(body, facts, basis);
  if (facts.staggered() || out.jump_active ||
      m_locomotion.dodge_state() != DodgeState::None) {
    m_abilities.reset();
  }

  out.report = m_locomotion.advance_motion(
      body,
      m_motor,
      {.move = facts.staggered() ? QVector3D() : basis.move,
       .rush_step = m_abilities.rush_step(world, body, dt),
       .forward_axis = out.forward_axis,
       .right_axis = out.right_axis,
       .run_held = tick.run,
       .drawing_bow = facts.drawing_bow,
       .jump_active = out.jump_active,
       .jump_started = out.jump_active && !was_airborne,
       .air_speed_share = out.jump_active ? air_speed_share(world, body) : 1.0F,
       .squared_up = squared_up(facts),
       .wading = world.try_get<Engine::Core::WadingComponent>(body.entity.get_id()),
       .slope_grade = slope.grade,
       .slope_downhill = slope.downhill,
       .slope_too_steep = slope.too_steep,
       .holds_footing = facts.attack_animation_active || tick.guard_held,
       .dt = dt});

  QVector3D const lunge = m_lunge.advance(world, body, m_motor, m_view_yaw, dt);
  out.report.lunge_distance = lunge.length();
  if (out.report.lunge_distance > 1.0e-5F) {
    out.report.source = CommanderDisplacementSource::StrikeLunge;
    out.report.velocity += lunge / dt;
  }
  // Only walking off a lip grants a late take-off. A jump, a deliberate
  // release and a collapsing support cannot become a second jump in flight.
  bool const walked = !out.jump_active && !facts.staggered() &&
                      out.report.source == CommanderDisplacementSource::Walk &&
                      out.report.actual_speed > 0.0F;
  float const impact =
      settle_feet(world, body, out.previous_position, ground_before, dt);
  m_locomotion.roll_out(body, impact, basis.move);
  out.jump_active = CommanderLocomotion::airborne(body);
  if (!out.jump_active) {
    m_locomotion.m_edge_grace = 0.0F;
  } else if (walked && body.commander_data->fpv_controlled) {
    m_locomotion.m_edge_grace = 0.12F;
  } else {
    m_locomotion.m_edge_grace = std::max(0.0F, m_locomotion.m_edge_grace - dt);
  }
  m_abilities.resolve_rush(world, body, out.report.blocked);
  m_locomotion.commit_motion(out.report, out.forward_axis, out.right_axis, dt);
  return out;
}

namespace {

// The boards of a wall walk catch a fall like any other floor, and from then
// on the walk carries him.
auto boards_below(Engine::Core::World& world,
                  const CommanderHandles& body,
                  float ground,
                  float feet,
                  float support) -> std::optional<WallDeck::Surface> {
  float const x = body.transform.position.x;
  float const z = body.transform.position.z;
  auto const nodes = WallDeck::gather(world, body.unit.owner_id, x, z, 3.0F);
  auto const nearest = WallDeck::nearest_deck_point(nodes, x, z);
  if (!nearest ||
      std::hypot(nearest->x - x, nearest->z - z) > LedGround::k_body_radius) {
    return std::nullopt;
  }
  float const top = ground + nearest->surface.elevation;
  return feet >= top && top > support ? std::optional(nearest->surface) : std::nullopt;
}

} // namespace

auto CommanderRuntime::settle_feet(Engine::Core::World& world,
                                   const CommanderHandles& body,
                                   const QVector3D& from,
                                   float ground_before,
                                   float dt) -> float {
  if (body.commander_data == nullptr) {
    return 0.0F;
  }
  float const x = body.transform.position.x;
  float const z = body.transform.position.z;
  float const feet = ground_before + body.commander_data->jump_height_offset;
  // Street, stair and wall walk are all measured in world height, so stepping
  // from one onto another is an ordinary step.
  auto const deck = Traversal::deck_elevation(body);
  float const ground = LedGround::surface_height(x, z) + deck.value_or(0.0F);
  auto& data = *body.commander_data;
  QVector3D const step(x - from.x(), 0.0F, z - from.z());
  auto const footing =
      deck ? LedGround::Footing{.height = ground, .grade = WallDeck::k_stair_grade}
           : LedGround::footing({x, ground, z},
                                data.jump_active ? QVector3D() : step.normalized(),
                                feet);
  FeetTickInput tick{.feet_before = feet,
                     .ground = ground,
                     .support = footing.height,
                     .grade = footing.grade,
                     .travelled = step.length(),
                     .dt = dt};
  body.transform.position.y = ground;
  bool const falling = !deck && data.fpv_controlled && data.jump_active &&
                       data.airborne_velocity <= 0.0F;
  auto const boards =
      falling ? boards_below(world, body, ground, feet, tick.support) : std::nullopt;
  if (boards) {
    tick.support = ground + boards->elevation;
  }
  float const impact = CommanderLocomotion::settle_feet(body, tick);
  if (boards && !data.jump_active) {
    WallDeck::board(world, body.entity.get_id(), *boards);
    body.transform.position.y = tick.support;
    data.jump_height_offset = 0.0F;
  }
  return impact;
}

void CommanderRuntime::face_body(const CommanderHandles& body,
                                 const TickFacts& facts,
                                 const MotionOutcome& motion,
                                 float dt) {
  auto const& tick = m_input_port.tick();
  // The roll owns the body until the feet land. A follow-up can already
  // start during recovery, so its windup must also be free to turn.
  bool const rolling = m_locomotion.rolling();
  bool const climbing = motion.report.source == CommanderDisplacementSource::Climb;
  // On the ground and on a wall he turns to where he is going, in the air to
  // where he is flying.
  auto const heading = motion.jump_active && !climbing ? m_locomotion.flight_heading()
                                                       : motion.report.move;
  std::optional<float> travel_yaw;
  if (!rolling && heading.lengthSquared() > 1.0e-4F) {
    travel_yaw = std::atan2(heading.x(), heading.z()) * k_radians_to_degrees;
  }

  float const body_yaw = m_body_facing.advance(
      {.view_yaw = m_view_yaw,
       .attack_animation_active = facts.attack_animation_active,
       .action_redirect_authority = body_allows_now(body.entity).redirect_authority,
       .strike_aim_offset = m_lunge.aim_offset(),
       .must_face_view = !rolling && !climbing && squared_up(facts),
       .snap_to_view = !rolling && tick.primary_held,
       .travel_yaw = travel_yaw,
       .dt = dt});
  body.transform.rotation.y = body_yaw;
  body.transform.desired_yaw = body_yaw;
  body.transform.has_desired_yaw = true;
}

auto CommanderRuntime::sync_direct_control(
    const CommanderHandles& body, const MotionOutcome& motion) -> DirectControlSync {
  DirectControlSync sync;
  sync.aim = Game::Systems::RpgCombat::sync_commander_aim(
      body.entity,
      {.view_yaw_degrees = m_view_yaw,
       .view_pitch_degrees = m_view_pitch,
       .move_speed = m_locomotion.move_speed(),
       .running = m_locomotion.move_running(),
       .primary_held = m_input_port.tick().primary_held,
       .camera_origin =
           m_tick_aim_ray.has_value() ? m_tick_aim_ray->first : QVector3D(),
       .camera_origin_valid = m_tick_aim_ray.has_value(),
       .camera_forward = m_tick_aim_ray.has_value() ? m_tick_aim_ray->second
                                                    : QVector3D(0.0F, 0.0F, 1.0F),
       .camera_forward_valid = m_tick_aim_ray.has_value(),
       .camera_fov_degrees = m_camera_fov});
  m_locomotion.publish_fpv_motion(body, motion.report);
  sync.traced_stamina = m_locomotion.engage_manual_motion(body, m_latency_probe);
  return sync;
}

void CommanderRuntime::activate_abilities(Engine::Core::World& world,
                                          const CommanderHandles& body,
                                          const TickFacts& facts,
                                          Engine::Core::EntityID commander_id,
                                          int owner) {
  auto const& tick = m_input_port.tick();
  if (!tick.abilities.any()) {
    return;
  }
  auto const* blow = facts.attack_animation_active ? facts.active_action : nullptr;
  float const blow_left =
      blow != nullptr ? (1.0F - blow->normalized_action_time) * blow->action_duration
                      : 0.0F;
  auto const outcome = m_abilities.activate(
      tick.abilities,
      {.world = world,
       .body = body,
       .targeting = m_targeting,
       .commander_id = commander_id,
       .owner = owner,
       .view_yaw = m_view_yaw,
       .busy_seconds = std::max({blow_left,
                                 facts.stagger_remaining,
                                 m_abilities.rush_remaining(),
                                 m_locomotion.busy_seconds(body)})});
  m_input_port.carry_abilities(outcome.waiting);
  m_camera_push += outcome.camera_push;
}

void CommanderRuntime::queue_pressed_intents(
    const CommanderHandles& body,
    Engine::Core::CombatIntentQueueComponent& intents,
    const Engine::Core::RpgCommanderAimComponent* aim) {
  auto const& tick = m_input_port.tick();
  auto const* guard =
      body.entity.get_component<Engine::Core::CommanderGuardComponent>();
  bool const primary_was_pressed = tick.primary_pressed;
  bool const queued = m_strike.queue_intents(
      body.entity,
      intents,
      tick,
      {.dodge_clear = m_locomotion.dodge_state() == DodgeState::None,
       .guarding = guard != nullptr && guard->active,
       .bow_stance =
           aim != nullptr && aim->stance == Engine::Core::FpvWeaponStance::Bow,
       .jump_followup_pending = m_locomotion.jump_followup_pending()});
  if (queued) {
    m_input_port.consume_press_edges(primary_was_pressed);
    m_locomotion.clear_jump_followup();
  }
}

auto CommanderRuntime::dispatch_front_intent(
    Engine::Core::World& world,
    const CommanderHandles& body,
    Engine::Core::CombatIntentQueueComponent& intents,
    Engine::Core::EntityID commander_id,
    int owner) -> bool {
  return m_strike.dispatch_pending(
      {.world = world,
       .commander_id = commander_id,
       .local_owner_id = owner,
       .view_yaw = m_view_yaw,
       .move_right_axis = m_locomotion.move_right_axis(),
       .move_forward_axis = m_locomotion.move_forward_axis(),
       .commander_position = position_of(body.transform)},
      m_targeting,
      intents,
      {.feedback = m_feedback, .probe = m_latency_probe});
}

void CommanderRuntime::advance_swing(const CommanderHandles& body,
                                     float look_delta_x,
                                     float dt) {
  auto const& tick = m_input_port.tick();
  m_strike.advance_melee(body.entity,
                         {.aim_delta_x = look_delta_x,
                          .aim_delta_y = m_view_pitch - m_previous_pitch,
                          .view_pitch = m_view_pitch,
                          .move_right_axis = m_locomotion.move_right_axis(),
                          .move_forward_axis = m_locomotion.move_forward_axis(),
                          .primary_held = tick.primary_held,
                          .guard_held = tick.guard_held,
                          .dt = dt});
}

auto CommanderRuntime::advance_strike(Engine::Core::World& world,
                                      const CommanderHandles& body,
                                      const TickFacts& facts,
                                      Engine::Core::RpgCommanderAimComponent* aim,
                                      Engine::Core::EntityID commander_id,
                                      int owner,
                                      float dt) -> std::optional<QueueOutcome> {
  m_camera_push += CommanderStrike::take_impact(body.entity);
  m_strike.advance_hold_timers(m_input_port.tick().primary_held, dt);

  QueueOutcome queue;
  queue.intents = CommanderStrike::open_queue(body.entity, dt);
  queue.dodge_grace_remaining = CommanderDefence::advance_dodge_grace(body.entity, dt);

  bool const waiting_for_release = aim != nullptr && aim->relaxed_from_overhold;
  bool const rolling = m_locomotion.rolling();
  bool const body_can_take_input =
      !rolling && !m_abilities.rushing() && !waiting_for_release;
  float const time_to_attack =
      rolling ? m_locomotion.dodge_timer() : m_abilities.rush_remaining();

  if (queue.intents != nullptr && !waiting_for_release &&
      time_to_attack <= k_commander_movement_buffer_seconds) {
    queue_pressed_intents(body, *queue.intents, aim);
  }
  m_input_port.settle_primary_press();

  if (queue.intents != nullptr && !queue.intents->empty() && body_can_take_input &&
      !dispatch_front_intent(world, body, *queue.intents, commander_id, owner)) {
    return std::nullopt;
  }

  advance_swing(body, facts.look_delta_x, dt);
  return queue;
}

void CommanderRuntime::advance_targeting(Engine::Core::World& world,
                                         const CommanderHandles& body,
                                         Engine::Core::RpgCommanderAimComponent* aim,
                                         Engine::Core::EntityID commander_id,
                                         int owner,
                                         float dt) {
  auto const aim_candidate_id = m_targeting.resolve_aim_candidate(
      world, body.entity, commander_id, owner, aim, m_view_yaw);

  m_camera_push +=
      m_defence.observe_blow(body.entity, commander_id, body.transform, m_feedback);
  m_targeting.publish_targets(body.entity, aim_candidate_id, dt);
}

void CommanderRuntime::record_trace(const CommanderHandles& body,
                                    const TickFacts& facts,
                                    const MotionOutcome& motion,
                                    const QueueOutcome& queue,
                                    float traced_stamina,
                                    float dt) {
  auto const& tick = m_input_port.tick();
  record_tick_trace(m_trace,
                    body.entity,
                    dt,
                    {.edges = m_input_port.edges(),
                     .frame_index = m_input_port.tick().sequence,
                     .forward_axis = motion.forward_axis,
                     .right_axis = motion.right_axis,
                     .run_held = tick.run,
                     .primary_held = tick.primary_held,
                     .guard_held = tick.guard_held,
                     .primary_held_duration = m_strike.primary_held_duration(),
                     .view_yaw = m_view_yaw,
                     .view_pitch = m_view_pitch,
                     .look_delta_yaw = -facts.look_delta_x,
                     .previous_view_pitch = m_previous_pitch},
                    {.transform = body.transform,
                     .direct_control = body.commander_data != nullptr &&
                                       body.commander_data->fpv_controlled,
                     .report = motion.report,
                     .previous_position = motion.previous_position,
                     .smoothed_speed = m_locomotion.planar_speed(),
                     .grounded = !motion.jump_active,
                     .dt = dt,
                     .pose = {},
                     .camera = {}},
                    {.action = facts.active_action,
                     .intents = queue.intents,
                     .dodge_state = m_locomotion.dodge_state(),
                     .dodge_timer = m_locomotion.dodge_timer(),
                     .dodge_grace_remaining = queue.dodge_grace_remaining,
                     .locked_target_id = m_targeting.locked_id(),
                     .locked_target_slot = m_targeting.locked_slot(),
                     .soft_target_id = m_targeting.soft_id(),
                     .soft_target_slot = m_targeting.soft_slot(),
                     .stamina = traced_stamina,
                     .health = body.unit.health});
}

auto CommanderRuntime::resolve_handles(Engine::Core::Entity& commander,
                                       Engine::Core::TransformComponent& transform,
                                       Engine::Core::UnitComponent& unit)
    -> CommanderHandles {
  auto* movement = commander.get_component<Engine::Core::MovementComponent>();
  if (movement == nullptr) {
    movement = commander.add_component<Engine::Core::MovementComponent>();
  }
  return {commander,
          transform,
          unit,
          commander.get_component<Engine::Core::CommanderComponent>(),
          movement};
}

auto CommanderRuntime::squared_up(const TickFacts& facts) const -> bool {
  auto const& tick = m_input_port.tick();
  return tick.primary_held || tick.guard_held || facts.drawing_bow ||
         facts.attack_animation_active || m_targeting.locked_id() != 0;
}

auto CommanderRuntime::read_tick_facts(const Engine::Core::World& world,
                                       const Engine::Core::Entity& commander)
    -> TickFacts {
  auto const* aim_state =
      commander.get_component<Engine::Core::RpgCommanderAimComponent>();
  auto const* active_action =
      commander.get_component<Engine::Core::RpgCommanderActionComponent>();
  auto const* stagger =
      world.try_get<Engine::Core::StaggerComponent>(commander.get_id());
  return {.active_action = active_action,
          .attack_animation_active =
              active_action != nullptr && active_action->action_running,
          .drawing_bow = aim_state != nullptr && aim_state->is_drawing(),
          .stagger_remaining =
              stagger != nullptr ? std::max(0.0F, stagger->remaining) : 0.0F};
}

auto CommanderRuntime::advance_combat(Engine::Core::World& world,
                                      const CommanderHandles& body,
                                      const TickFacts& facts,
                                      const MotionOutcome& motion,
                                      Engine::Core::EntityID commander_id,
                                      int owner,
                                      float dt) -> bool {
  auto const sync = sync_direct_control(body, motion);
  m_defence.apply_guard(body.entity,
                        {.guard_held = m_input_port.tick().guard_held,
                         .dodging = m_locomotion.dodge_state() != DodgeState::None,
                         .airborne = motion.jump_active,
                         .staggered = facts.staggered(),
                         .dt = dt},
                        m_latency_probe);
  if (motion.report.source == CommanderDisplacementSource::Climb) {
    if (m_trace_enabled) {
      record_trace(body, facts, motion, {}, sync.traced_stamina, dt);
    }
    return true;
  }
  activate_abilities(world, body, facts, commander_id, owner);

  auto const queue =
      advance_strike(world, body, facts, sync.aim, commander_id, owner, dt);
  if (!queue.has_value()) {
    return false;
  }
  advance_targeting(world, body, sync.aim, commander_id, owner, dt);
  if (m_latency_probe != nullptr) {
    m_latency_probe->note_simulation_response();
  }
  if (m_trace_enabled) {
    record_trace(body, facts, motion, *queue, sync.traced_stamina, dt);
  }
  m_previous_yaw = m_view_yaw;
  m_previous_pitch = m_view_pitch;
  return true;
}

auto CommanderRuntime::advance(Engine::Core::World& world,
                               Engine::Core::EntityID commander_id,
                               int owner,
                               const Game::Command::CommanderInputFrame& frame,
                               float dt) -> bool {
  auto* commander = controlled_commander(world, commander_id, owner);
  if (commander == nullptr) {
    return false;
  }
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  auto* unit = commander->get_component<Engine::Core::UnitComponent>();
  if (transform == nullptr || unit == nullptr) {
    return false;
  }

  if (std::exchange(m_cancel_held_draw, false)) {
    cancel_held_bow_draw(*commander);
  }
  set_view(frame.view_yaw, frame.view_pitch);
  m_camera_fov = frame.camera_fov;
  m_input_port.apply_snapshot(CommanderInputSnapshot::from_record(frame));
  m_tick_aim_ray.reset();
  if (frame.held(Game::Command::CommanderInputFrame::HasAimRay)) {
    m_tick_aim_ray = std::make_pair(frame.aim_origin, frame.aim_forward);
  }
  m_camera_push = {};
  auto const body = resolve_handles(*commander, *transform, *unit);
  auto facts = read_tick_facts(world, *commander);

  if (body.commander_data != nullptr && body.commander_data->flag_rally_in_progress &&
      !body.commander_data->fpv_controlled) {
    return hold_for_rally(body, dt);
  }
  m_rally_view_valid = false;

  if (body.movement != nullptr) {
    body.movement->stop();
    body.movement->set_rest_position(transform->position.x, transform->position.z);
  }

  steer_view(world, *commander, dt);
  // A tracking camera mustn't drag the sword or lean the shield. Unlocked
  // keyboard turns are intentional, just like mouse movement.
  facts.look_delta_x = rightward_look_delta(
      m_targeting.locked_id() != 0 ? frame.view_yaw : m_view_yaw, m_previous_yaw);
  m_motor.bind_world(&world);
  auto const motion = advance_motion(world, body, facts, dt);
  face_body(body, facts, motion, dt);
  return advance_combat(world, body, facts, motion, commander_id, owner, dt);
}

} // namespace Game::Commander
