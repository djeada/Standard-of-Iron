#pragma once

#include "game/mission/difficulty_profile.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems {
class OwnerRegistry;
class PlayerResourceRegistry;
struct ResourceAmounts;
} // namespace Game::Systems

namespace Game::Mission {

struct DifficultyForceResult {

  int owners_scaled = 0;

  int units_added = 0;

  int units_withdrawn = 0;

  int units_capped = 0;
};

// Gives every player and computer seat its opening stock, scaled for the
// opponents the difficulty applies to.
void endow_players(const Game::Systems::OwnerRegistry& owners,
                   Game::Systems::PlayerResourceRegistry& resources,
                   const Game::Systems::ResourceAmounts& stock,
                   const MatchDifficulty* difficulty,
                   int local_owner_id);

[[nodiscard]] auto difficulty_applies_to(const MatchDifficulty& difficulty,
                                         const Game::Systems::OwnerRegistry& owners,
                                         int owner_id,
                                         int local_owner_id) -> bool;

[[nodiscard]] auto
apply_starting_force_difficulty(Engine::Core::World& world,
                                const MatchDifficulty& difficulty,
                                int local_owner_id) -> DifficultyForceResult;

auto apply_undead_wave_difficulty(Engine::Core::World& world,
                                  const MatchDifficulty& difficulty) -> float;

} // namespace Game::Mission
