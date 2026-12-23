#include "game/commander/commander_lunge.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <optional>

#include "game/core/component.h"
#include "game/core/world.h"
#include "game/systems/combat_actions/blow_step.h"
#include "game/systems/rpg_combat_system/rpg_targeting.h"
#include "game/util/planar_math.h"

namespace Game::Commander {

namespace {

namespace Actions = Game::Systems::CombatActions;
using Action = Engine::Core::RpgCommanderActionComponent;
using Blow = Actions::CombatActionDefinition;

// A blow aimed at a man reaches out this much further for him than one thrown
// at the air.
constexpr float k_closing_stretch = 1.2F;

auto man_to_strike(Engine::Core::World& world,
                   const Engine::Core::Entity& commander,
                   const Action& action) -> std::optional<Actions::Mark> {
  auto* target = world.get_entity(action.active_target_id);
  auto const* unit = target != nullptr
                         ? target->get_component<Engine::Core::UnitComponent>()
                         : nullptr;
  if (unit == nullptr || unit->health <= 0) {
    return std::nullopt;
  }
  auto const slot = action.active_target_soldier_slot;
  auto const man = Game::Systems::RpgCombat::resolve_soldier_target(*target, slot);
  bool const still_him =
      man && (slot == Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot ||
              slot == man->soldier_slot);
  return still_him ? Actions::mark_on(world, commander, *target, man->position)
                   : std::nullopt;
}

// The windup turns him towards his man, as far as the blow allows.
auto turned_aim(float aim_offset,
                const std::optional<Actions::Mark>& mark,
                const Blow& blow,
                float windup_seconds,
                float view_yaw,
                float dt) -> float {
  float const limit = blow.target_assist.maximum_turn_degrees;
  float const offset = mark ? mark->bearing(view_yaw) : 0.0F;
  float const wanted =
      Actions::within_cone(blow, offset) ? std::clamp(offset, -limit, limit) : 0.0F;
  return Game::Systems::turn_yaw_toward(
      aim_offset, wanted, limit * dt / std::max(0.08F, windup_seconds));
}

} // namespace

auto CommanderLunge::advance(Engine::Core::World& world,
                             const CommanderHandles& body,
                             CommanderMotor& motor,
                             float view_yaw,
                             float dt) -> QVector3D {
  auto const* action = body.entity.get_component<Action>();
  auto const* blow = Actions::running_blow(action);
  if (blow == nullptr) {
    reset();
    return {};
  }
  if (m_carry.sequence != action->melee_attack_sequence) {
    m_carry = {.sequence = action->melee_attack_sequence};
  }

  auto const mark = man_to_strike(world, body.entity, *action);
  float const strike = Actions::action_timing(*blow).strike;
  if (action->normalized_action_time < strike) {
    m_carry.aim_offset = turned_aim(m_carry.aim_offset,
                                    mark,
                                    *blow,
                                    strike * action->action_duration,
                                    view_yaw,
                                    dt);
  }

  QVector3D const step = step_into(*blow, *action, mark, body, motor, dt);
  if (step.lengthSquared() <= 1.0e-10F || dt <= 0.0F) {
    return {};
  }
  QVector3D const from = position_of(body.transform);
  static_cast<void>(motor.advance(
      body.entity,
      body.transform,
      {.from = from,
       .to = from + step,
       .source = CommanderDisplacementSource::StrikeLunge,
       .airborne = body.commander_data != nullptr && body.commander_data->jump_active,
       .dt = dt}));
  QVector3D const went = position_of(body.transform) - from;
  return {went.x(), 0.0F, went.z()};
}

auto CommanderLunge::step_into(const Blow& blow,
                               const Action& action,
                               const std::optional<Actions::Mark>& mark,
                               const CommanderHandles& body,
                               const CommanderMotor& motor,
                               float dt) -> QVector3D {
  float const yaw = body.transform.rotation.y;
  bool const leaps_back = blow.step < 0.0F;
  // The cone only decides whether he sets off at a man. Closing at a slant swings
  // the man out of it in the last step, and he must not let go of him there.
  m_carry.on_target =
      mark && !leaps_back &&
      (m_carry.on_target || Actions::within_cone(blow, mark->bearing(yaw)));
  if (m_carry.on_target) {
    return mark->direction *
           Actions::step_into_blow(action, blow, mark->gap, k_closing_stretch);
  }
  if (mark && !leaps_back && mark->gap <= 0.0F) {
    return {}; // Off to one side, but in reach from where he stands.
  }

  auto const [x, z] = Game::Systems::direction_from_yaw_degrees(yaw);
  QVector3D const way = QVector3D(x, 0.0F, z) * (leaps_back ? -1.0F : 1.0F);
  // His own stride has moved him already; the blow only adds what that lacks.
  auto const& stride = motor.last_result();
  float const strode =
      stride.source == CommanderDisplacementSource::Walk
          ? std::max(0.0F, QVector3D::dotProduct(way, stride.velocity)) * dt
          : 0.0F;
  return way * std::max(0.0F, Actions::step_into_blow(action, blow) - strode);
}

} // namespace Game::Commander
