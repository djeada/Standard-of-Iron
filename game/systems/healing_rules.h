#pragma once

namespace Engine::Core {
class Entity;
}

namespace Game::Systems {
class OwnerRegistry;

namespace HealingRules {

[[nodiscard]] auto
maximum_recoverable_health(const Engine::Core::Entity& target) -> int;

[[nodiscard]] auto healing_amount(const Engine::Core::Entity& healer,
                                  const Engine::Core::Entity& target,
                                  const OwnerRegistry& owners) -> int;

auto heal(const Engine::Core::Entity& healer,
          Engine::Core::Entity& target,
          const OwnerRegistry& owners) -> bool;

} // namespace HealingRules
} // namespace Game::Systems
