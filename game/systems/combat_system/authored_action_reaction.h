#pragma once

#include <QVector3D>

#include "../../core/entity.h"
#include "../combat_actions/combat_action_definition.h"
#include "combat_hit_resolver.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::Combat {

void apply_authored_action_reaction(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::Entity& target,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    const CombatHitResult& result,
    const QVector3D& contact_point,
    float contact_speed);

} // namespace Game::Systems::Combat
