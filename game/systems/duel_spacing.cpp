#include "duel_spacing.h"

#include <algorithm>

#include "../core/commander_ride.h"
#include "../core/component_combat.h"
#include "../core/component_commander.h"
#include "../core/component_core.h"
#include "../core/component_economy.h"
#include "../core/component_gameplay.h"
#include "../core/component_structures.h"
#include "../core/entity.h"
#include "../units/spawn_type.h"
#include "combat_actions/weapon_trace_sampling.h"
#include "formation_combat_geometry.h"

namespace Game::Systems::DuelSpacing {

namespace {

constexpr float k_min_separation = 0.55F;
constexpr float k_body_min_per_scale = 0.70F;
// A fighter stands where the last part of his weapon meets the other man, not
// where its very point would only just touch him.
constexpr float k_bite_share = 0.90F;

auto scale_of(const Engine::Core::Entity& entity) -> float {
  auto const* transform = entity.get_component<Engine::Core::TransformComponent>();
  return transform != nullptr ? std::max(0.0F, transform->scale.x) : 1.0F;
}

} // namespace

auto is_duel_body(const Engine::Core::Entity& entity) -> bool {
  if (entity.has_component<Engine::Core::BuildingComponent>() ||
      entity.has_component<Engine::Core::ElephantComponent>() ||
      entity.has_component<Engine::Core::WildlifeComponent>()) {
    return false;
  }
  auto const* unit = entity.get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr || Game::Units::is_cavalry(unit->spawn_type) ||
      Engine::Core::mount_under(entity)) {
    return false;
  }
  return !FormationCombat::has_formation_slots(entity);
}

auto standoff_between(const Engine::Core::Entity& self,
                      const Engine::Core::Entity& opponent) -> Standoff {
  Standoff result;
  result.minimum = std::max(
      k_min_separation, (scale_of(self) + scale_of(opponent)) * k_body_min_per_scale);
  float const own = CombatActions::drawn_reach(self) * k_bite_share;
  float const theirs = CombatActions::drawn_reach(opponent) * k_bite_share;
  result.striking = std::max(result.minimum, own);
  result.preferred = std::max(result.minimum, std::min(own, theirs));
  return result;
}

} // namespace Game::Systems::DuelSpacing
