#pragma once

#include "../../core/component.h"
#include "../combat_system/damage_application.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::RpgCombat {

struct RpgDamageResult {
  int effective_damage{0};
  bool killed{false};
};

RpgDamageResult
resolve_rpg_damage(Engine::Core::World* world,
                   Engine::Core::Entity* target,
                   int raw_damage,
                   Engine::Core::EntityID attacker_id,
                   Engine::Core::BodyRegion struck = Engine::Core::BodyRegion::Torso,
                   const Combat::HitManner& manner = {});

} // namespace Game::Systems::RpgCombat
