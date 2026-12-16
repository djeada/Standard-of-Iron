#pragma once

#include <cstdint>
#include <unordered_map>

#include "../../core/entity.h"

namespace Engine::Core {
class World;
class Entity;
} // namespace Engine::Core

namespace Game::Formation {
class ArmyFormationRegistry;
}

namespace Game::Systems::Combat {

struct CombatQueryContext;

// Troops told to fight in formation wait behind their front rank.
class FormationRanks {
public:
  explicit FormationRanks(const Engine::Core::World& world);

  [[nodiscard]] auto is_reserve(const Engine::Core::Entity* entity) const -> bool;

private:
  const Game::Formation::ArmyFormationRegistry& m_armies;
  std::unordered_map<std::uint64_t, int> m_front_rank;
};

[[nodiscard]] auto
should_prioritize_healing(Engine::Core::Entity* healer,
                          const CombatQueryContext& query_context) -> bool;

} // namespace Game::Systems::Combat
