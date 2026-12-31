#include "game/commander/commander_locomotion.h"

#include <algorithm>
#include <cmath>

#include "game/audio/cue_ids.h"
#include "game/commander/commander_heading.h"
#include "game/commander/commander_traversal.h"
#include "game/core/component.h"
#include "game/core/fighter_cue.h"
#include "game/core/ford_rules.h"
#include "game/systems/combat_actions/commander_combo.h"
#include "game/systems/combat_actions/commander_defense_timeline.h"
#include "game/systems/combat_system/commander_signature_effects.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/rpg_combat_system/body_wounds.h"
#include "game/systems/run_stamina.h"

namespace Game::Commander {

namespace {

constexpr float k_jump_push_off_speed = 2.0F;

// His feet keep to the slope under him, and take a step or a kerb at this speed
// and a little more the faster he goes. A drop deeper than the ledge is a fall.
constexpr float k_slope_give = 1.2F;
constexpr float k_step_grade = 0.35F;
constexpr float k_settle_speed = 1.6F;
constexpr float k_ledge_height = 0.12F;
constexpr float k_audible_landing_speed = 1.5F;

// A dodge is a leap. He springs off the ground, turns over once in the air and
// lands still going the way he was moving. Off a run he clears more ground, stays
// up longer and pays more breath for it.
struct DodgeLeap {
  float seconds;
  float reach;
  float stamina;
};
constexpr DodgeLeap k_standing_leap{
    .seconds = Game::Systems::CombatActions::k_commander_dodge_timeline.roll_seconds,
    .reach = Game::Systems::CombatActions::k_standing_leap_metres,
    .stamina = Engine::Core::CombatStateComponent::k_stamina_cost_dodge};
constexpr DodgeLeap k_running_leap{
    .seconds = 0.62F,
    .reach = 3.9F,
    .stamina = Engine::Core::CombatStateComponent::k_stamina_cost_running_dodge};

// Coming down harder than this he takes the weight of it over his shoulder, if
// he is still going somewhere.
constexpr float k_tumble_impact = 6.0F;
constexpr float k_tumble_pace = 2.0F;
constexpr float k_tumble_seconds = 0.56F;

constexpr float k_fpv_walk_speed_scale = 1.25F;
constexpr float k_fpv_backpedal_speed_scale = 0.72F;
constexpr float k_fpv_strafe_speed_scale = 0.86F;
constexpr float k_drawn_bow_move_scale = 0.55F;
constexpr float k_blow_holds_him = 0.85F;
constexpr float k_commander_rest_speed = 0.05F;
constexpr float k_accepted_speed_follow_rate = 8.0F;

auto directional_speed_scale(int forward_axis, int right_axis) -> float {
  if (forward_axis < 0) {
    return k_fpv_backpedal_speed_scale;
  }
  if (forward_axis == 0 && right_axis != 0) {
    return k_fpv_strafe_speed_scale;
  }
  return 1.0F;
}

auto can_pay_movement_action(Engine::Core::Entity& entity, float cost) -> bool {
  auto const* stamina = Game::Systems::ensure_run_stamina(entity);
  return stamina != nullptr && stamina->stamina >= cost;
}

struct WalkPlan {
  float speed{0.0F};
  bool running{false};
  QVector3D direction{0.0F, 0.0F, 0.0F};
};

auto slope_steepness(float grade) -> float {
  return std::clamp((grade - k_commander_slope_easy_grade) /
                        (k_commander_slope_hard_grade - k_commander_slope_easy_grade),
                    0.0F,
                    1.0F);
}

auto slope_speed_scale(const MotionTickInput& input,
                       const QVector3D& direction) -> float {
  return pace_on_slope(direction, input.slope_grade, input.slope_downhill);
}

// Nobody rests on a steep face, and one too steep to climb carries him down
// even while he pushes against it.
auto slides_down(const MotionTickInput& input, const WalkPlan& plan) -> bool {
  if (input.jump_active || input.holds_footing ||
      input.slope_grade < k_commander_slope_slide_grade) {
    return false;
  }
  return plan.speed <= 0.0F ||
         (input.slope_too_steep &&
          QVector3D::dotProduct(plan.direction, input.slope_downhill) < -0.35F);
}

auto plan_walk(const CommanderHandles& body,
               const MotionTickInput& input,
               QVector3D& move) -> WalkPlan {
  WalkPlan plan;
  if (input.rush_step) {
    move = input.rush_step->normalized();
    plan.direction = move;
    plan.running = true;
    if (input.dt > 0.0F) {
      plan.speed = (input.rush_step->length() / input.dt) *
                   Game::Systems::FordRules::speed_multiplier(input.wading) *
                   slope_speed_scale(input, move);
    }
    return plan;
  }
  if (move.lengthSquared() <= 0.0001F) {
    return plan;
  }
  move.normalize();
  plan.direction = move;
  float speed = std::max(0.1F, body.unit.speed) * k_fpv_walk_speed_scale *
                Game::Systems::RpgCombat::wound_penalty(body.entity,
                                                        Engine::Core::BodyRegion::Legs);

  auto const* stamina = Game::Systems::ensure_run_stamina(body.entity);
  plan.running = input.run_held && !input.drawing_bow && stamina != nullptr &&
                 Game::Systems::FordRules::can_run(input.wading) &&
                 (stamina->is_running || stamina->can_start_running());
  if (plan.running) {
    speed *= Engine::Core::StaminaComponent::k_run_speed_multiplier;
  }
  if (input.drawing_bow) {
    speed *= k_drawn_bow_move_scale;
  }
  if (input.squared_up) {
    speed *= directional_speed_scale(input.forward_axis, input.right_axis);
  }
  speed *= Game::Systems::FordRules::speed_multiplier(input.wading);
  speed *= slope_speed_scale(input, move);
  if (!input.jump_active) {
    // His weight is in the blow. The step it takes him into carries him, not his
    // stride.
    speed *= 1.0F - (k_blow_holds_him * input.planted);
  }
  plan.speed = speed;
  return plan;
}

} // namespace

auto pace_on_slope(const QVector3D& way,
                   float grade,
                   const QVector3D& downhill) -> float {
  float const climb = -QVector3D::dotProduct(way, downhill);
  if (climb <= 0.0F) {
    // Downhill he covers the same ground; seen from above it is less.
    float const fall = climb * grade;
    return 1.0F / std::sqrt(1.0F + (fall * fall));
  }
  return 1.0F - (k_commander_slope_uphill_cost * climb * slope_steepness(grade));
}

auto CommanderLocomotion::move_basis(
    float view_yaw,
    int forward_axis,
    int right_axis,
    const Engine::Core::TransformComponent& transform,
    const std::optional<QVector3D>& lock_target_position) -> MoveBasis {
  const float yaw_rad = view_yaw * k_degrees_to_radians;
  QVector3D forward(std::sin(yaw_rad), 0.0F, std::cos(yaw_rad));
  if (lock_target_position.has_value()) {
    QVector3D const to_target(lock_target_position->x() - transform.position.x,
                              0.0F,
                              lock_target_position->z() - transform.position.z);
    if (to_target.lengthSquared() > k_lock_minimum_distance * k_lock_minimum_distance) {
      forward = to_target.normalized();
    }
  }

  const QVector3D right(-forward.z(), 0.0F, forward.x());
  return {.forward = forward,
          .move = forward * static_cast<float>(forward_axis) +
                  right * static_cast<float>(right_axis)};
}

auto CommanderLocomotion::airborne(const CommanderHandles& body) -> bool {
  return body.commander_data != nullptr && body.commander_data->jump_active;
}

auto CommanderLocomotion::flight_heading() const -> QVector3D {
  return planar_speed() > 1.2F ? m_planar_velocity : QVector3D();
}

auto CommanderLocomotion::busy_seconds(const CommanderHandles& body) const -> float {
  constexpr float k_until_he_stands = 0.01F;
  float remaining = 0.0F;
  if (airborne(body)) {
    float const velocity = body.commander_data->airborne_velocity;
    float const height = body.commander_data->air_clearance;
    float const gravity = velocity < -k_commander_jump_speed_mps
                              ? k_commander_fall_gravity_mps2
                              : k_commander_gravity_mps2;
    remaining =
        std::max(k_until_he_stands,
                 (velocity + std::sqrt((velocity * velocity) +
                                       (2.0F * gravity * std::max(0.0F, height)))) /
                     gravity);
  }
  if (rolling()) {
    remaining = std::max(
        remaining,
        std::max(0.0F, m_dodge_timer) +
            Game::Systems::CombatActions::k_commander_dodge_timeline.recovery_seconds);
  } else if (m_dodge_state == DodgeState::Recovering) {
    remaining = std::max({remaining, m_dodge_timer, k_until_he_stands});
  }
  return remaining;
}

auto CommanderLocomotion::running_start(const CommanderHandles& body) const -> bool {
  return body.commander_data && body.commander_data->fpv_controlled && m_move_running &&
         planar_speed() > body.unit.speed * k_fpv_walk_speed_scale;
}

auto CommanderLocomotion::full_run_speed(const CommanderHandles& body) -> float {
  return std::max(0.1F, body.unit.speed) * k_fpv_walk_speed_scale *
         Engine::Core::StaminaComponent::k_run_speed_multiplier;
}

auto CommanderLocomotion::takeoff_speed(const CommanderHandles& body) const -> float {
  float const launch =
      running_start(body) ? k_running_takeoff_mps : k_commander_jump_speed_mps;
  return launch + std::max(0.0F, body.commander_data->airborne_velocity);
}

void CommanderLocomotion::take_hold(const CommanderHandles& body,
                                    const Traversal::Climb& hold) {
  auto& data = *body.commander_data;
  auto* climb =
      body.entity.registry()->emplace<Traversal::Climb>(body.entity.get_id(), hold);
  climb->arrival = m_planar_velocity;
  if (data.jump_active) {
    climb->arrival.setY(data.airborne_velocity);
  }
  begin_flight(data, 0.0F);
  m_planar_velocity = {};
  m_edge_grace = 0.0F;
  m_jump_followup_pending = false;
}

void CommanderLocomotion::leave_hold(const CommanderHandles& body,
                                     const QVector3D& velocity) {
  body.entity.registry()->remove<Traversal::Climb>(body.entity.get_id());
  begin_flight(*body.commander_data, velocity.y());
  body.commander_data->air_clearance = body.commander_data->jump_height_offset;
  m_planar_velocity = QVector3D(velocity.x(), 0.0F, velocity.z());
}

namespace {

// He is heard where he comes down, and raises dust if he comes down hard.
void touch_down(const CommanderHandles& body, float height) {
  constexpr float k_raises_dust = 0.35F;
  publish_cue(body.entity, Game::Audio::Cue::k_combat_land);
  float const force = body.commander_data->landing_left / k_landing_seconds;
  if (force < k_raises_dust) {
    return;
  }
  Game::Systems::Combat::add_burst(
      body.entity,
      {.x = body.transform.position.x,
       .y = height,
       .z = body.transform.position.z,
       .intensity = force,
       .form = Engine::Core::CommanderSignatureForm::Landing});
}

} // namespace

auto CommanderLocomotion::settle_feet(const CommanderHandles& body,
                                      const FeetTickInput& input) -> float {
  auto* data = body.commander_data;
  if (data == nullptr || input.dt <= 0.0F) {
    return 0.0F;
  }
  float impact = 0.0F;
  float const pace = input.travelled / input.dt;
  float const reach =
      (k_settle_speed + ((k_step_grade + (k_slope_give * input.grade)) * pace)) *
      input.dt;
  float const drop = input.feet_before - input.support;
  if (!data->jump_active && drop > reach + k_ledge_height) {
    data->jump_active = true;
    data->airborne_velocity = std::min(data->airborne_velocity, 0.0F);
  }

  float feet = input.feet_before;
  if (data->jump_active) {
    bool const audible =
        data->dive_attack_active || data->airborne_velocity < -k_audible_landing_speed;
    float const falling = -data->airborne_velocity;
    feet = fly(*data, input.feet_before, input.support, input.dt, input.highest);
    if (!data->jump_active) {
      // A ledge he comes down against takes him up at the pace of a step instead of
      // all at once.
      feet = std::min(feet, input.feet_before + reach);
      impact = std::max(0.0F, falling);
    }
    if (!data->jump_active && audible) {
      touch_down(body, input.support);
    }
  } else {
    feet = std::min(feet + std::clamp(-drop, -reach, reach), input.highest);
    data->airborne_velocity = (feet - input.feet_before) / input.dt;
  }

  // A fast approach or a landing can reach a tread before the eased pose.
  // The ballistic arc still owns take-off and the instant of touchdown.
  feet = std::max(feet, input.floor);
  data->jump_height_offset = feet - input.ground;
  if (std::abs(data->jump_height_offset) < k_contact_skin) {
    data->jump_height_offset = 0.0F;
  }
  return impact;
}

void CommanderLocomotion::roll_out(const CommanderHandles& body,
                                   float impact,
                                   const QVector3D& steering) {
  if (impact < k_tumble_impact || m_dodge_state != DodgeState::None ||
      QVector3D::dotProduct(steering.normalized(), m_planar_velocity.normalized()) <
          0.5F) {
    return;
  }
  tumble(body);
}

void CommanderLocomotion::tumble(const CommanderHandles& body) {
  if (planar_speed() < k_tumble_pace) {
    return;
  }
  m_dodge_direction = m_planar_velocity.normalized();
  m_dodge_state = DodgeState::Tumbling;
  m_dodge_span = m_dodge_timer = k_tumble_seconds;
  m_dodge_reach = Engine::Core::climb_reach(Animation::TraversalMove::Tumble,
                                            body.transform.scale.y);
  publish_cue(body.entity, Game::Audio::Cue::k_combat_dodge);
}

auto CommanderLocomotion::advance_jump(const CommanderHandles& body,
                                       const JumpTickInput& input) -> JumpTickResult {
  auto* data = body.commander_data;
  if (data == nullptr || (!input.jump_pressed && !input.hold && !input.leap)) {
    return {.active = airborne(body)};
  }
  auto* registry = body.entity.registry();
  auto const id = body.entity.get_id();
  auto const* combo = Game::Systems::CombatActions::combo_source(
      *data, registry->try_get<Engine::Core::RpgCommanderActionComponent>(id));
  bool const goes_on_with_a_blow =
      combo != nullptr &&
      combo->next_jump != Game::Systems::CombatActions::CombatActionId::None;
  auto const* combat_state = registry->try_get<Engine::Core::CombatStateComponent>(id);
  bool const attacking =
      input.primary_held ||
      (combat_state != nullptr &&
       combat_state->animation_state != Engine::Core::CombatAnimationState::Idle);
  bool const busy = m_dodge_state != DodgeState::None || input.guard_held ||
                    input.ability_requested || input.staggered ||
                    (attacking && !goes_on_with_a_blow);
  bool const hands_free = !busy && !attacking && !goes_on_with_a_blow;
  bool const climbs = input.hold != nullptr && hands_free && !data->dive_attack_active;
  bool const leaps = input.leap.has_value() && hands_free;
  if (!input.jump_pressed && !climbs && !leaps) {
    return {.active = airborne(body)};
  }
  bool const was_airborne = airborne(body);
  bool const has_footing = !was_airborne || m_edge_grace > 0.0F;
  if (busy || (!climbs && (input.slipping || !has_footing))) {
    publish_cue(body.entity, Game::Audio::Cue::k_combat_ability_refused);
    return {.active = was_airborne, .edge = EdgeOutcome::Refused};
  }
  // A leap takes breath. Going up a wall on his hands takes none, so one wall
  // can always follow another.
  float const cost =
      climbs ? 0.0F : Engine::Core::CombatStateComponent::k_stamina_cost_jump;
  auto* stamina = Game::Systems::ensure_run_stamina(body.entity);
  if (!stamina || stamina->stamina < cost) {
    return {.active = was_airborne,
            .edge = input.jump_pressed ? EdgeOutcome::Exhausted : EdgeOutcome::None};
  }
  if (climbs) {
    take_hold(body, *input.hold);
  } else {
    begin_flight(*data, leaps ? input.leap->y() : takeoff_speed(body));
    if (leaps) {
      m_planar_velocity = {input.leap->x(), 0.0F, input.leap->z()};
    }
    m_edge_grace = 0.0F;
    m_jump_followup_pending = goes_on_with_a_blow;
  }
  stamina->spend(cost);
  if (!climbs || !was_airborne) {
    publish_cue(body.entity, Game::Audio::Cue::k_combat_jump);
  }
  return {.active = true,
          .edge = input.jump_pressed ? EdgeOutcome::Consumed : EdgeOutcome::None};
}

auto CommanderLocomotion::try_start_dodge(const CommanderHandles& body,
                                          const DodgeStartInput& input,
                                          CommanderLatencyProbe* probe) -> EdgeOutcome {
  if (!input.pressed) {
    return EdgeOutcome::None;
  }
  if (input.staggered || m_dodge_state != DodgeState::None || airborne(body) ||
      !body_allows_now(body.entity).accepts_dodge) {
    publish_cue(body.entity, Game::Audio::Cue::k_combat_ability_refused);
    return EdgeOutcome::Refused;
  }
  // A running start makes the long leap, when there is breath left to pay for
  // it. Short of that he still gets the short one.
  bool const from_a_run = m_move_running && input.move.lengthSquared() > 0.0001F &&
                          can_pay_movement_action(body.entity, k_running_leap.stamina);
  const DodgeLeap& leap = from_a_run ? k_running_leap : k_standing_leap;
  if (!can_pay_movement_action(body.entity, leap.stamina)) {
    return EdgeOutcome::Exhausted;
  }

  cancel_current_attack(body.entity);
  m_dodge_direction = input.resolved_direction();
  m_dodge_state = DodgeState::Rolling;
  if (probe != nullptr) {
    probe->note_dodge_start();
    probe->note_pose_response();
  }
  publish_cue(body.entity, Game::Audio::Cue::k_combat_dodge);
  m_dodge_span = leap.seconds;
  m_dodge_reach = leap.reach;
  m_dodge_timer = m_dodge_span;
  if (auto* rpg = body.entity.get_component<Engine::Core::RpgHealthComponent>()) {
    rpg->dodge_grace_remaining =
        Game::Systems::CombatActions::k_commander_dodge_timeline.invulnerable_seconds();
    rpg->dodge_dir_x = m_dodge_direction.x();
    rpg->dodge_dir_z = m_dodge_direction.z();
  }

  if (auto* stamina = body.entity.get_component<Engine::Core::StaminaComponent>()) {
    stamina->spend(leap.stamina);
  }
  return EdgeOutcome::Consumed;
}

void CommanderLocomotion::roll(const CommanderHandles& body,
                               CommanderMotor& motor,
                               const MotionTickInput& input,
                               MotorReport& report) {
  float const dt = input.dt;
  auto& transform = body.transform;
  float const roll_seconds = std::max(m_dodge_span, 0.05F);
  float const phase_before =
      1.0F - std::clamp(m_dodge_timer / roll_seconds, 0.0F, 1.0F);
  m_dodge_timer -= dt;
  float const phase = 1.0F - std::clamp(m_dodge_timer / roll_seconds, 0.0F, 1.0F);
  float const travelled = Game::Systems::CombatActions::leap_travelled(phase);
  float const travel =
      m_dodge_reach * Game::Systems::FordRules::speed_multiplier(input.wading) *
      (travelled - Game::Systems::CombatActions::leap_travelled(phase_before));
  report.dodge_pose_active = m_dodge_state == DodgeState::Rolling;
  // On the ground his hands and back stay where he puts them down.
  report.dodge_pose_phase = report.dodge_pose_active ? phase : travelled;
  const float speed = dt > 0.0F ? travel / dt : 0.0F;
  const float nx = transform.position.x + m_dodge_direction.x() * travel;
  const float nz = transform.position.z + m_dodge_direction.z() * travel;
  auto const step = motor.advance(body.entity,
                                  transform,
                                  {.from = position_of(transform),
                                   .to = QVector3D(nx, transform.position.y, nz),
                                   .source = CommanderDisplacementSource::DodgeRoll,
                                   .airborne = false,
                                   .dt = dt});
  report.source = step.source;
  report.requested_speed = speed;
  report.blocked = step.blocked;
  report.slid = step.slid;

  m_planar_velocity = QVector3D(step.velocity.x(), 0.0F, step.velocity.z());
  if (body.movement != nullptr) {
    body.movement->set_manual_velocity(m_planar_velocity.x(), m_planar_velocity.z());
  }
  report.velocity = m_planar_velocity;
  report.actual_speed = report.velocity.length();

  report.running = false;

  if (m_dodge_timer <= 0.0F) {
    m_dodge_state = DodgeState::Recovering;
    m_dodge_timer =
        Game::Systems::CombatActions::k_commander_dodge_timeline.recovery_seconds;
    if (auto* rpg = body.entity.get_component<Engine::Core::RpgHealthComponent>()) {
      rpg->dodge_grace_remaining = 0.0F;
    }
  }
}

void CommanderLocomotion::accelerate_toward(const QVector3D& desired_velocity,
                                            float target_speed,
                                            float dt) {
  QVector3D const velocity_delta = desired_velocity - m_planar_velocity;
  float const velocity_delta_length = velocity_delta.length();
  // Keeping his heading and only slowing is a change of gait, not a stop.
  float const heading = QVector3D::dotProduct(desired_velocity, m_planar_velocity);
  bool const easing_down = target_speed > 0.0F &&
                           m_planar_velocity.length() > target_speed &&
                           heading > 0.95F * target_speed * m_planar_velocity.length();
  float const acceleration_limit =
      (easing_down           ? k_commander_ease_to_walk_mps2
       : target_speed > 0.0F ? k_commander_ground_acceleration_mps2
                             : k_commander_ground_deceleration_mps2) *
      std::max(dt, 0.0F);
  if (velocity_delta_length <= acceleration_limit || velocity_delta_length <= 1.0e-5F) {
    m_planar_velocity = desired_velocity;
  } else {
    m_planar_velocity += velocity_delta * (acceleration_limit / velocity_delta_length);
  }
  if (target_speed <= 0.0F && m_planar_velocity.length() < k_commander_rest_speed) {
    m_planar_velocity = QVector3D(0.0F, 0.0F, 0.0F);
  }
}

void CommanderLocomotion::steer_airborne(const QVector3D& desired_velocity,
                                         float target_speed,
                                         float dt) {

  if (target_speed <= 0.0F) {
    return;
  }
  QVector3D const velocity_delta = desired_velocity - m_planar_velocity;
  float const velocity_delta_length = velocity_delta.length();
  float const acceleration_limit =
      k_commander_air_acceleration_mps2 * std::max(dt, 0.0F);
  if (velocity_delta_length <= acceleration_limit) {
    m_planar_velocity = desired_velocity;
  } else {
    m_planar_velocity += velocity_delta * (acceleration_limit / velocity_delta_length);
  }
}

auto CommanderLocomotion::walk_source(const MotionTickInput& input) const
    -> CommanderDisplacementSource {
  if (input.rush_step) {
    return CommanderDisplacementSource::VanguardRush;
  }
  if (input.jump_active) {
    return CommanderDisplacementSource::Airborne;
  }
  return m_dodge_state == DodgeState::Recovering
             ? CommanderDisplacementSource::DodgeRecover
             : CommanderDisplacementSource::Walk;
}

void CommanderLocomotion::walk(const CommanderHandles& body,
                               CommanderMotor& motor,
                               const MotionTickInput& input,
                               MotorReport& report) {
  auto plan = plan_walk(body, input, report.move);
  if (slides_down(input, plan)) {
    plan.direction = input.slope_downhill;
    plan.speed = k_commander_slope_slide_speed;
    report.move = input.slope_downhill;
  }
  if (input.rush_step) {
    m_planar_velocity = plan.direction * plan.speed;
    report.source = CommanderDisplacementSource::VanguardRush;
  } else if (input.jump_active) {
    // A direction pressed with jump gets a push from the ground. Carry a
    // running start through take-off and leave mid-air steering unchanged.
    if (input.jump_started && plan.speed > 0.0F) {
      float const speed = std::min(plan.speed, k_jump_push_off_speed);
      float const boost = speed - m_planar_velocity.length();
      if (boost > 0.0F) {
        m_planar_velocity += plan.direction * boost;
      }
    }
    if (input.jump_started) {
      m_planar_velocity *= input.air_speed_share;
    }
    // He cannot run on air. He keeps the pace he took off with, or holds it back to
    // land, and one who went straight up can still drift.
    float const pace = std::max(m_planar_velocity.length(),
                                std::min(plan.speed, k_jump_push_off_speed));
    steer_airborne(
        plan.direction * (pace * input.air_speed_share), plan.speed, input.dt);
  } else {
    accelerate_toward(plan.direction * plan.speed, plan.speed, input.dt);
  }
  report.requested_speed = plan.speed;
  travel(body,
         motor,
         {.wish = input.jump_active ? QVector3D()
                                    : plan.direction * (plan.speed * input.dt),
          .source = walk_source(input),
          .airborne = input.jump_active,
          .running = plan.running,
          .dt = input.dt},
         report);
  if (input.rush_step) {
    // A burst has a fixed travel budget. Its last sample mustn't turn
    // into another couple of metres of coasting on the next walking tick.
    m_planar_velocity = {};
  }
}

void CommanderLocomotion::travel(const CommanderHandles& body,
                                 CommanderMotor& motor,
                                 const TravelInput& input,
                                 MotorReport& report) {
  auto const from = position_of(body.transform);
  if (m_planar_velocity.length() <= 0.01F) {
    if (body.movement != nullptr) {
      body.movement->set_manual_velocity(0.0F, 0.0F);
    }
    (void)motor.advance(body.entity,
                        body.transform,
                        {.from = from,
                         .to = from,
                         .airborne = input.airborne,
                         .dt = input.dt,
                         .body = input.body});
    return;
  }
  auto const step = motor.advance(body.entity,
                                  body.transform,
                                  {.from = from,
                                   .to = from + (m_planar_velocity * input.dt),
                                   .wish = input.wish,
                                   .source = input.source,
                                   .airborne = input.airborne,
                                   .dt = input.dt,
                                   .body = input.body});
  report.source = step.source;
  report.blocked = step.blocked;
  report.slid = step.slid;
  m_planar_velocity = step.velocity;
  if (body.movement != nullptr) {
    body.movement->set_manual_velocity(step.velocity.x(), step.velocity.z());
  }
  report.velocity = step.velocity;
  report.actual_speed = report.velocity.length();
  report.running = step.moved && input.running;
}

auto CommanderLocomotion::advance_motion(const CommanderHandles& body,
                                         CommanderMotor& motor,
                                         const MotionTickInput& input) -> MotorReport {
  MotorReport report;
  report.move = input.move;

  bool const tumbling = m_dodge_state == DodgeState::Tumbling;
  if (rolling()) {
    roll(body, motor, input, report);
  } else {
    // His legs are his own the moment they land, and carry on at the speed of
    // the leap. Only his next action waits for him to gather himself.
    walk(body, motor, input, report);
    m_dodge_timer = std::max(0.0F, m_dodge_timer - input.dt);
    if (m_dodge_timer <= 0.0F) {
      m_dodge_state = DodgeState::None;
    }
  }

  if (body.commander_data != nullptr) {
    body.commander_data->dodge_active = report.dodge_pose_active;
    body.commander_data->tumbling = tumbling;
    body.commander_data->dodge_phase = report.dodge_pose_phase;
    body.commander_data->dodge_dir_x = m_dodge_direction.x();
    body.commander_data->dodge_dir_z = m_dodge_direction.z();
  }
  return report;
}

void CommanderLocomotion::commit_motion(const MotorReport& report,
                                        int forward_axis,
                                        int right_axis,
                                        float dt) {
  m_move_speed = report.actual_speed;
  m_accepted_speed_smooth +=
      (report.actual_speed - m_accepted_speed_smooth) *
      (1.0F - std::exp(-k_accepted_speed_follow_rate * std::max(dt, 0.0F)));
  m_move_right_axis = right_axis;
  m_move_forward_axis = forward_axis;
  m_move_running = report.running;
}

void CommanderLocomotion::publish_fpv_motion(const CommanderHandles& body,
                                             const MotorReport& report) const {
  auto* cmd_comp = body.commander_data;
  if (cmd_comp == nullptr) {
    return;
  }
  cmd_comp->fpv_motion_vx = report.velocity.x();
  cmd_comp->fpv_motion_vz = report.velocity.z();

  cmd_comp->fpv_motion_requested =
      (report.requested_speed > 0.0F &&
       m_accepted_speed_smooth >
           Engine::Core::CommanderComponent::k_direct_control_gait_floor_speed *
               0.5F) ||
      m_planar_velocity.length() >
          Engine::Core::CommanderComponent::k_direct_control_gait_floor_speed;
}

auto CommanderLocomotion::engage_manual_motion(
    const CommanderHandles& body, CommanderLatencyProbe* probe) const -> float {
  auto* stamina = body.entity.get_component<Engine::Core::StaminaComponent>();
  if (body.movement != nullptr && m_move_speed > 0.05F) {
    Game::Systems::PlanarPoint const here{.x = body.transform.position.x,
                                          .z = body.transform.position.z};
    body.movement->walk_straight(here, here);
    if (probe != nullptr) {
      probe->note_movement_response();
      probe->note_pose_response();
    }
    if (stamina != nullptr) {
      stamina->run_requested = m_move_running;
    }
  } else if (stamina != nullptr) {
    stamina->run_requested = false;
  }
  return stamina != nullptr ? stamina->stamina : -1.0F;
}

void CommanderLocomotion::hold_for_rally() {
  release_input();
  m_planar_velocity = {};
  m_dodge_state = DodgeState::None;
  m_dodge_timer = 0.0F;
  m_jump_followup_pending = false;
}

void CommanderLocomotion::release_input() {
  m_wait_for_jump_release = false;
  m_edge_grace = 0.0F;
  m_move_right_axis = 0;
  m_move_forward_axis = 0;
  m_move_running = false;
  m_move_speed = 0.0F;
}

void CommanderLocomotion::reset() {
  hold_for_rally();
  m_accepted_speed_smooth = 0.0F;
  m_dodge_direction = QVector3D(0.0F, 0.0F, 1.0F);
}

} // namespace Game::Commander
