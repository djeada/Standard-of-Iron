#pragma once

#include <QVector3D>

#include "../../core/component_gameplay.h"
#include "../../core/entity.h"
#include "../combat_actions/combat_action_definition.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::Combat {

[[nodiscard]] auto commander_strike_form(
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    const Engine::Core::CommanderComponent* commander)
    -> Engine::Core::CommanderSignatureForm;

// How brightly a blow shows: by its weight, and by how far into a chain it comes.
[[nodiscard]] auto commander_strike_intensity(
    const Game::Systems::CombatActions::CombatActionDefinition& definition,
    const Engine::Core::CommanderComponent* commander) -> float;

// The near side of a body, for a blow that was not traced to a point on it.
[[nodiscard]] auto
near_side_of(const Engine::Core::TransformComponent& attacker_transform,
             const Engine::Core::TransformComponent& target_transform) -> QVector3D;

// Shows for a moment where something of his came down. The oldest makes room.
void add_burst(
    Engine::Core::Entity& commander,
    const Engine::Core::CommanderSignaturePresentationComponent::Entry& burst);

void record_signature_contact(
    Engine::Core::Entity& attacker,
    const Engine::Core::TransformComponent& attacker_transform,
    const QVector3D& contact,
    const Game::Systems::CombatActions::CombatActionDefinition& definition);

void apply_commander_signature_effects(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    Engine::Core::CommanderComponent& commander,
    Engine::Core::Entity& primary_target,
    const Engine::Core::TransformComponent& attacker_transform,
    float reach,
    int damage);

void apply_signature_shot_effects(Engine::Core::World& world,
                                  Engine::Core::Entity& shooter,
                                  Engine::Core::EntityID target_id);

} // namespace Game::Systems::Combat
