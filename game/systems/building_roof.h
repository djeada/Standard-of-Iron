#pragma once

#include <algorithm>
#include <cmath>
#include <ranges>
#include <span>

#include "building_collision_registry.h"
#include "game/core/wall_walk_geometry.h"
#include "game/units/building_body.h"
#include "game/visuals/town_layout.h"
#include "game/visuals/vessels.h"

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

// The stock yard extends beyond the barracks. Keep its entrance and the
// lanes between its dividers open, including for soldiers moving under orders.
template <typename Visit>
void for_each_yard_obstacle(const BuildingFootprint& building,
                            const Game::Visuals::Town::StockYardLot::StockCounts& stock,
                            Visit&& visit) {
  namespace Yard = Game::Visuals::Town::StockYardLot;
  Yard::for_each_boundary(
      [&](int axis, float across, float from, float to, float half, float top) {
        float const middle = (from + to) * 0.5F;
        float const run = (to - from) * 0.5F;
        float const base = half * 1.18F;
        auto const plan = axis == 0 ? BuildingPlan{middle, across, run, base}
                                    : BuildingPlan{across, middle, base, run};
        visit(Mass{.ground = box_on(building, plan), .top = top});
      },
      [&](float x, float z, float half, float top) {
        visit(Mass{.ground = box_on(building, {x, z, half, half}),
                   .top = top + half * 0.80F});
      });

  auto const stand = [&](float x, float z, float hx, float hz, float top) {
    visit(Mass{.ground = box_on(building, {x, z, hx, hz}), .top = top});
  };
  using Yard::StockLoad;
  auto const count = [&](StockLoad load) {
    return stock.at(static_cast<std::size_t>(load));
  };
  for (auto const& jar : Yard::k_jars) {
    stand(jar.x, jar.z, jar.radius, jar.radius, jar.base + jar.height);
  }
  for (std::size_t i = 0; i < count(StockLoad::Wood); ++i) {
    auto const& log = Yard::k_logs.at(i);
    stand(log.x, log.z, log.half_x, log.half_z * 1.012F, log.y + log.half_y);
  }
  for (std::size_t i = 0; i < count(StockLoad::Stone); ++i) {
    auto const& stone = Yard::k_stones.at(i);
    // The tiny turn of each stone fits in its projection onto the yard axes.
    float const turn = std::abs(stone.yaw) * 0.017453293F;
    stand(stone.x,
          stone.z,
          stone.half_x + stone.half_z * turn,
          stone.half_z + stone.half_x * turn,
          stone.y + stone.half_y);
  }
  if (int const pieces = count(StockLoad::Iron); pieces > 0) {
    auto const heap = Yard::ore_heap(pieces);
    // Allow for loose lumps projecting beyond the slope of the heap.
    float const radius = heap.radius + 0.10F;
    stand(heap.x, heap.z, radius, radius, heap.base + heap.height + 0.09F);
  }
  for (std::size_t i = 0; i < count(StockLoad::Food); ++i) {
    auto const& sack = Yard::k_sacks.at(i);
    stand(sack.x, sack.z, sack.radius, sack.radius, sack.base + sack.height * 1.09F);
  }
}

// Individual piers need a circle against the whole shaft. Point samples
// around a shoulder can step right over a narrow pole.
template <typename Visit>
void for_each_column(const BuildingFootprint& building, Visit&& visit) {
  auto const column = [&](float x, float z, float half, float top) {
    visit(Mass{.ground = box_on(building, {x, z, half, half}), .top = top});
  };
  auto const& roof = building.roof;
  namespace Walk = Game::Units::LandmarkWalk;
  if (roof.hall == Walk::Hall::Senate) {
    namespace Hall = Walk::Senate;
    for (float side : {-1.0F, 1.0F}) {
      for (float x : Hall::k_column_x) {
        column(side * x,
               Hall::k_column_z,
               Hall::k_column_half,
               Hall::k_porch_ceiling * Walk::k_vertical);
      }
    }
  } else if (roof.hall == Walk::Hall::Palace) {
    namespace Hall = Walk::Palace;
    for (float side : {-1.0F, 1.0F}) {
      for (float z : Hall::k_column_z) {
        column(side * Hall::k_column_x,
               z,
               Hall::k_column_half,
               Hall::k_ceiling * Walk::k_vertical);
      }
    }
  } else if (roof.hall == Walk::Hall::Pantheon) {
    namespace Hall = Walk::Pantheon;
    for (float side : {-1.0F, 1.0F}) {
      for (auto const& pier : Hall::k_columns) {
        column(side * pier.x,
               pier.z,
               Hall::k_column_half,
               Hall::k_porch_ceiling * Walk::k_vertical);
      }
    }
  } else if (roof.layout == BuildingLayout::RomanTemple) {
    namespace Temple = Game::Visuals::Town::RomanTempleLot;
    constexpr auto scale = Game::Units::building_spawn_scale("temple");
    constexpr float h = scale.horizontal * Temple::k_mesh_scale;
    for (float x : Temple::k_porch_x) {
      for (float z : Temple::k_porch_z) {
        column(x * h, z * h, Temple::k_column_half * h, roof.arcade_ceiling);
      }
    }
    for (float side : {-1.0F, 1.0F}) {
      column(Temple::k_pole_x * h,
             side * Temple::k_pole_z * h,
             0.024F * h,
             (Temple::k_podium + 0.88F) * scale.vertical * Temple::k_mesh_scale);
    }
  } else if (roof.layout == BuildingLayout::PunicTemple) {
    namespace Temple = Game::Visuals::Town::PunicTempleLot;
    constexpr auto scale = Game::Units::building_spawn_scale("temple");
    constexpr float mesh = Game::Visuals::Town::TempleStair::k_mesh_scale;
    constexpr float h = scale.horizontal * mesh;
    for (float side : {-1.0F, 1.0F}) {
      column(Temple::k_pillar_x * h,
             side * Temple::k_pillar_z * h,
             0.135F * h,
             (Temple::k_podium + Temple::k_pillar_height * mesh) * scale.vertical);
    }
  } else if (roof.arcade > 0.0F) {
    namespace Market = Game::Visuals::Town::MarketLot;
    constexpr float h = Game::Units::building_spawn_scale("marketplace").horizontal;
    for (float x : Market::k_columns) {
      column(x * h,
             Market::k_column_z * h,
             Market::k_column_radius * 1.42F * h,
             roof.arcade_ceiling);
    }
  }
}

