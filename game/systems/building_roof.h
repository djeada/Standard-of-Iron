#pragma once

#include <algorithm>
#include <cmath>

#include "building_collision_registry.h"
#include "game/units/building_body.h"
#include "game/visuals/town_layout.h"

namespace Game::Systems {

[[nodiscard]] inline auto
has_finite_top(const BuildingFootprint& lot) noexcept -> bool {
  return lot.wall_link || lot.roof.eave > 0.0F;
}

// Roof height above the centre of the foundation. The shoulder and camera
// both sample this profile in the same turned frame as the facade.
[[nodiscard]] inline auto
building_roof_height(const BuildingFootprint& lot, float x, float z) -> float {
  auto const& roof = lot.roof;
  auto const local = body_box_of(lot).into_body(x - lot.center_x, z - lot.center_z);
  float const across = roof.ridge_along_z ? local.x : local.z;
  if (roof.dock && across > roof.ridge + roof.half_run) {
    return Game::Visuals::Town::MarketLot::k_quay *
           Game::Units::building_spawn_scale("marketplace").vertical;
  }
  if (roof.half_run <= 0.0F) {
    return roof.eave;
  }
  float const pitch =
      std::max(0.0F, 1.0F - std::abs(across - roof.ridge) / roof.half_run);
  return roof.eave + roof.rise * pitch;
}

} // namespace Game::Systems
