#pragma once

#include <QVector3D>

#include "../../core/component_gameplay.h"
#include "../../core/entity.h"
#include "../combat_actions/weapon_trace.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::Combat {

void land_weapon_contact(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::CombatStateComponent* presentation_state,
    Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    const Game::Systems::CombatActions::WeaponTraceContact& contact);

void deal_weapon_trace_damage(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::CombatStateComponent* presentation_state,
    Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition);

void deal_mount_body_impact(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::RpgCommanderActionComponent& action,
    const Game::Systems::CombatActions::CombatActionDefinition& definition);

} // namespace Game::Systems::Combat
