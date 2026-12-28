#pragma once

#include <string_view>

#include "game/units/spawn_type.h"

namespace Render::GL {

// How far from its ground anchor any part of a building is drawn, in metres at its
// authored scale, over every style and nation. A building is off screen only when
// this sphere is; BuildingBodyFootprintTest measures the models against it.
[[nodiscard]] constexpr auto
building_drawn_reach(Game::Units::SpawnType type,
                     std::string_view renderer_id = {}) noexcept -> float {
  using Game::Units::SpawnType;
  switch (type) {
  case SpawnType::Barracks:
    return 17.8F;
  case SpawnType::Temple:
    return renderer_id.ends_with("/temple_admiralty") ? 13.8F : 10.4F;
  case SpawnType::Farm:
    return 10.1F;
  case SpawnType::DefenseTower:
    return 9.1F;
  case SpawnType::WallGate:
    return 14.5F;
  case SpawnType::WallSegment:
    return 5.9F;
  case SpawnType::ElephantStables:
    return 8.5F;
  case SpawnType::Marketplace:
    if (renderer_id.starts_with("troops/roman/marketplace_colosseum")) {
      return 21.0F;
    }
    if (renderer_id.ends_with("/marketplace_trajan_column")) {
      return 18.5F;
    }
    if (renderer_id.ends_with("/marketplace_pantheon") ||
        renderer_id.ends_with("/marketplace_triumphal_arch")) {
      return 14.5F;
    }
    if (renderer_id.ends_with("/marketplace_byrsa_palace")) {
      return 21.5F;
    }
    if (renderer_id.ends_with("/marketplace_curia_julia")) {
      return 19.5F;
    }
    return 7.0F;
  default:
    return 8.0F;
  }
}

} // namespace Render::GL