// Calls visit(mass) for each block outside or beneath the roof profile,
// turned with the lot. Heights are relative to its foundation.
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
  if (building.roof.has_walk()) {
    for_each_column(building, visit);
  }
  if (building.roof.has_stock_yard()) {
    namespace Yard = Game::Visuals::Town::StockYardLot;
    for_each_yard_obstacle(building, building.stock, visit);
    constexpr float end = Yard::k_open_x + 0.15F;
    constexpr BuildingPlan floor{(Yard::k_rear_x + end) * 0.5F,
                                 Yard::k_center_z,
                                 (end - Yard::k_rear_x) * 0.5F,
                                 Yard::k_side_z};
    visit(Mass{.ground = box_on(building, floor), .top = Yard::k_floor});
  }
  if (building.roof.dock && !building.roof.battered) {
    namespace Quay = Game::Visuals::Town::DockLot;
    auto const stand = [&](const Game::Visuals::Town::Block& block) {
      constexpr auto scale = Game::Units::building_spawn_scale("marketplace");
      constexpr float h = scale.horizontal;
      visit(Mass{
          .ground = box_on(
              building, {block.x * h, block.z * h, block.half_x * h, block.half_z * h}),
          .top = block.top * scale.vertical});
    };
    stand(Quay::k_mast);
    stand(Quay::k_fire_stand);
    stand(Quay::k_bollard);
    auto other = Quay::k_bollard;
    other.x = -other.x;
    stand(other);
    if (Game::Visuals::Vessels::dock_trade(building.center_x, building.center_z) ==
        Game::Visuals::Vessels::k_fishing_dock) {
      stand(Quay::k_net_rack);
    }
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
  if (building.roof.layout == BuildingLayout::Farm) {
    // The crops and the low boundary are passable. Only the store is solid.
    auto const& store = building.roof.crowns.front();
    visit(box_on(building, {store.x, store.z, store.half_x, store.half_z}));
    return;
  }
  if (!building.wall_link) {
    visit(house);
    if (building.roof.has_stock_yard()) {
      // Troops keep out of the bays whatever lies in them: every load that comes in
      // would otherwise send the whole army looking for new paths.
      for_each_yard_obstacle(building,
                             Game::Visuals::Town::StockYardLot::k_full_stores,
                             [&](const Mass& wall) { visit(wall.ground); });
    }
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
  if (roof.layout == BuildingLayout::RomanAtrium) {
    // The mitred slopes meet on the diagonals. Inside the lip there is sky.
    float const edge = std::max(std::abs(local.x), std::abs(local.z));
    float const inset = std::max(0.0F, roof.walls.half_x - edge);
    if (inset > roof.half_run) {
      return roof.crowns.front().top;
    }
    return roof.eave - roof.rise * inset / roof.half_run;
  }
  float const across = roof.ridge_along_z ? local.x : local.z;
  // A loft on a hall or a tower over a veranda wins wherever they overlap.
  float highest = 0.0F;
  for (auto const& crown : roof.crowns) {
    if (crown.top > 0.0F && std::abs(local.x - crown.x) <= crown.half_x &&
        std::abs(local.z - crown.z) <= crown.half_z) {
      float const off = crown.ridge_along_z ? local.x - crown.x : local.z - crown.z;
      float const half = crown.ridge_along_z ? crown.half_x : crown.half_z;
      highest =
          std::max(highest, crown.top + crown.rise * (1.0F - std::abs(off) / half));
    }
  }
  if (highest > 0.0F) {
    return highest;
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
  if (roof.layout == BuildingLayout::RomanTemple ||
      roof.layout == BuildingLayout::PunicTemple) {
    namespace Stair = Game::Visuals::Town::TempleStair;
    namespace Walk = Game::Units::LandmarkWalk;
    constexpr auto scale = Game::Units::building_spawn_scale("temple");
    constexpr float h = scale.horizontal * Stair::k_mesh_scale;
    constexpr float v = scale.vertical * Stair::k_mesh_scale;
    constexpr float start = Stair::k_first - Stair::k_nosing;
    auto const local = body.into_body(x - lot.center_x, z - lot.center_z);
    float const distance = local.x / h - start;
    float const half = roof.porch ? Stair::k_roman_half : Stair::k_punic_half;
    if (distance < Stair::k_count * Stair::k_run && std::abs(local.z) <= half * h) {
      return {Walk::stair(distance,
                          Stair::k_count * Stair::k_run,
                          Stair::k_count,
                          Stair::k_count * Stair::k_rise * v),
              Walk::k_sky};
    }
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
