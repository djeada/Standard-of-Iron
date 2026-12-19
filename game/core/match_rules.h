#pragma once

#include <cstdint>

#include "../units/spawn_type.h"

namespace Game::Session {

enum class MatchMode : std::uint8_t {
  Mission,
  Skirmish,
  EconomyOnly
};

[[nodiscard]] constexpr auto skirmish_mode(bool economy_only) -> MatchMode {
  return economy_only ? MatchMode::EconomyOnly : MatchMode::Skirmish;
}

// The same rules govern authored spawns, production orders and the choices
// offered by the HUD. A lone player can still be fighting a scripted battle.
struct MatchRules {
  MatchMode mode = MatchMode::Mission;

  [[nodiscard]] auto economy_only() const -> bool {
    return mode == MatchMode::EconomyOnly;
  }

  [[nodiscard]] auto is_skirmish() const -> bool { return mode != MatchMode::Mission; }

  [[nodiscard]] auto allows(Game::Units::SpawnType type) const -> bool {
    using Game::Units::SpawnType;
    if (!economy_only()) {
      return true;
    }
    return !Game::Units::is_combatant_spawn(type) && type != SpawnType::Wolf &&
           type != SpawnType::DefenseTower && type != SpawnType::Fabrica &&
           !Game::Units::is_hiring_building(type);
  }

  [[nodiscard]] auto allows(Game::Units::TroopType type) const -> bool {
    return allows(Game::Units::spawn_typeFromTroopType(type));
  }
};

} // namespace Game::Session
