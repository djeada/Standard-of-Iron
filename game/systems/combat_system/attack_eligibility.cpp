#include "attack_eligibility.h"

#include <algorithm>
#include <limits>

#include "../../core/ambient_session.h"
#include "../../core/component.h"
#include "../../core/world.h"
#include "../../formation/army_formation_registry.h"
#include "../healing_rules.h"
#include "combat_types.h"
#include "combat_utils.h"
#include "target_rules.h"

namespace Game::Systems::Combat {

auto should_prioritize_healing(Engine::Core::Entity* healer,
                               const CombatQueryContext& query_context) -> bool {
  auto* healer_component = healer->get_component<Engine::Core::HealerComponent>();
  auto* healer_transform = healer->get_component<Engine::Core::TransformComponent>();
  if (query_context.world == nullptr || healer_component == nullptr ||
      healer_transform == nullptr || !healer_component->suppress_attack_while_healing ||
      healer_component->time_since_last_heal < healer_component->healing_cooldown ||
      in_rts_melee_lock(healer)) {
    return false;
  }

  float const range = healer_component->healing_range;
  const auto& owners = *Game::Session::services_for(*query_context.world).owners;
  bool found = false;
  query_context.world->spatial_index().for_each_in_radius(
      healer_transform->position.x,
      healer_transform->position.z,
      range + k_combat_query_stale_margin,
      [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
        auto* target = found ? nullptr : query_context.find_entity(entry.id);
        if (target == nullptr || target == healer) {
          return;
        }
        auto const& position =
            target->get_component<Engine::Core::TransformComponent>()->position;
        float const dx = position.x - healer_transform->position.x;
        float const dz = position.z - healer_transform->position.z;
        found = dx * dx + dz * dz <= range * range &&
                HealingRules::healing_amount(*healer, *target, owners) > 0;
      });
  return found;
}

namespace {

auto fights_in_formation(const Engine::Core::World& world,
                         Engine::Core::EntityID troop) -> bool {
  const auto* stance = world.try_get<Engine::Core::FormationModeComponent>(troop);
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(troop);
  return stance != nullptr && stance->active && unit != nullptr && unit->health > 0;
}

} // namespace

FormationRanks::FormationRanks(const Engine::Core::World& world)
    : m_armies(Game::Formation::ArmyFormationRegistry::for_world(world)) {
  for (auto const id : m_armies.group_ids()) {
    int front = std::numeric_limits<int>::max();
    for (const auto& slot : m_armies.find(id)->slot_list) {
      if (fights_in_formation(world, slot.occupant)) {
        front = std::min(front, slot.rank);
      }
    }
    m_front_rank.emplace(id, front);
  }
}

auto FormationRanks::is_reserve(const Engine::Core::Entity* entity) const -> bool {
  const auto* stance = entity->get_component<Engine::Core::FormationModeComponent>();
  const auto* formation = m_armies.find(m_armies.group_of(entity->get_id()));
  const auto* slot =
      formation == nullptr ? nullptr : formation->find_slot_for(entity->get_id());
  return stance != nullptr && stance->active && slot != nullptr &&
         slot->rank > m_front_rank.at(formation->id);
}

} // namespace Game::Systems::Combat
