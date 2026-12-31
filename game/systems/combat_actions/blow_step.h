#pragma once

#include <QVector3D>

#include <limits>
#include <optional>

#include "../../core/component_combat.h"
#include "combat_action_definition.h"

namespace Engine::Core {
class Entity;
class World;
} // namespace Engine::Core

// The step a blow takes its striker into: at the man it is meant for, to where
// it lands on him, or its own length when there is nobody.
namespace Game::Systems::CombatActions {

inline constexpr float k_open_ground = std::numeric_limits<float>::max();

// A man a blow is meant for, seen from where its striker stands.
struct Mark {
  QVector3D direction;
  // Left to go before the blow lands on him. None, once he is in reach.
  float gap{0.0F};

  // How far off he is from where a body turned to `yaw_degrees` faces.
  [[nodiscard]] auto bearing(float yaw_degrees) const -> float;
};

// Whether the blow can still be turned on somebody that far off.
[[nodiscard]] auto within_cone(const CombatActionDefinition& definition,
                               float bearing) -> bool;

[[nodiscard]] auto mark_on(const Engine::Core::World& world,
                           const Engine::Core::Entity& striker,
                           const Engine::Core::Entity& target,
                           const QVector3D& man) -> std::optional<Mark>;

// How far the step carries him this tick, with `way` still to go. What is left
// of the way is spread over what is left of the step: he sets off from rest and
// is there as the weapon comes through, however the man he goes for has moved
// meanwhile. `stretch` is added to the blow's own length.
[[nodiscard]] auto
step_into_blow(const Engine::Core::RpgCommanderActionComponent& action,
               const CombatActionDefinition& definition,
               float way = k_open_ground,
               float stretch = 0.0F) -> float;

// How firmly the blow he is striking holds his feet, from 0 to 1.
[[nodiscard]] auto
planted_in_blow(const Engine::Core::RpgCommanderActionComponent* action) -> float;

} // namespace Game::Systems::CombatActions
