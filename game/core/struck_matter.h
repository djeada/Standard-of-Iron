#pragma once

#include "component_combat.h"
#include "component_core.h"
#include "component_gameplay.h"
#include "component_structures.h"
#include "game/units/spawn_type.h"
#include "registry.h"

namespace Engine::Core {

// What a weapon meets in somebody or something. The chips that fly from the place and
// the sound it makes both ask here.
[[nodiscard]] inline auto matter_of(const Registry& registry,
                                    EntityID struck) -> StruckMatter {
  auto const* unit = registry.try_get<UnitComponent>(struck);
  if (unit == nullptr) {
    return StruckMatter::Flesh;
  }
  if (unit->spawn_type == Game::Units::SpawnType::IronDragon) {
    return StruckMatter::Iron;
  }
  if (registry.has<BuildingComponent>(struck) ||
      Game::Units::is_siege_engine_spawn(unit->spawn_type)) {
    return StruckMatter::Scenery;
  }
  return registry.has<UndeadComponent>(struck) ? StruckMatter::Bone
                                               : StruckMatter::Flesh;
}

// A bowman has no shield. Caught hand to hand he turns a blow on the blade he drew.
[[nodiscard]] inline auto guards_with_a_blade(const Registry& registry,
                                              EntityID man) -> bool {
  auto const* attack = registry.try_get<AttackComponent>(man);
  return attack != nullptr && attack->can_ranged;
}

} // namespace Engine::Core
