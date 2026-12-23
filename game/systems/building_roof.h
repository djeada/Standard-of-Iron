#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "building_collision_registry.h"
#include "game/core/wall_walk_geometry.h"
#include "game/units/building_body.h"
#include "game/visuals/town_layout.h"

namespace Game::Systems {

[[nodiscard]] inline auto
has_finite_top(const BuildingFootprint& lot) noexcept -> bool {
  return lot.wall_link || lot.roof.eave > 0.0F;
}

// A gate keeps its masses with its roof, though its road stays open: the
// two towers first, the bridge between them last, each along the gate's span.
[[nodiscard]] constexpr auto gate_crowns(const WallWalk::GateMasses& gate) noexcept
    -> std::array<BuildingRoofCrown, 4> {
  auto const tower = [&gate](float side) {
    return BuildingRoofCrown{.x = side * gate.tower_offset,
                             .half_x = gate.tower_half_along,
                             .half_z = gate.tower_half_across,
                             .top = gate.tower_top};
  };
  return {tower(1.0F),
          tower(-1.0F),
          BuildingRoofCrown{.half_x = gate.tower_offset,
                            .half_z = gate.bridge_half_across,
                            .top = gate.bridge_top}};
}

struct GateMass {
  BuildingBodyBox box;
  float top{0.0F};
};

// Where those masses stand in the world. A gate lies along x or along z.
[[nodiscard]] inline auto
gate_masses(const BuildingFootprint& gate) noexcept -> std::array<GateMass, 3> {
  auto const crowns = gate.roof.crowns[0].top > 0.0F
                          ? gate.roof.crowns
                          : gate_crowns(WallWalk::k_stone_gate);
  bool const along_x = gate.width >= gate.depth;
  std::array<GateMass, 3> masses{};
  for (std::size_t index = 0; index < masses.size(); ++index) {
    auto const& crown = crowns[index];
    masses[index] = {.box = {gate.center_x + (along_x ? crown.x : 0.0F),
                             gate.center_z + (along_x ? 0.0F : crown.x),
                             along_x ? crown.half_x : crown.half_z,
                             along_x ? crown.half_z : crown.half_x},
                     .top = crown.top};
  }
  return masses;
}

// Roof height above the centre of the foundation. The shoulder and camera
// both sample this profile in the same turned frame as the facade.
[[nodiscard]] inline auto
building_roof_height(const BuildingFootprint& lot, float x, float z) -> float {
  auto const& roof = lot.roof;
  auto const body = body_box_of(lot);
  auto const local = body.into_body(x - lot.center_x, z - lot.center_z);
  float const across = roof.ridge_along_z ? local.x : local.z;
  for (auto const& crown : roof.crowns) {
    if (crown.top > 0.0F && std::abs(local.x - crown.x) <= crown.half_x &&
        std::abs(local.z - crown.z) <= crown.half_z) {
      float const off = crown.ridge_along_z ? local.x - crown.x : local.z - crown.z;
      float const half = crown.ridge_along_z ? crown.half_x : crown.half_z;
      return crown.top + crown.rise * (1.0F - std::abs(off) / half);
    }
  }
  if (roof.dock && across > roof.ridge + roof.half_run) {
    return Game::Visuals::Town::MarketLot::k_quay *
           Game::Units::building_spawn_scale("marketplace").vertical;
  }
  if (roof.apron > 0.0F && (roof.apron_low ? across < roof.ridge - roof.half_run
                                           : across > roof.ridge + roof.half_run)) {
    return roof.apron;
  }
  auto const inset = body.into_body(x - body.center_x, z - body.center_z);
  if (roof.rim > 0.0F && (std::abs(inset.x) > body.half_x - roof.rim ||
                          std::abs(inset.z) > body.half_z - roof.rim)) {
    return roof.eave + roof.parapet;
  }
  if (roof.half_run <= 0.0F) {
    return roof.eave;
  }
  float const pitch =
      std::max(0.0F, 1.0F - std::abs(across - roof.ridge) / roof.half_run);
  return roof.eave + roof.rise * pitch;
}

// What stands at (x, z) for a body or a lens `level` above the foundation:
// the floor of an arcade for whoever is under its roof, the roof otherwise.
[[nodiscard]] inline auto building_height_at_level(const BuildingFootprint& lot,
                                                   float x,
                                                   float z,
                                                   float level) -> float {
  float const top = building_roof_height(lot, x, z);
  auto const& roof = lot.roof;
  if (roof.arcade <= 0.0F || level >= std::min(top, roof.arcade_ceiling)) {
    return top;
  }
  auto const body = body_box_of(lot);
  auto const inset = body.into_body(x - body.center_x, z - body.center_z);
  bool const along_x = roof.porch || roof.ridge_along_z;
  float const across = roof.porch ? -inset.x : along_x ? inset.x : inset.z;
  float const front = along_x ? body.half_x : body.half_z;
  return across >= front - roof.arcade ? roof.arcade_floor : top;
}

[[nodiscard]] inline auto is_under_building_roof(const BuildingFootprint& lot,
                                                 float x,
                                                 float z,
                                                 float level) -> bool {
  return lot.roof.arcade > 0.0F &&
         building_height_at_level(lot, x, z, level) < building_roof_height(lot, x, z);
}

} // namespace Game::Systems
