#include "game/commander/commander_lunge.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "game/commander/commander_heading.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/combat_action_definition.h"
#include "game/systems/duel_spacing.h"
#include "game/systems/rigid_bodies.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"

namespace Game::Commander {

namespace {

namespace Actions = Game::Systems::CombatActions;

constexpr float k_strike_body_overlap_radius = 0.16F;
constexpr float k_strike_recoil_share = 0.45F;
constexpr float k_strike_circle_share = 0.85F;
constexpr float k_strike_max_gap_close = 1.2F;

struct StrikeTarget {
  bool valid{false};
  float dir_x{0.0F};
  float dir_z{0.0F};
  float distance{0.0F};

  float stop_distance{0.0F};
  // It has a side to stop at, and is too big to be stepped round in a stroke.
  bool solid{false};
};

auto resolve_strike_target(Engine::Core::World& world,
                           const Engine::Core::Entity& commander,
                           const Engine::Core::RpgCommanderActionComponent& action,
                           const Engine::Core::TransformComponent& transform,
                           bool thrust) -> StrikeTarget {
  auto* target = world.get_entity(action.active_target_id);
  auto const* unit = target != nullptr
                         ? target->get_component<Engine::Core::UnitComponent>()
                         : nullptr;
  if (unit == nullptr || unit->health <= 0) {
    return {};
  }
  auto const sample = Game::Systems::RpgCombat::resolve_soldier_target(
      *target, action.active_target_soldier_slot);
  if (!sample || (action.active_target_soldier_slot !=
                      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot &&
                  sample->soldier_slot != action.active_target_soldier_slot)) {
    return {};
  }
  float const to_x = sample->position.x() - transform.position.x;
  float const to_z = sample->position.z() - transform.position.z;
  float const distance = std::hypot(to_x, to_z);
  if (distance <= 1.0e-4F) {
    return {};
  }
  float stop_distance = CommanderMotor::body_radius() + k_strike_body_overlap_radius;
  if (Game::Systems::DuelSpacing::is_duel_body(*target)) {
    stop_distance =
        Game::Systems::DuelSpacing::standoff_between(commander, *target).striking;
  } else if (thrust) {
    // A thrust has no sideways follow-through. Leave the point in front
    // of the selected soldier even when he is part of a moving formation.
    stop_distance =
        Game::Systems::DuelSpacing::standoff_between(commander, *target).preferred;
  }
  QVector3D const here(
      transform.position.x, transform.position.y, transform.position.z);
  float const clear = Game::Systems::first_rigid_body_intersection_fraction(
      &world, here, here + QVector3D(to_x, 0.0F, to_z), CommanderMotor::body_radius());
  stop_distance = std::max(stop_distance, distance * (1.0F - clear));
  return {.valid = true,
          .dir_x = to_x / distance,
          .dir_z = to_z / distance,
          .distance = distance,
          .stop_distance = stop_distance,
          .solid = clear < 1.0F};
}

auto target_yaw_of(const StrikeTarget& target) -> float {
  return std::atan2(target.dir_x, target.dir_z) * k_radians_to_degrees;
}

auto inside_cone(const Actions::TargetAssistProfile& assist, float angle) -> bool {
  return assist.cone_degrees <= 0.0F || std::abs(angle) <= assist.cone_degrees * 0.5F;
}

void steer_windup(StrikeCarry& carry,
                  const StrikeTarget& target,
                  const Actions::TargetAssistProfile& assist,
                  float view_yaw,
                  float windup_seconds,
                  float dt) {
  float const offset =
      target.valid ? signed_angle_delta(target_yaw_of(target), view_yaw) : 0.0F;
  float const limit = assist.maximum_turn_degrees;
  float const desired =
      inside_cone(assist, offset) ? std::clamp(offset, -limit, limit) : 0.0F;
  float const step = limit * dt / std::max(0.08F, windup_seconds);
  carry.aim_offset += std::clamp(desired - carry.aim_offset, -step, step);
}

auto strike_drive(float u, bool targeted) -> float {
  // Assisted strikes need their early closing speed to get the traced
  // weapon into reach before the contact window.
  if (targeted) {
    return u * (2.0F - u);
  }
  // Accelerate out of the windup, then brake into contact. Integrating a
  // trapezoidal speed profile keeps the authored distance at every tick rate.
  constexpr float push = 0.15F;
  constexpr float brake = 0.20F;
  constexpr float peak = 1.0F / (1.0F - 0.5F * (push + brake));
  if (u < push) {
    return peak * u * u / (2.0F * push);
  }
  if (u > 1.0F - brake) {
    float const remaining = 1.0F - u;
    return 1.0F - peak * remaining * remaining / (2.0F * brake);
  }
  return peak * (u - 0.5F * push);
}

struct LungeProgress {
  float before{0.0F};
  float advanced{0.0F};
  float recoil_advanced{0.0F};
};

auto lunge_progress(const Engine::Core::RpgCommanderActionComponent& action,
                    const Actions::MovementProfile& movement,
                    const Actions::CombatActionTiming& timing) -> LungeProgress {
  using State = Engine::Core::CombatAnimationState;
  bool const authored = movement.end_normalized > movement.start_normalized;
  Actions::ActionPhaseWindow const drive{
      State::Advance,
      authored ? movement.start_normalized : timing.windup,
      authored ? movement.end_normalized : timing.strike_end};
  auto const recoil = timing.window(State::Recover);
  float const now = action.normalized_action_time;
  float const previous = std::min(action.previous_normalized_action_time, now);
  bool const targeted = action.active_target_id != 0;
  float const before = strike_drive(drive.progress(previous), targeted);
  return {.before = before,
          .advanced = strike_drive(drive.progress(now), targeted) - before,
          .recoil_advanced = recoil.progress(now) - recoil.progress(previous)};
}

struct LungeMover {
  CommanderMotor& motor;
  Engine::Core::Entity& commander;
  Engine::Core::TransformComponent& transform;
  bool airborne;
  float dt;

