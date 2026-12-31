#pragma once

#include <QVector3D>

#include <cstdint>
#include <span>

#include "../../core/entity.h"
#include "combat_action_definition.h"
#include "weapon_trace_segment.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::CombatActions {

struct WeaponTraceContact {
  Engine::Core::EntityID attacker_id{0};
  std::uint16_t attacker_soldier_slot{
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot};
  Engine::Core::EntityID target_id{0};
  std::uint16_t target_soldier_slot{
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot};
  QVector3D contact_point{0.0F, 0.0F, 0.0F};
  float distance{0.0F};
  float local_forward{0.0F};
  float local_right{0.0F};

  float contact_speed{0.0F};
  // Which way the part of the weapon that met him was going, as a unit vector. Null
  // when nobody followed it there.
  QVector3D travel{0.0F, 0.0F, 0.0F};
};

struct WeaponTraceIgnoredTarget {
  Engine::Core::EntityID entity_id{0};
  std::uint16_t soldier_slot{
      Engine::Core::RpgCommanderTargetComponent::k_no_soldier_slot};
};

[[nodiscard]] auto sample_authored_weapon_trace_segment(
    const Engine::Core::Entity& attacker,
    const CombatActionDefinition& definition,
    WeaponTraceTimeSpan time_span) -> WeaponTraceSegment;

// The weapon a fighter is carrying through a blow this tick, exactly as the
// blow is traced. Not valid when he is not swinging one. This is what the
// picture is held to: the hand drawn holding the weapon has to be this hand.
[[nodiscard]] auto
weapon_being_swung(const Engine::Core::Entity& attacker) -> WeaponTraceSegment;

// The same weapon through the whole of his blow, from the moment he draws it back.
[[nodiscard]] auto
weapon_of_his_blow(const Engine::Core::Entity& attacker) -> WeaponTraceSegment;

[[nodiscard]] auto find_weapon_trace_contact(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    const CombatActionDefinition& definition,
    WeaponTraceTimeSpan time_span,
    Engine::Core::EntityID target_hint_id = 0,
    std::span<const Engine::Core::EntityID> ignored_target_ids = {},
    std::span<const WeaponTraceIgnoredTarget> ignored_target_slots = {})
    -> WeaponTraceContact;

[[nodiscard]] auto find_weapon_trace_contact(
    Engine::Core::World& world,
    Engine::Core::Entity& attacker,
    const CombatActionDefinition& definition,
    Engine::Core::EntityID target_hint_id = 0,
    std::span<const Engine::Core::EntityID> ignored_target_ids = {},
    std::span<const WeaponTraceIgnoredTarget> ignored_target_slots = {})
    -> WeaponTraceContact;

} // namespace Game::Systems::CombatActions
