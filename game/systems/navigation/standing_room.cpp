#include "standing_room.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ranges>

#include "game/map/bridge_geometry.h"
#include "game/map/scatter/world_prop_clearance_index.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "pathfinding.h"
#include "systems/building_collision_registry.h"
#include "systems/nav_grid_types.h"

namespace Game::Systems {

auto StandingRoom::depth_in_houses(float x, float z, float radius) -> float {
  auto const& bodies = Pathfinding::building_collisions().solid_bodies();
  float deepest = 0.0F;
  bodies.for_each_near({.x = x, .z = z}, radius, [&](std::uint32_t index) {
    deepest = std::max(deepest, bodies.boxes()[index].overlap_depth(x, z, radius));
  });
  return deepest;
}

namespace {

auto depth_in_bridge_rails(const Game::Map::TerrainHeightMap& ground,
                           float x,
                           float z,
                           float radius) -> float {
  float deepest = 0.0F;
  for (auto const& bridge : ground.get_bridges()) {
    auto const at = Game::Map::bridge_coordinates(bridge, x, z);
    if (at.length > 0.0F) {
      auto const profile =
          Game::Map::bridge_profile_at(bridge, ground.get_tile_size(), at.along);
      deepest = std::max(
          deepest, Game::Map::bridge_rail_penetration(profile, at.across, radius));
    }
  }
  return deepest;
}

// Nobody steps across a rail, so a square it runs through belongs to neither side of
// it.
auto rail_runs_through(const Game::Map::TerrainHeightMap& ground,
                       float x,
                       float z,
                       float half_side) -> bool {
  return std::ranges::any_of(
      ground.get_bridges(), [&](const Game::Map::Bridge& bridge) {
        auto const at = Game::Map::bridge_coordinates(bridge, x, z);
        if (at.length <= 0.0F) {
          return false;
        }
        auto const profile =
            Game::Map::bridge_profile_at(bridge, ground.get_tile_size(), at.along);
        auto const run = bridge.end - bridge.start;
        float const reach =
            half_side * std::max(std::abs(run.x()), std::abs(run.z())) / at.length;
        return profile.rail_height > 0.0F &&
               std::abs(at.across - profile.rail_centre) <= reach;
      });
}

} // namespace

StandingRoom::StandingRoom(const Game::Map::TerrainService* terrain)
    : m_ground(terrain != nullptr ? terrain->get_height_map() : nullptr) {
  if (m_ground != nullptr) {
    m_props = Game::Map::shared_world_prop_clearance_index(*terrain);
  }
}

auto StandingRoom::depth(float x, float z, float radius) const -> float {
  float const in_houses = depth_in_houses(x, z, radius);
  if (m_ground == nullptr) {
    return in_houses;
  }
  return std::max({in_houses,
                   depth_in_bridge_rails(*m_ground, x, z, radius),
                   m_props->walker_overlap_depth(x, z, radius)});
}

auto StandingRoom::for_one_man(float x, float z, float half_side) const -> bool {
  auto const fits = [&](float place_x, float place_z) {
    return depth(place_x, place_z, k_person_body_radius) <= 0.0F;
  };
  if (m_ground != nullptr && rail_runs_through(*m_ground, x, z, half_side)) {
    return false;
  }
  if (fits(x, z)) {
    return true;
  }
  // Looked for at so many places along each side, from edge to edge.
  constexpr int k_places = 5;
  float const step = 2.0F * half_side / static_cast<float>(k_places - 1);
  for (int row = 0; row < k_places; ++row) {
    for (int column = 0; column < k_places; ++column) {
      if (fits(x - half_side + (step * static_cast<float>(column)),
               z - half_side + (step * static_cast<float>(row)))) {
        return true;
      }
    }
  }
  return false;
}

} // namespace Game::Systems
