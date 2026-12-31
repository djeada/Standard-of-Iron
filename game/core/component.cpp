#include "component_combat.h"
#include "component_core.h"
#include "registry.h"

namespace Engine::Core {

// Instantiate the common storage and default insertion paths once in engine_core.
// Calls with constructor arguments still instantiate their own emplace overload.
template auto Registry::storage() -> ComponentStorage<TransformComponent>&;
template auto Registry::emplace(EntityID) -> TransformComponent*;
template auto Registry::storage() -> ComponentStorage<UnitComponent>&;
template auto Registry::emplace(EntityID) -> UnitComponent*;
template auto Registry::storage() -> ComponentStorage<MovementComponent>&;
template auto Registry::emplace(EntityID) -> MovementComponent*;
template auto Registry::storage() -> ComponentStorage<RenderableComponent>&;
template auto Registry::emplace(EntityID) -> RenderableComponent*;
template auto Registry::storage() -> ComponentStorage<AttackComponent>&;
template auto Registry::emplace(EntityID) -> AttackComponent*;
template auto Registry::storage() -> ComponentStorage<AttackTargetComponent>&;
template auto Registry::emplace(EntityID) -> AttackTargetComponent*;

} // namespace Engine::Core
