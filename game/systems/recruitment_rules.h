#pragma once

#include <algorithm>
#include <array>
#include <ranges>

#include "../units/spawn_type.h"
#include "../units/troop_type.h"

namespace Game::Systems {

inline constexpr int k_civilian_delivery_reserve_grant = 18;

inline constexpr int k_home_lifetime_civilians = 6;

inline constexpr int k_built_barracks_reserve_ceiling = 120;

inline constexpr int k_healer_limit = 2;
inline constexpr int k_philosopher_limit = 2;

inline constexpr std::array k_temple_recruits = {Game::Units::TroopType::Healer,
                                                 Game::Units::TroopType::Philosopher};

[[nodiscard]] constexpr auto is_temple_recruit(Game::Units::TroopType type) -> bool {
  return std::ranges::find(k_temple_recruits, type) != k_temple_recruits.end();
}

[[nodiscard]] constexpr auto recruit_squad_limit(Game::Units::TroopType unit_type,
                                                 int roster_limit = 0) -> int {
  switch (unit_type) {
  case Game::Units::TroopType::Healer:
    return k_healer_limit;
  case Game::Units::TroopType::Philosopher:
    return k_philosopher_limit;
  default:
    return roster_limit;
  }
}

[[nodiscard]] constexpr auto
recruiting_building_for(Game::Units::TroopType unit_type) -> Game::Units::SpawnType {
  if (is_temple_recruit(unit_type)) {
    return Game::Units::SpawnType::Temple;
  }
  switch (unit_type) {
  case Game::Units::TroopType::Civilian:
    return Game::Units::SpawnType::Home;
  case Game::Units::TroopType::Catapult:
  case Game::Units::TroopType::Ballista:
  case Game::Units::TroopType::Ram:
  case Game::Units::TroopType::SiegeTower:
    return Game::Units::SpawnType::Builder;
  default:
    return Game::Units::SpawnType::Barracks;
  }
}

} // namespace Game::Systems