  auto operator()(float move_x, float move_z) const -> float {
    QVector3D const from(
        transform.position.x, transform.position.y, transform.position.z);
    static_cast<void>(motor.advance(commander,
                                    transform,
                                    {.from = from,
                                     .to = from + QVector3D(move_x, 0.0F, move_z),
                                     .source = CommanderDisplacementSource::StrikeLunge,
                                     .airborne = airborne,
                                     .dt = dt}));
    return std::hypot(transform.position.x - from.x(), transform.position.z - from.z());
  }
};

struct LungeStep {
  float authored_distance{0.0F};
  float forward_sign{1.0F};
  float dir_x{0.0F};
  float dir_z{0.0F};
  // A cut crosses a man from wherever it is swung, so travel a cut has left
  // over when it reaches him is spent stepping round him. A thrust has to keep
  // its point on him: it stops where it reaches him.
  bool steps_round_its_man{false};
  LungeProgress progress;
};

void recoil_lunge(const StrikeCarry& carry,
                  const LungeMover& move_body,
                  const LungeStep& step) {
  float const blocked = std::max(0.0F, carry.requested - carry.delivered);
  float const recoil_step =
      std::min(blocked, std::abs(step.authored_distance) * k_strike_recoil_share) *
      step.progress.recoil_advanced;
  if (recoil_step > 1.0e-5F) {
    static_cast<void>(move_body(-step.dir_x * recoil_step, -step.dir_z * recoil_step));
  }
}

void drive_lunge(StrikeCarry& carry,
                 const LungeMover& move_body,
                 const Engine::Core::Entity& commander,
                 const StrikeTarget& target,
                 const LungeStep& lunge_step) {
  float dir_x = lunge_step.dir_x;
  float dir_z = lunge_step.dir_z;
  float const advanced = lunge_step.progress.advanced;
  float step = std::abs(lunge_step.authored_distance) * advanced;
  float lateral_step = 0.0F;
  if (target.valid && lunge_step.forward_sign > 0.0F) {
    carry.on_target = true;
    dir_x = target.dir_x;
    dir_z = target.dir_z;
    float const remaining_authored =
        std::abs(lunge_step.authored_distance) * (1.0F - lunge_step.progress.before);
    float const gap = target.distance - target.stop_distance;
    if (gap > remaining_authored) {
      step += std::min(gap - remaining_authored, k_strike_max_gap_close) * advanced;
    }
    float const allowed = std::min(step, std::max(0.0F, gap));
    // He pulls up at the side of a machine; it does not throw him back.
    carry.requested += target.solid ? allowed : step;
    lateral_step = lunge_step.steps_round_its_man && !target.solid
                       ? (step - allowed) * k_strike_circle_share
                       : 0.0F;
    step = allowed;
  } else {
    // Locomotion already moved the body this tick. Count the part of
    // that stride along the attack toward the drive, leaving lateral and
    // retreating motion alone. Only an obstruction should cause recoil.
    auto const& stride = move_body.motor.last_result();
    if (stride.source == CommanderDisplacementSource::Walk) {
      float const along = dir_x * stride.velocity.x() + dir_z * stride.velocity.z();
      step = std::max(0.0F, step - std::max(0.0F, along) * move_body.dt);
    }
    carry.requested += step;
  }
  if (step <= 1.0e-5F && lateral_step <= 1.0e-5F) {
    return;
  }

  float lateral_sign = 1.0F;
  if (auto const* combat =
          commander.get_component<Engine::Core::CombatStateComponent>()) {
    lateral_sign = combat->intent.strike_dir_x >= 0.0F ? 1.0F : -1.0F;
  }
  carry.delivered += move_body(dir_x * step + dir_z * lateral_step * lateral_sign,
                               dir_z * step - dir_x * lateral_step * lateral_sign);
}

} // namespace

auto CommanderLunge::apply(Engine::Core::World& world,
                           Engine::Core::Entity& commander,
                           Engine::Core::TransformComponent& transform,
                           CommanderMotor& motor,
                           bool rolling,
                           bool airborne,
                           float view_yaw,
                           float dt) -> float {
  if (rolling) {
    reset();
    return 0.0F;
  }
  if (dt <= 0.0F) {
    return 0.0F;
  }
  float const before_x = transform.position.x;
  float const before_z = transform.position.z;
  advance(world, commander, transform, motor, airborne, view_yaw, dt);
  return std::hypot(transform.position.x - before_x, transform.position.z - before_z);
}

void CommanderLunge::advance(Engine::Core::World& world,
                             Engine::Core::Entity& commander,
                             Engine::Core::TransformComponent& transform,
                             CommanderMotor& motor,
                             bool airborne,
                             float view_yaw,
                             float dt) {
  auto const* action =
      commander.get_component<Engine::Core::RpgCommanderActionComponent>();
  if (action == nullptr || !action->action_running) {
    reset();
    return;
  }
  auto const* definition = Actions::find_combat_action_definition(
      static_cast<Actions::CombatActionId>(action->combat_action_id));
  if (definition == nullptr) {
    reset();
    return;
  }

  bool const thrust =
      definition->attack_direction == Engine::Core::AttackDirection::Thrust;
  auto target = resolve_strike_target(
      world,
      commander,
      *action,
      transform,
      thrust && definition->role != Actions::CommanderActionRole::GapCloser);
  if (m_carry.sequence != action->melee_attack_sequence) {
    m_carry = {.sequence = action->melee_attack_sequence};
  }
  auto const& assist = definition->target_assist;
  auto const timing = Actions::action_timing(*definition);
  if (assist.maximum_turn_degrees > 0.0F &&
      action->normalized_action_time < timing.strike) {
    steer_windup(
        m_carry, target, assist, view_yaw, action->action_duration * timing.strike, dt);
  }

  // The cone decides whether a lunge sets off at a man. Once it has, it stays
  // on him: closing at a slant swings him out of the cone in the last step,
  // and letting go there spends the rest of the travel carrying the body
  // straight through him.
  if (target.valid && !m_carry.on_target &&
      !inside_cone(assist,
                   signed_angle_delta(target_yaw_of(target), transform.rotation.y))) {
    if (thrust && target.distance <= target.stop_distance) {
      return;
    }
    target.valid = false;
  }

  float const authored_distance = definition->movement.distance;
  if (std::abs(authored_distance) <= 0.01F) {
    return;
  }
  auto const progress = lunge_progress(*action, definition->movement, timing);
  if (progress.advanced <= 0.0F && progress.recoil_advanced <= 0.0F) {
    return;
  }

  LungeMover const move_body{motor, commander, transform, airborne, dt};
  float const forward_sign = authored_distance >= 0.0F ? 1.0F : -1.0F;
  float const yaw = transform.rotation.y * k_degrees_to_radians;
  LungeStep const step{.authored_distance = authored_distance,
                       .forward_sign = forward_sign,
                       .dir_x = std::sin(yaw) * forward_sign,
                       .dir_z = std::cos(yaw) * forward_sign,
                       .steps_round_its_man = !thrust,
                       .progress = progress};

  if (progress.advanced <= 0.0F) {
    recoil_lunge(m_carry, move_body, step);
    return;
  }
  drive_lunge(m_carry, move_body, commander, target, step);
}

} // namespace Game::Commander
