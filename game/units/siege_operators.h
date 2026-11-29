#pragma once

#include "spawn_type.h"

namespace Game::Units {

[[nodiscard]] constexpr auto siege_operator_count(SpawnType type) noexcept -> int {
  switch (type) {
  case SpawnType::Ballista:
    return 3;
  case SpawnType::Catapult:
  case SpawnType::Ram:
  case SpawnType::SiegeTower:
    return 4;
  default:
    return 0;
  }
}

} // namespace Game::Units
