#include "commander_root_motion.h"

#include <QVector3D>

#include <algorithm>
#include <limits>
#include <optional>

#include "../../core/world.h"
#include "../../util/planar_math.h"
#include "../combat_actions/blow_step.h"
#include "../navigation/pathfinding.h"
#include "../navigation/walkability.h"
#include "../rpg_combat_system/rpg_targeting.h"
#include "combat_utils.h"

namespace Game::Systems::Combat {

namespace {

namespace CA = Game::Systems::CombatActions;

// A blow coming at the player has to be seen coming.
constexpr float k_fastest_step_mps = 5.5F;

[[nodiscard]] auto steps_into(const Engine::Core::Entity& striker,
                              const CA::CombatActionDefinition& blow) -> bool {
  auto const* commander = striker.get_component<Engine::Core::CommanderComponent>();
  return commander != nullptr && !commander->fpv_controlled &&
         commander->advanced_combat_enabled && blow.commander_only &&
         blow.step != 0.0F && !striker.has_component<Engine::Core::StaggerComponent>();
}

[[nodiscard]] auto nearest_man(Engine::Core::Entity& target,
                               const QVector3D& from) -> QVector3D {
  QVector3D nearest = from;
  float shortest = std::numeric_limits<float>::max();
  for (auto const& man : Game::Systems::RpgCombat::live_soldier_targets(target)) {
    float const distance =
        planar_length(man.position.x() - from.x(), man.position.z() - from.z());
    if (distance < shortest) {
      shortest = distance;
      nearest = man.position;
    }
  }
  return nearest;
}

[[nodiscard]] auto can_stand_at(const Engine::Core::Entity& striker,
                                const QVector3D& there) -> bool {
  Game::Systems::BodyProfile profile;
  auto const* movement = striker.get_component<Engine::Core::MovementComponent>();
  profile.radius = movement != nullptr ? movement->get_navigation_clearance() : 0.45F;
  profile.passability = movement != nullptr && movement->get_can_enter_forest()
                            ? Pathfinding::Passability::Light
                            : Pathfinding::Passability::Heavy;
  return Game::Systems::Walkability::can_stand(there, profile);
}

} // namespace

void apply_rts_commander_root_motion(
    Engine::Core::World& world,
    Engine::Core::Entity& entity,
    const Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    float delta_time) {
  auto* transform = entity.get_component<Engine::Core::TransformComponent>();
  if (transform == nullptr || !steps_into(entity, definition) || delta_time <= 0.0F) {
    return;
  }
  auto& stands = transform->position;
  QVector3D const from(stands.x, stands.y, stands.z);

  bool const leaps_back = definition.step < 0.0F;
  auto* target = world.get_entity(action.active_target_id);
  auto const mark =
      target != nullptr && !leaps_back && !is_building(target)
          ? CA::mark_on(world, entity, *target, nearest_man(*target, from))
          : std::nullopt;
  float const length = std::min(
      CA::step_into_blow(action, definition, mark ? mark->gap : CA::k_open_ground),
      k_fastest_step_mps * delta_time);
  auto const [x, z] = direction_from_yaw_degrees(transform->rotation.y);
  QVector3D const step = QVector3D(x, 0.0F, z) * (leaps_back ? -length : length);
  if (length <= 1.0e-4F || !can_stand_at(entity, from + step)) {
    return;
  }
  stands.x += step.x();
  stands.z += step.z();
  // His own legs take him there, so they are told of it like any other step.
  if (auto* facts = entity.get_component<Engine::Core::MovementFactsComponent>()) {
    facts->motor.accepted_dx += step.x();
    facts->motor.accepted_dz += step.z();
    facts->motor.accepted_vx += step.x() / delta_time;
    facts->motor.accepted_vz += step.z() / delta_time;
  }
}

} // namespace Game::Systems::Combat
