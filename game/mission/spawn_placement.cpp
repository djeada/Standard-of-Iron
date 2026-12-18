#include "game/mission/spawn_placement.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "game/core/ambient_session.h"
#include "game/core/component_core.h"
#include "game/core/component_structures.h"
#include "game/core/death_sequence.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/owner_registry.h"
#include "game/systems/undead_awakening_system.h"

namespace Game::Mission {
namespace {

constexpr float k_gap = 0.3F;
constexpr int k_footprint_probes = 8;
constexpr float k_two_pi = 6.2831853F;

struct Occupied {
  QVector3D centre;
  float radius;
};

auto collect_occupied(Engine::Core::World& world,
                      Engine::Core::EntityID exclude) -> std::vector<Occupied> {
  std::vector<Occupied> occupied;
  world.each<Engine::Core::MovementComponent>([&](Engine::Core::EntityID other,
                                                  Engine::Core::MovementComponent&) {
    if (other == exclude || world.has<Engine::Core::BuildingComponent>(other)) {
      return;
    }
    const auto* transform = world.try_get<Engine::Core::TransformComponent>(other);
    if (transform == nullptr) {
      return;
    }
    occupied.push_back({QVector3D(transform->position.x, 0.0F, transform->position.z),
                        Game::Systems::CommandService::get_unit_radius(world, other)});
  });
  return occupied;
}

} // namespace

auto find_free_ground_near(Engine::Core::World& world,
                           Engine::Core::EntityID placed,
                           const QVector3D& origin,
                           BuildingFootprints buildings) -> std::optional<QVector3D> {
  const float radius = Game::Systems::CommandService::get_unit_radius(world, placed);
  Game::Systems::BodyProfile ground;
  if (buildings != BuildingFootprints::Trust) {
    ground.radius = radius;
    ground.stops_at_building_facade = true;
  }
  if (const auto* movement = world.try_get<Engine::Core::MovementComponent>(placed)) {
    ground.passability = movement->get_can_enter_forest()
                             ? Game::Systems::Pathfinding::Passability::Light
                             : Game::Systems::Pathfinding::Passability::Heavy;
  }

  auto probe_body = ground;
  if (buildings == BuildingFootprints::Garrison) {
    // The centre already checks the full formation against the walls. Check
    // the ground beneath its ranks without adding the whole radius again.
    probe_body.radius = 0.0F;
  }
  const std::vector<Occupied> occupied = collect_occupied(world, placed);

  const auto* undead = world.get_system<Game::Systems::UndeadAwakeningSystem>();
  const bool authored_inside_a_zone =
      undead != nullptr && undead->would_wake_a_zone(origin.x(), origin.z(), 0.0F);
  const auto wakes_the_dead = [&](const QVector3D& centre) {
    return undead != nullptr && !authored_inside_a_zone &&
           undead->would_wake_a_zone(centre.x(), centre.z(), radius);
  };

  const auto& buildings_registry =
      *Game::Session::services_for(world).building_collision;
  const auto reachable = [&](const QVector3D& centre) {
    return !buildings_registry.segment_crosses_wall(
        origin.x(), origin.z(), centre.x(), centre.z());
  };
  const auto fits = [&](const QVector3D& centre) {
    if (wakes_the_dead(centre) ||
        !Game::Systems::Walkability::can_stand(centre, ground)) {
      return false;
    }
    if (!reachable(centre)) {
      return false;
    }
    for (int probe = 0; probe < k_footprint_probes; ++probe) {
      const float angle =
          static_cast<float>(probe) * k_two_pi / static_cast<float>(k_footprint_probes);
      const QVector3D edge(centre.x() + (std::sin(angle) * radius * 0.6F),
                           0.0F,
                           centre.z() + (std::cos(angle) * radius * 0.6F));
      if (!Game::Systems::Walkability::can_stand(edge, probe_body)) {
        return false;
      }
    }
    return std::none_of(occupied.begin(), occupied.end(), [&](const Occupied& other) {
      return (other.centre - centre).length() < other.radius + radius + k_gap;
    });
  };

  const QVector3D centre(origin.x(), 0.0F, origin.z());
  const float step = std::max(0.5F, radius * 0.5F);
  for (int ring = 0; ring <= k_spawn_search_rings; ++ring) {
    const float distance = step * static_cast<float>(ring);
    const int samples =
        ring == 0
            ? 1
            : std::max(6, static_cast<int>(std::ceil(k_two_pi * distance / step)));
    for (int sample = 0; sample < samples; ++sample) {
      const float angle =
          static_cast<float>(sample) * k_two_pi / static_cast<float>(samples);
      const QVector3D candidate(centre.x() + (std::sin(angle) * distance),
                                0.0F,
                                centre.z() + (std::cos(angle) * distance));
      if (fits(candidate)) {
        return candidate;
      }
    }
  }
  return std::nullopt;
}

auto place_clear_of_units(Engine::Core::World& world,
                          Engine::Core::EntityID placed,
                          const QVector3D& origin,
                          BuildingFootprints buildings) -> std::optional<QVector3D> {
  auto* transform = world.try_get<Engine::Core::TransformComponent>(placed);
  if (transform == nullptr) {
    return std::nullopt;
  }
  const auto free_ground = find_free_ground_near(world, placed, origin, buildings);
  if (!free_ground.has_value()) {
    return std::nullopt;
  }
  transform->position.x = free_ground->x();
  transform->position.z = free_ground->z();
  return free_ground;
}

namespace {

// Beyond a unit's own vision the fog hides an enemy, but the player's camera
// still sees friendly troops anywhere on screen, so allied arrivals keep a
// wider berth from the player's men.
constexpr float k_sight_margin = 6.0F;
constexpr float k_allied_arrival_clearance = 32.0F;
constexpr float k_arrival_search_step = 3.0F;
constexpr float k_arrival_search_reach = 66.0F;
constexpr float k_degrees = 0.017453292519943295F;
// An entry this close to the map's border is already out of the world: troops
// authored there walk in from beyond the edge, so they keep their road or
// pass instead of being sent around the map to find a blind spot.
constexpr float k_map_edge_entry_cells = 4.0F;
// A company forms up within this many cells of where it arrives, and may not
// be sent more than this far up a slope to stay hidden.
constexpr int k_arrival_open_cells = 3;
constexpr float k_arrival_rise_limit = 0.75F;
constexpr std::array<float, 13> k_arrival_bearings = {0.0F,
                                                      20.0F,
                                                      -20.0F,
                                                      40.0F,
                                                      -40.0F,
                                                      60.0F,
                                                      -60.0F,
                                                      90.0F,
                                                      -90.0F,
                                                      120.0F,
                                                      -120.0F,
                                                      150.0F,
                                                      -150.0F};

struct Watcher {
  float x;
  float z;
  float sight;
};

} // namespace

namespace {

auto collect_watchers(Engine::Core::World& world,
                      int arriving_owner) -> std::vector<Watcher> {
  auto const& owners = *Game::Session::services_for(world).owners;
  int const local_owner = owners.get_local_player_id();
  bool const arriving_friend =
      arriving_owner == local_owner || owners.are_allies(arriving_owner, local_owner);

  std::vector<Watcher> watchers;
  for (auto [id, unit, transform] :
       world.view<const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent>()) {
    if (unit.health <= 0 || (unit.owner_id != local_owner &&
                             !owners.are_allies(unit.owner_id, local_owner))) {
      continue;
    }
    auto const* entity = world.get_entity(id);
    if (entity == nullptr || !Engine::Core::is_live_entity(*entity)) {
      continue;
    }
    float sight = std::max(0.0F, unit.vision_range) + k_sight_margin;
    if (arriving_friend) {
      sight = std::max(sight, k_allied_arrival_clearance);
    }
    watchers.push_back({transform.position.x, transform.position.z, sight});
  }
  return watchers;
}

auto exposure_to(const std::vector<Watcher>& watchers, const QVector3D& at) -> float {
  float worst = -1.0e9F;
  for (auto const& watcher : watchers) {
    float const distance = std::hypot(at.x() - watcher.x, at.z() - watcher.z);
    worst = std::max(worst, watcher.sight - distance);
  }
  return worst;
}

} // namespace

auto arrival_exposure(Engine::Core::World& world,
                      const QVector3D& at,
                      int arriving_owner) -> float {
  return exposure_to(collect_watchers(world, arriving_owner), at);
}

auto arrival_ground_is_open(Engine::Core::World& world,
                            const QVector3D& at,
                            const QVector3D& entry) -> bool {
  if (auto* pathfinder = Game::Systems::NavGrid::get_pathfinder()) {
    Game::Systems::Point const cell =
        Game::Systems::NavGrid::world_to_grid(at.x(), at.z());
    for (int dz = -k_arrival_open_cells; dz <= k_arrival_open_cells; ++dz) {
      for (int dx = -k_arrival_open_cells; dx <= k_arrival_open_cells; ++dx) {
        int const x = cell.x + dx;
        int const z = cell.y + dz;
        if (x < 0 || z < 0 || x >= pathfinder->grid_width() ||
            z >= pathfinder->grid_height() || !pathfinder->is_terrain_walkable(x, z)) {
          return false;
        }
      }
    }
  }
  auto const& terrain = Game::Session::session_for(world).terrain();
  if (terrain.is_initialized() &&
      terrain.get_terrain_height(at.x(), at.z()) >
          terrain.get_terrain_height(entry.x(), entry.z()) + k_arrival_rise_limit) {
    return false;
  }
  return true;
}

auto find_hidden_arrival(Engine::Core::World& world,
                         const QVector3D& entry,
                         const QVector3D& destination,
                         int arriving_owner) -> QVector3D {
  std::vector<Watcher> const watchers = collect_watchers(world, arriving_owner);
  auto const exposure = [&watchers](const QVector3D& at) {
    return exposure_to(watchers, at);
  };
  if (watchers.empty() || exposure(entry) <= 0.0F) {
    return entry;
  }

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  if (pathfinder != nullptr) {
    Game::Systems::Point const cell =
        Game::Systems::NavGrid::world_to_grid(entry.x(), entry.z());
    float const edge_distance =
        static_cast<float>(std::min({cell.x,
                                     cell.y,
                                     pathfinder->grid_width() - 1 - cell.x,
                                     pathfinder->grid_height() - 1 - cell.y}));
    if (edge_distance <= k_map_edge_entry_cells) {
      return entry;
    }
  }
  Game::Systems::Point const entry_cell =
      Game::Systems::NavGrid::world_to_grid(entry.x(), entry.z());
  float back_x = entry.x() - destination.x();
  float back_z = entry.z() - destination.z();
  float const back_length = std::hypot(back_x, back_z);
  if (back_length < 1.0e-3F) {
    back_x = 0.0F;
    back_z = 1.0F;
  } else {
    back_x /= back_length;
    back_z /= back_length;
  }

  QVector3D best = entry;
  float best_exposure = exposure(entry);
  for (float reach = k_arrival_search_step; reach <= k_arrival_search_reach;
       reach += k_arrival_search_step) {
    for (float const bearing : k_arrival_bearings) {
      float const c = std::cos(bearing * k_degrees);
      float const s = std::sin(bearing * k_degrees);
      QVector3D const candidate(entry.x() + (((back_x * c) - (back_z * s)) * reach),
                                0.0F,
                                entry.z() + (((back_x * s) + (back_z * c)) * reach));
      if (!Game::Systems::NavGrid::is_world_position_walkable(candidate) ||
          !arrival_ground_is_open(world, candidate, entry)) {
        continue;
      }
      Game::Systems::Point const cell =
          Game::Systems::NavGrid::world_to_grid(candidate.x(), candidate.z());
      if (pathfinder != nullptr && !pathfinder->can_reach(cell, entry_cell)) {
        continue;
      }
      float const seen = exposure(candidate);
      if (seen <= 0.0F) {
        return candidate;
      }
      if (seen < best_exposure) {
        best_exposure = seen;
        best = candidate;
      }
    }
  }
  return best;
}

} // namespace Game::Mission
