#include "blow_step.h"

#include <algorithm>
#include <cmath>

#include "../../../animation/clip_manifest.h"
#include "../../core/component_core.h"
#include "../../core/world.h"
#include "../../util/planar_math.h"
#include "../duel_spacing.h"
#include "../navigation/led_ground.h"
#include "../rigid_bodies.h"

namespace Game::Systems::CombatActions {

namespace {

// The share of a step that lies behind him. He pushes off through the windup and
// pulls up late: a body that has slowed before its blow lands puts no weight in it.
auto step_covered(const CombatActionDefinition& definition,
                  float normalized_time) -> float {
  constexpr float k_push = 0.40F;
  constexpr float k_brake = 0.20F;
  constexpr float k_peak = 1.0F / (1.0F - (0.5F * (k_push + k_brake)));
  auto const timing = action_timing(definition);
  float const arrival =
      action_event_normalized_time(definition,
                                   CombatActionEventType::ProjectileRelease,
                                   0.5F * (timing.strike + timing.strike_end));
  float const u = std::clamp(normalized_time / arrival, 0.0F, 1.0F);
  float const left = 1.0F - u;
  if (u < k_push) {
    return k_peak * u * u / (2.0F * k_push);
  }
  return left < k_brake ? 1.0F - (k_peak * left * left / (2.0F * k_brake))
                        : k_peak * (u - (0.5F * k_push));
}

} // namespace

auto Mark::bearing(float yaw_degrees) const -> float {
  return signed_yaw_delta(yaw_degrees,
                          yaw_degrees_from_direction(direction.x(), direction.z()));
}

auto within_cone(const CombatActionDefinition& definition, float bearing) -> bool {
  float const cone = definition.target_assist.cone_degrees;
  return cone <= 0.0F || std::abs(bearing) <= cone * 0.5F;
}

auto mark_on(const Engine::Core::World& world,
             const Engine::Core::Entity& striker,
             const Engine::Core::Entity& target,
             const QVector3D& man) -> std::optional<Mark> {
  auto const* transform = striker.get_component<Engine::Core::TransformComponent>();
  if (transform == nullptr) {
    return std::nullopt;
  }
  auto const& stands = transform->position;
  QVector3D const from(stands.x, stands.y, stands.z);
  QVector3D const way(man.x() - from.x(), 0.0F, man.z() - from.z());
  float const distance = way.length();
  if (distance <= 1.0e-4F) {
    return std::nullopt;
  }
  // A machine is met at its side, however far in its middle lies.
  float const clear = first_rigid_body_intersection_fraction(
      &world, from, from + way, LedGround::k_body_radius);
  float const reach = DuelSpacing::standoff_between(striker, target).striking;
  return Mark{.direction = way / distance,
              .gap = std::min(distance - reach, distance * clear)};
}

auto step_into_blow(const Engine::Core::RpgCommanderActionComponent& action,
                    const CombatActionDefinition& definition,
                    float way,
                    float stretch) -> float {
  float const before = step_covered(definition, action.previous_normalized_action_time);
  float const now = step_covered(definition, action.normalized_action_time);
  if (now <= before) {
    return 0.0F;
  }
  float const ahead = 1.0F - before;
  float const longest = (std::abs(definition.step) + stretch) * ahead;
  return std::clamp(way, 0.0F, longest) * (now - before) / ahead;
}

auto planted_in_blow(const Engine::Core::RpgCommanderActionComponent* action) -> float {
  auto const* blow = running_blow(action);
  if (blow == nullptr || blow->step == 0.0F) {
    return 0.0F;
  }
  auto const timing = action_timing(*blow);
  return Animation::planted_in_blow(
      {.anticipation_start = timing.windup,
       .weapon_release = timing.strike,
       .contact = 0.5F * (timing.strike + timing.strike_end),
       .recover_unlocked = timing.recovery,
       .exit_safe = timing.exit_safe},
      action->normalized_action_time);
}

} // namespace Game::Systems::CombatActions
