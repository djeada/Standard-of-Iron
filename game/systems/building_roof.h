#pragma once

#include <algorithm>
#include <cmath>
#include <ranges>
#include <span>

#include "building_collision_registry.h"
#include "game/core/wall_walk_geometry.h"
#include "game/units/building_body.h"
#include "game/visuals/town_layout.h"

namespace Game::Systems {

[[nodiscard]] inline auto
has_finite_top(const BuildingFootprint& lot) noexcept -> bool {
  return lot.wall_link || lot.roof.eave > 0.0F;
}

// What hangs out over the street now.
[[nodiscard]] inline auto
hanging_parts(const BuildingRoof& roof) -> std::span<const BuildingHanging> {
  auto const empty = std::ranges::find_if(
      roof.hangings, [](const BuildingHanging& part) { return part.top <= 0.0F; });
  return roof.battered ? std::span<const BuildingHanging>{}
                       : std::span(roof.hangings.begin(), empty);
}

// Which way the road runs through a gate.
[[nodiscard]] constexpr auto
road_through(const BuildingFootprint& gate) noexcept -> PlanarPoint {
  return gate.width >= gate.depth ? PlanarPoint{.x = 0.0F, .z = 1.0F}
                                  : PlanarPoint{.x = 1.0F, .z = 0.0F};
}

// Calls visit(mass) for every block of a wall or a gate, and for what a house hangs out
// over the street, where it stands in the world. Heights are over the foundation. The
// house itself is told by its roof.
template <typename Visit>
void for_each_mass(const BuildingFootprint& building, Visit&& visit) {
  auto const in_its_place = [&](Mass mass) {
    mass.ground = mass.ground.moved({.x = building.center_x, .z = building.center_z});
    visit(mass);
  };
  if (building.wall_gate) {
    WallWalk::for_each_gate_mass(road_through(building), in_its_place);
  } else if (building.wall_link) {
    WallWalk::for_each_mass(building.wall, in_its_place);
  }
  for (auto const& part : hanging_parts(building.roof)) {
    visit(Mass{
        .ground = box_on(building, part.plan), .bottom = part.bottom, .top = part.top});
  }
}

// The ground a building takes from whoever walks: `house` where it is one, and all that
// stands of a wall or a gate.
template <typename Visit>
void for_each_solid_ground(const BuildingFootprint& building,
                           const TurnedBox& house,
                           Visit&& visit) {
  if (building.roof.hall == Game::Units::LandmarkWalk::Hall::Arch) {
    // Sight lines and street traffic pass between the two piers.
    constexpr float edge = Game::Units::LandmarkWalk::Arch::k_half_opening;
    float const half = (house.half_x - edge) * 0.5F;
    for (float side : {-1.0F, 1.0F}) {
      auto pier = house.moved(house.out_of_body(side * (edge + half), 0.0F));
      pier.half_x = half;
      visit(pier);
    }
    return;
  }
  if (!building.wall_link) {
    visit(house);
    return;
  }
  for_each_mass(building, [&visit](const Mass& mass) {
    if (!mass.hangs()) {
      visit(mass.ground);
    }
  });
}

// Roof height above the centre of the foundation. The shoulder and camera
// both sample this profile in the same turned frame as the facade.
[[nodiscard]] inline auto
building_roof_height(const BuildingFootprint& lot, float x, float z) -> float {
  auto const& roof = lot.roof;
  auto const body = walls_of(lot);
  auto const local = body.into_body(x - lot.center_x, z - lot.center_z);

  if (roof.hall == Game::Units::LandmarkWalk::Hall::Pantheon) {
    return Game::Units::LandmarkWalk::Pantheon::roof_at(local.x, local.z);
  }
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

// The same opening carries the feet and constrains the camera. An exposed
// stair supports the feet without putting the commander under a roof.
[[nodiscard]] inline auto
building_passage_at(const BuildingFootprint& lot,
                    float x,
                    float z) -> Game::Units::LandmarkWalk::Passage {
  auto const& roof = lot.roof;
  auto const body = body_box_of(lot);
  auto const inset = body.local({.x = x, .z = z});
  if (roof.hall != Game::Units::LandmarkWalk::Hall::None) {
    return Game::Units::LandmarkWalk::passage_at(roof.hall, inset.x, inset.z);
  }
  bool const along_x = roof.porch || roof.ridge_along_z;
  float const across = roof.porch ? -inset.x : along_x ? inset.x : inset.z;
  float const front = along_x ? body.half_x : body.half_z;
  if (roof.arcade <= 0.0F || across < front - roof.arcade) {
    return {};
  }
  return {roof.arcade_floor,
          std::min(roof.arcade_ceiling, building_roof_height(lot, x, z))};
}

[[nodiscard]] inline auto building_height_at_level(const BuildingFootprint& lot,
                                                   float x,
                                                   float z,
                                                   float level) -> float {
  if (lot.roof.has_walk()) {
    auto const passage = building_passage_at(lot, x, z);
    if (passage.ceiling > 0.0F && level < passage.ceiling) {
      return passage.floor;
    }
  }
  return building_roof_height(lot, x, z);
}

[[nodiscard]] inline auto building_ceiling_at_level(const BuildingFootprint& lot,
                                                    float x,
                                                    float z,
                                                    float level) -> float {
  if (lot.roof.has_walk()) {
    float const lid = building_passage_at(lot, x, z).ceiling;
    if (lid > 0.0F && level < lid && std::isfinite(lid)) {
      return lid;
    }
  }
  return 0.0F;
}

[[nodiscard]] inline auto is_under_building_roof(const BuildingFootprint& lot,
                                                 float x,
                                                 float z,
                                                 float level) -> bool {
  return building_ceiling_at_level(lot, x, z, level) > 0.0F;
}

} // namespace Game::Systems
