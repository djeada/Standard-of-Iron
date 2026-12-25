#pragma once

#include "game/units/spawn_type.h"

namespace Render::GL {

// How far from its ground anchor any part of a building is drawn, in metres at its
// authored scale, over every style and nation. A building is off screen only when
// this sphere is; BuildingBodyFootprintTest measures the models against it.
[[nodiscard]] constexpr auto
building_drawn_reach(Game::Units::SpawnType type) noexcept -> float {
  using Game::Units::SpawnType;
  switch (type) {
  case SpawnType::Barracks:
    return 17.8F;
  case SpawnType::Temple:
    return 10.4F;
  case SpawnType::Farm:
    return 10.1F;
  case SpawnType::DefenseTower:
    return 9.1F;
  case SpawnType::WallGate:
    return 13.0F;
  case SpawnType::WallSegment:
    return 5.9F;
  case SpawnType::ElephantStables:
    return 8.3F;
  case SpawnType::Marketplace:
    return 7.0F;
  default:
    return 8.0F;
  }
}

} // namespace Render::GL
