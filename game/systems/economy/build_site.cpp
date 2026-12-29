#include "build_site.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <ranges>
#include <unordered_set>
#include <utility>
#include <vector>

#include "construction_cost_catalog.h"
#include "core/ambient_session.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/ownership_constants.h"
#include "core/world.h"
#include "map/terrain.h"
#include "map/terrain_service.h"
#include "systems/builder_product_types.h"
#include "systems/building_collision_registry.h"
#include "systems/formation_combat_geometry.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "units/spawn_type.h"

namespace Game::Systems {

namespace {

constexpr float k_site_margin = 0.35F;

constexpr float k_level_ground_tolerance = 0.85F;

constexpr float k_wall_ground_tolerance = 2.0F;

constexpr float k_field_ground_tolerance = 1.6F;

[[nodiscard]] auto tolerance_for(const std::string& building_type) -> float {
  if (building_type == "wall_segment" || building_type == "gate") {
    return k_wall_ground_tolerance;
  }

  if (building_type == "farm") {
    return k_field_ground_tolerance;
  }
  return k_level_ground_tolerance;
}

struct SiteFrame {
  float x{0.0F};
  float z{0.0F};
  float cos_yaw{1.0F};
  float sin_yaw{0.0F};
  float half_width{0.0F};
  float half_depth{0.0F};

  [[nodiscard]] auto to_world(float local_x,
                              float local_z) const -> std::pair<float, float> {
    return {x + (cos_yaw * local_x) + (sin_yaw * local_z),
            z - (sin_yaw * local_x) + (cos_yaw * local_z)};
  }
  [[nodiscard]] auto to_local(float world_x,
                              float world_z) const -> std::pair<float, float> {
    const float dx = world_x - x;
    const float dz = world_z - z;
    return {(cos_yaw * dx) - (sin_yaw * dz), (sin_yaw * dx) + (cos_yaw * dz)};
  }
};

[[nodiscard]] auto obstructed_by_a_prop(const Game::Map::TerrainService& terrain,
                                        const SiteFrame& frame) -> bool {
  const float reach = std::hypot(frame.half_width, frame.half_depth);
  for (const auto& prop : terrain.world_props()) {
    if (!Game::Map::is_solid_world_prop_type(prop.type)) {
      continue;
    }
    const float radius = Game::Map::world_prop_ground_radius(prop.type, prop.scale);
    const QVector3D at = terrain.world_prop_world_position(prop);
    if (std::abs(at.x() - frame.x) > reach + radius ||
        std::abs(at.z() - frame.z) > reach + radius) {
      continue;
    }
    const auto [local_x, local_z] = frame.to_local(at.x(), at.z());
    if (std::abs(local_x) < frame.half_width + radius &&
        std::abs(local_z) < frame.half_depth + radius) {
      return true;
    }
  }
  return false;
}

[[nodiscard]] auto
touches_water(const Game::Map::TerrainHeightMap& terrain, float x, float z) -> bool {
  for (const auto& river : terrain.get_river_segments()) {
    const QVector3D on_river = Game::Map::closest_point_on_segment(
        QVector3D(x, 0.0F, z), river.start, river.end);
    const float distance = std::hypot(on_river.x() - x, on_river.z() - z);
    if (distance <= Game::Map::river_bank_standing_half_width(river.width)) {
      return true;
    }
  }
  for (const auto& lake : terrain.get_lakes()) {
    if (Game::Map::point_in_lake(lake, x, z, Game::Map::k_water_bank_clearance)) {
      return true;
    }
  }
  return false;
}

[[nodiscard]] auto cell_verdict(const Game::Map::TerrainHeightMap& terrain,
                                float x,
                                float z) -> GroundVerdict {
  const int grid_x = static_cast<int>(
      std::lround((x / terrain.get_tile_size()) + (terrain.get_width() * 0.5F - 0.5F)));
  const int grid_z = static_cast<int>(std::lround(
      (z / terrain.get_tile_size()) + (terrain.get_height() * 0.5F - 0.5F)));
  if (grid_x < 0 || grid_z < 0 || grid_x >= terrain.get_width() ||
      grid_z >= terrain.get_height()) {
    return GroundVerdict::OffMap;
  }
  if (terrain.is_walkable(grid_x, grid_z)) {
    return GroundVerdict::Clear;
  }
  const auto type = terrain.getTerrainType(grid_x, grid_z);
  if (Game::Map::is_water_terrain(type)) {
    return GroundVerdict::Water;
  }
  if (type == Game::Map::TerrainType::Hill) {

    return GroundVerdict::Uneven;
  }
  return GroundVerdict::Impassable;
}

constexpr float k_wall_link_min_spacing = 0.75F * k_wall_link_spacing;

[[nodiscard]] auto rect_overlaps(const BuildingFootprint& footprint,
                                 float x,
                                 float z,
                                 float half_width,
                                 float half_depth) -> bool {
  const float other_half_width = footprint.width * 0.5F;
  const float other_half_depth = footprint.depth * 0.5F;
  return footprint.center_x - other_half_width < x + half_width &&
         footprint.center_x + other_half_width > x - half_width &&
         footprint.center_z - other_half_depth < z + half_depth &&
         footprint.center_z + other_half_depth > z - half_depth;
}

[[nodiscard]] auto
reserved_footprint(const std::string& building_type,
                   float x,
                   float z,
                   float facing_degrees,
                   Engine::Core::EntityID holder) -> BuildingFootprint {
  auto footprint =
      BuildingCollisionRegistry::describe_building(building_type, x, z, facing_degrees);
  footprint.entity_id = holder;
  return footprint;
}

[[nodiscard]] auto same_site(const BuildingFootprint& site,
                             const std::string& building_type,
                             float x,
                             float z) -> bool {
  constexpr float k_same_site_epsilon = 0.05F;
  return site.wall_link == is_wall_link_building_type(building_type) &&
         std::abs(site.center_x - x) < k_same_site_epsilon &&
         std::abs(site.center_z - z) < k_same_site_epsilon;
}

[[nodiscard]] auto reserves_ground(const std::string& product_type) -> bool {

  return !is_gather_builder_product(product_type) &&
         product_type != k_builder_product_repair &&
         product_type != k_builder_product_dismantle;
}

[[nodiscard]] auto pending_sites(const Engine::Core::World& world,
                                 std::span<const Engine::Core::EntityID> crew)
    -> std::vector<BuildingFootprint> {
  std::vector<BuildingFootprint> sites;
  const auto is_crew = [crew](Engine::Core::EntityID id) {
    return std::find(crew.begin(), crew.end(), id) != crew.end();
  };
  for (const auto id :
       world.entities_with<Engine::Core::BuilderProductionComponent>()) {
    const auto* builder = world.try_get<Engine::Core::BuilderProductionComponent>(id);
    if (builder == nullptr || is_crew(id)) {
      continue;
    }
    for (const auto& queued : builder->queued_structure_sites) {
      sites.push_back(reserved_footprint(
          queued.construction_type, queued.x, queued.z, queued.rotation_y, id));
    }
    if (!builder->has_construction_site || builder->construction_site_entity_id != 0 ||
        builder->product_type.empty() || !reserves_ground(builder->product_type)) {
      continue;
    }
    sites.push_back(reserved_footprint(builder->product_type,
                                       builder->construction_site_x,
                                       builder->construction_site_z,
                                       builder->construction_site_rotation_y,
                                       id));
  }
  for (const auto id :
       world.entities_with<Engine::Core::WallConstructionSiteComponent>()) {
    const auto* site = world.try_get<Engine::Core::WallConstructionSiteComponent>(id);
    const auto* transform = world.try_get<Engine::Core::TransformComponent>(id);
    if (site == nullptr || transform == nullptr) {
      continue;
    }
    sites.push_back(
        reserved_footprint(Game::Units::spawn_typeToString(site->product_type),
                           transform->position.x,
                           transform->position.z,
                           transform->rotation.y,
                           id));
  }
  return sites;
}

[[nodiscard]] auto site_occupied(const Engine::Core::World& world,
                                 const BuildingCollisionRegistry& collision,
                                 std::span<const BuildingFootprint> reserved,
                                 const std::string& building_type,
                                 float x,
                                 float z,
                                 float half_width,
                                 float half_depth,
                                 std::span<const Engine::Core::EntityID> ignored,
                                 bool replacement) -> bool {
  const bool wall_link = is_wall_link_building_type(building_type);
  const bool wall_tower = is_wall_tower_building_type(building_type);
  const auto blocked_by = [&](const BuildingFootprint& other) {
    if (std::ranges::find(ignored, other.entity_id) != ignored.end()) {
      return false;
    }

    const bool chained = (wall_link && (other.wall_link || other.wall_tower)) ||
                         (wall_tower && other.wall_link);
    if (chained) {

      const float dx = other.center_x - x;
      const float dz = other.center_z - z;
      return (dx * dx) + (dz * dz) < k_wall_link_min_spacing * k_wall_link_min_spacing;
    }
    return rect_overlaps(other, x, z, half_width, half_depth);
  };

  const float reach = std::max(half_width, half_depth);
  bool occupied = false;
  collision.for_each_building_in_region(
      x - reach, x + reach, z - reach, z + reach, [&](const BuildingFootprint& other) {
        // Spikes, snares and barrels reserve their own square but let units cross.
        const auto* unit = other.blocks_navigation
                               ? nullptr
                               : world.try_get<Engine::Core::UnitComponent>(other.entity_id);
        if (!occupied && (other.blocks_navigation ||
                          (unit && Game::Units::is_ground_trap(unit->spawn_type)))) {
          occupied = blocked_by(other);
        }
      });
  if (occupied) {
    return true;
  }
  if (std::any_of(reserved.begin(), reserved.end(), [&](const BuildingFootprint& site) {
        return (replacement || !same_site(site, building_type, x, z)) &&
               blocked_by(site);
      })) {
    return true;
  }
  return std::any_of(collision.authored_obstacles().begin(),
                     collision.authored_obstacles().end(),
                     [&](const BuildingFootprint& obstacle) {
                       return rect_overlaps(obstacle, x, z, half_width, half_depth);
                     });
}

// How far round a new building traffic may be sent before the ground on its
// sides counts as cut apart, and how much ground an area needs to be open
// country rather than a yard the building may close off.
constexpr int k_passage_detour_cells = 24;
constexpr int k_passage_open_area_cells = 1024;

// True when standing this building here would split the walkable ground around
// it into separate open areas that no longer meet within a short detour - a
// building dropped into a pass between hills, water, forest or other
// buildings. Closing off a small enclosed yard is fine. Fortifications are
// exempt, since closing ground is what walls are for, and so are fields: city
// maps lay their farmland in squares and between the wall rings.
[[nodiscard]] auto blocks_passage(std::span<const BuildingFootprint> reserved,
                                  const std::string& building_type,
                                  float x,
                                  float z,
                                  float facing_degrees) -> bool {
  // Siege engines are built on a site too, but roll away as units.
  const auto type = Game::Units::spawn_typeFromString(building_type);
  if (!type || !Game::Units::is_building_spawn(*type) ||
      *type == Game::Units::SpawnType::WallLadder ||
      *type == Game::Units::SpawnType::Farm ||
      *type == Game::Units::SpawnType::Barricade || Game::Units::is_ground_trap(*type) ||
      is_wall_link_building_type(building_type) ||
      is_wall_tower_building_type(building_type)) {
    return false;
  }
  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder == nullptr) {
    return false;
  }
  pathfinder->update_navigation_grid();

  const auto padded = [&](const BuildingFootprint& footprint) {
    return pathfinder->cells_covering(footprint.center_x,
                                      footprint.center_z,
                                      (footprint.width * 0.5F) + footprint.grid_padding,
                                      (footprint.depth * 0.5F) +
                                          footprint.grid_padding);
  };
  const auto size = BuildingCollisionRegistry::axis_aligned_size(
      BuildingCollisionRegistry::get_building_size(building_type), facing_degrees);
  BuildingFootprint site(x, z, size.width, size.depth, 0, 0);
  site.grid_padding =
      BuildingCollisionRegistry::get_building_grid_padding(building_type);
  const CellRange own = padded(site);

  std::vector<CellRange> pending;
  pending.reserve(reserved.size());
  for (const auto& other : reserved) {
    pending.push_back(padded(other));
  }

  const auto inside = [](const CellRange& range, int cell_x, int cell_z) {
    return cell_x >= range.min_x && cell_x <= range.max_x && cell_z >= range.min_z &&
           cell_z <= range.max_z;
  };
  const auto walkable = [&](int cell_x, int cell_z, bool built) {
    return !(built && inside(own, cell_x, cell_z)) &&
           std::none_of(
               pending.begin(),
               pending.end(),
               [&](const CellRange& range) { return inside(range, cell_x, cell_z); }) &&
           pathfinder->is_walkable(cell_x, cell_z, Pathfinding::Passability::Light);
  };
  constexpr std::array<std::array<int, 2>, 4> k_steps{
      {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
  const auto key = [](int cell_x, int cell_z) {
    return (static_cast<std::int64_t>(cell_z) << 32) |
           static_cast<std::uint32_t>(cell_x);
  };

  // Flood from a cell, staying inside `bounds`, until `limit` cells are found.
  const auto flood = [&](int from_x,
                         int from_z,
                         bool built,
                         const CellRange& bounds,
                         std::size_t limit,
                         std::unordered_set<std::int64_t>& reached) {
    std::vector<std::pair<int, int>> stack{{from_x, from_z}};
    reached.insert(key(from_x, from_z));
    while (!stack.empty() && reached.size() < limit) {
      const auto [at_x, at_z] = stack.back();
      stack.pop_back();
      for (const auto& step : k_steps) {
        const int next_x = at_x + step[0];
        const int next_z = at_z + step[1];
        if (inside(bounds, next_x, next_z) && walkable(next_x, next_z, built) &&
            reached.insert(key(next_x, next_z)).second) {
          stack.emplace_back(next_x, next_z);
        }
      }
    }
  };

  const CellRange window{.min_x = own.min_x - k_passage_detour_cells,
                         .max_x = own.max_x + k_passage_detour_cells,
                         .min_z = own.min_z - k_passage_detour_cells,
                         .max_z = own.max_z + k_passage_detour_cells};
  const CellRange everywhere{.min_x = std::numeric_limits<int>::min(),
                             .max_x = std::numeric_limits<int>::max(),
                             .min_z = std::numeric_limits<int>::min(),
                             .max_z = std::numeric_limits<int>::max()};
  const auto k_unbounded = std::numeric_limits<std::size_t>::max();

  // Rim cells that meet within the detour window are one area; an area only
  // counts when it opens onto real country, not a closed yard.
  const auto open_areas = [&](bool built) {
    std::unordered_set<std::int64_t> joined;
    int areas = 0;
    for (int cell_z = own.min_z - 1; cell_z <= own.max_z + 1; ++cell_z) {
      for (int cell_x = own.min_x - 1; cell_x <= own.max_x + 1; ++cell_x) {
        if (inside(own, cell_x, cell_z) || !walkable(cell_x, cell_z, built) ||
            joined.contains(key(cell_x, cell_z))) {
          continue;
        }
        flood(cell_x, cell_z, built, window, k_unbounded, joined);
        std::unordered_set<std::int64_t> country;
        flood(cell_x, cell_z, built, everywhere, k_passage_open_area_cells, country);
        if (country.size() >= k_passage_open_area_cells) {
          ++areas;
        }
      }
    }
    return areas;
  };
  return open_areas(true) > open_areas(false);
}

auto assess_ground(const Engine::Core::World& world,
                   std::span<const BuildingFootprint> reserved,
                   const std::string& building_type,
                   float x,
                   float z,
                   std::span<const Engine::Core::EntityID> ignored,
                   float facing_degrees,
                   bool replacement = false) -> GroundVerdict {
  const auto size = BuildingCollisionRegistry::axis_aligned_size(
      BuildingCollisionRegistry::get_building_size(building_type), facing_degrees);
  const float half_width = (size.width * 0.5F) + k_site_margin;
  const float half_depth = (size.depth * 0.5F) + k_site_margin;

  const auto& collision = *Game::Session::services_for(world).building_collision;
  if (site_occupied(world,
                    collision,
                    reserved,
                    building_type,
                    x,
                    z,
                    half_width,
                    half_depth,
                    ignored,
                    replacement)) {
    return GroundVerdict::Occupied;
  }

  const auto& terrain_service = *Game::Session::services_for(world).terrain;
  const auto* terrain = terrain_service.get_height_map();
  const auto type = Game::Units::spawn_typeFromString(building_type);
  const bool field_defence = type && Game::Units::is_field_defence(*type);
  const auto own = BuildingCollisionRegistry::get_building_size(building_type);
  constexpr float k_deg_to_rad = 3.14159265F / 180.0F;
  SiteFrame frame;
  frame.x = x;
  frame.z = z;
  frame.cos_yaw = std::cos(facing_degrees * k_deg_to_rad);
  frame.sin_yaw = std::sin(facing_degrees * k_deg_to_rad);
  frame.half_width = (own.width * 0.5F) + k_site_margin;
  frame.half_depth = (own.depth * 0.5F) + k_site_margin;

  const float step =
      terrain != nullptr ? std::max(terrain->get_tile_size(), 0.5F) : 1.0F;
  const int steps_x = std::max(1, static_cast<int>(std::ceil(frame.half_width / step)));
  const int steps_z = std::max(1, static_cast<int>(std::ceil(frame.half_depth / step)));

  float lowest = std::numeric_limits<float>::max();
  float highest = std::numeric_limits<float>::lowest();

  for (int ix = -steps_x; ix <= steps_x; ++ix) {
    for (int iz = -steps_z; iz <= steps_z; ++iz) {
      const auto [sample_x, sample_z] = frame.to_world(
          frame.half_width * static_cast<float>(ix) / static_cast<float>(steps_x),
          frame.half_depth * static_cast<float>(iz) / static_cast<float>(steps_z));

      if (terrain != nullptr) {
        const float reach_x = terrain->get_width() * terrain->get_tile_size() * 0.5F;
        const float reach_z = terrain->get_height() * terrain->get_tile_size() * 0.5F;
        if (std::abs(sample_x) > reach_x || std::abs(sample_z) > reach_z) {
          return GroundVerdict::OffMap;
        }
        // Every corner must be supported. A bridge does not waive bank checks
        // for regular buildings or for a device hanging off the deck.
        if (field_defence && terrain->isOnBridge(sample_x, sample_z)) {
          const auto deck = terrain->getBridgeDeckHeight(sample_x, sample_z);
          if (deck) {
            lowest = std::min(lowest, *deck);
            highest = std::max(highest, *deck);
            continue;
          }
        }
        if (touches_water(*terrain, sample_x, sample_z)) {
          return GroundVerdict::Water;
        }
        if (const auto cell = cell_verdict(*terrain, sample_x, sample_z);
            cell != GroundVerdict::Clear) {
          return cell;
        }
        const float height = terrain->get_height_at(sample_x, sample_z);
        lowest = std::min(lowest, height);
        highest = std::max(highest, height);
      }
    }
  }

  if (obstructed_by_a_prop(terrain_service, frame)) {
    return GroundVerdict::Impassable;
  }

  if (terrain != nullptr && highest - lowest > tolerance_for(building_type)) {
    return GroundVerdict::Uneven;
  }

  if (blocks_passage(reserved, building_type, x, z, facing_degrees)) {
    return GroundVerdict::BlocksPassage;
  }

  return GroundVerdict::Clear;
}

} // namespace

auto assess_ground(const Engine::Core::World& world,
                   const std::string& building_type,
                   float x,
                   float z,
                   Engine::Core::EntityID ignore_entity_id,
                   float facing_degrees,
                   std::span<const Engine::Core::EntityID> crew) -> GroundVerdict {
  const auto reserved = pending_sites(world, crew);
  return assess_ground(world,
                       reserved,
                       building_type,
                       x,
                       z,
                       ignore_entity_id ? std::span(&ignore_entity_id, 1)
                                        : std::span<const Engine::Core::EntityID>{},
                       facing_degrees);
}

auto assess_fortification_site(Engine::Core::World& world,
                               int owner_id,
                               NationID nation_id,
                               WallGridPosition target,
                               bool gate,
                               float rotation_y,
                               std::span<const Engine::Core::EntityID> crew,
                               Engine::Core::EntityID site_id) -> FortificationSite {
  using Network = WallNetworkService;
  Network::OwnerOccupancyMap connections;
  Network::build_connection_occupancy(world, connections);
  const auto& owned = connections[owner_id];
  FortificationSite site;
  const auto mask = Network::compute_connection_mask(owned, target.x, target.z);
  site.appearance = Network::resolve_gate_appearance(nation_id, mask, rotation_y);
  const float facing = site.appearance.rotation_y;
  if (!Network::replacement_walls(
          world, owner_id, target, gate, facing, site_id, site.replaced) ||
      (!site.replaced.empty() && !dismantle_info("wall_segment").allowed)) {
    site.replaced.clear();
    return site;
  }
  if (gate) {
    const auto transverse =
        Engine::Core::GateComponent::spans_x_axis(facing)
            ? Network::k_connection_north | Network::k_connection_south
            : Network::k_connection_east | Network::k_connection_west;
    for (const auto id : site.replaced) {
      const auto& at = world.try_get<Engine::Core::TransformComponent>(id)->position;
      const auto cell = Network::snap_world_position(at.x, at.z);
      if (Network::compute_connection_mask(owned, cell.x, cell.z) & transverse) {
        return site;
      }
    }
  }

  // At completion only this reservation and the eligible walls may overlap.
  auto reserved = pending_sites(world, {});
  std::erase_if(reserved,
                [site_id](const auto& other) { return other.entity_id == site_id; });
  const auto point = NavGrid::grid_to_world({target.x, target.z});
  const std::string product = gate ? "wall_gate" : "defense_tower";
  site.verdict = assess_ground(
      world, reserved, product, point.x(), point.z(), site.replaced, facing, true);
  if (site.verdict == GroundVerdict::Clear) {
    site.blocked_by_troops = troops_stand_on(
        world, product, point.x(), point.z(), facing, crew, !site.replaced.empty());
  }
  return site;
}

auto find_clear_site(const Engine::Core::World& world,
                     const std::string& building_type,
                     const QVector3D& wanted,
                     float search_radius,
                     float facing_degrees,
                     std::span<const Engine::Core::EntityID> crew,
                     std::span<const SiteKeepOut> keep_out,
                     bool clear_of_troops,
                     const SiteAcceptor& acceptable) -> std::optional<QVector3D> {
  const auto reserved = pending_sites(world, crew);
  const auto size = BuildingCollisionRegistry::get_building_size(building_type);
  const float own_reach = (0.5F * std::max(size.width, size.depth)) + k_site_margin;
  const auto kept_out = [&](float x, float z) {
    return std::any_of(keep_out.begin(), keep_out.end(), [&](const SiteKeepOut& disc) {
      const float dx = disc.x - x;
      const float dz = disc.z - z;
      const float reach = disc.radius + own_reach;
      return (dx * dx) + (dz * dz) < reach * reach;
    });
  };
  const auto usable = [&](float x, float z) {
    return !kept_out(x, z) && (!acceptable || acceptable(x, z)) &&
           assess_ground(world, reserved, building_type, x, z, {}, facing_degrees) ==
               GroundVerdict::Clear &&
           (!clear_of_troops ||
            !troops_stand_on(world, building_type, x, z, facing_degrees, crew));
  };
  if (usable(wanted.x(), wanted.z())) {
    return wanted;
  }
  if (search_radius <= 0.0F) {
    return std::nullopt;
  }

  constexpr int k_rings = 6;
  constexpr int k_bearings = 16;
  for (int ring = 1; ring <= k_rings; ++ring) {
    const float radius =
        search_radius * static_cast<float>(ring) / static_cast<float>(k_rings);
    for (int bearing = 0; bearing < k_bearings; ++bearing) {
      const float angle =
          (6.2831853F * static_cast<float>(bearing) / static_cast<float>(k_bearings)) +
          (static_cast<float>(ring) * 0.26F);
      const QVector3D candidate(wanted.x() + (radius * std::cos(angle)),
                                wanted.y(),
                                wanted.z() + (radius * std::sin(angle)));
      if (usable(candidate.x(), candidate.z())) {
        return candidate;
      }
    }
  }
  return std::nullopt;
}

auto site_access_on_foot(float from_x,
                         float from_z,
                         float site_x,
                         float site_z) -> SiteAccess {
  constexpr int k_start_snap_cells = 8;
  constexpr int k_site_snap_cells = 4;
  constexpr auto k_passability = Pathfinding::Passability::Light;

  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder == nullptr) {
    return SiteAccess::Unknown;
  }
  pathfinder->update_navigation_grid();
  const Point start =
      Pathfinding::find_nearest_walkable_point(NavGrid::world_to_grid(from_x, from_z),
                                               k_start_snap_cells,
                                               *pathfinder,
                                               k_passability);
  if (!pathfinder->is_walkable(start.x, start.y, k_passability)) {
    return SiteAccess::Unknown;
  }

  const Point site = NavGrid::world_to_grid(site_x, site_z);
  if (pathfinder->is_walkable(site.x, site.y, k_passability)) {
    return pathfinder->can_reach(start, site, k_passability) ? SiteAccess::Reachable
                                                             : SiteAccess::CutOff;
  }
  // A finished building blocks its own centre. Approach it from any reachable
  // side, even if the first walkable cell is on the other side of a wall.
  if (pathfinder->find_nearest_connected_point(
          site, start, k_site_snap_cells, k_passability)) {
    return SiteAccess::Reachable;
  }
  const Point nearest = Pathfinding::find_nearest_walkable_point(
      site, k_site_snap_cells, *pathfinder, k_passability);
  return pathfinder->is_walkable(nearest.x, nearest.y, k_passability)
             ? SiteAccess::CutOff
             : SiteAccess::Unknown;
}

namespace {

struct SiteHalfExtents {
  float half_width{0.0F};
  float half_depth{0.0F};
};

auto site_half_extents(const std::string& building_type,
                       float facing_degrees) -> SiteHalfExtents {
  const auto size = BuildingCollisionRegistry::axis_aligned_size(
      BuildingCollisionRegistry::get_building_size(building_type), facing_degrees);
  const float padding =
      BuildingCollisionRegistry::get_building_grid_padding(building_type);
  return {.half_width = (size.width * 0.5F) + padding,
          .half_depth = (size.depth * 0.5F) + padding};
}

// How far a troop's men reach from its centre. The movement's cached
// clearance is only refreshed once the troop walks, so a squad that has stood
// still since it was raised still carries the default.
auto troop_reach(const Engine::Core::World& world, Engine::Core::EntityID id) -> float {
  const auto* movement = world.try_get<Engine::Core::MovementComponent>(id);
  float reach = movement != nullptr ? movement->get_navigation_clearance() : 0.0F;
  // get_entity only looks the id up; the world has no const overload.
  if (const auto* entity = const_cast<Engine::Core::World&>(world).get_entity(id);
      entity != nullptr && movement != nullptr) {
    reach = std::max(reach, FormationCombat::formation_navigation_clearance(*entity));
  }
  return reach;
}

// Calls `visit(id, unit)` for every living, owned troop whose body reaches the
// footprint; `visit` returns true to stop the walk.
template <typename Visit>
void for_each_troop_on_site(const Engine::Core::World& world,
                            const std::string& building_type,
                            float x,
                            float z,
                            float facing_degrees,
                            std::span<const Engine::Core::EntityID> crew,
                            Visit&& visit) {
  const auto& collision = *Game::Session::services_for(world).building_collision;
  const auto extents = site_half_extents(building_type, facing_degrees);
  for (const auto id : world.entities_with<Engine::Core::UnitComponent>()) {
    if (std::find(crew.begin(), crew.end(), id) != crew.end() ||
        collision.find_building(id) != nullptr) {
      continue;
    }
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    const auto* transform = world.try_get<Engine::Core::TransformComponent>(id);
    if (unit == nullptr || transform == nullptr || unit->health <= 0 ||
        Game::Core::is_neutral_owner(unit->owner_id)) {
      continue;
    }
    const float reach = troop_reach(world, id);
    const float outside_x =
        std::max(0.0F, std::abs(transform->position.x - x) - extents.half_width);
    const float outside_z =
        std::max(0.0F, std::abs(transform->position.z - z) - extents.half_depth);
    if (std::hypot(outside_x, outside_z) <= reach && visit(id, *unit)) {
      return;
    }
  }
}

auto can_step_aside(const Engine::Core::World& world,
                    Engine::Core::EntityID id) -> bool {
  return world.try_get<Engine::Core::MovementComponent>(id) != nullptr;
}

} // namespace

auto troops_stand_on(const Engine::Core::World& world,
                     const std::string& building_type,
                     float x,
                     float z,
                     float facing_degrees,
                     std::span<const Engine::Core::EntityID> crew,
                     bool replacing_walls,
                     int yielding_owner) -> bool {
  if (!replacing_walls && is_wall_link_building_type(building_type)) {
    return false;
  }
  bool blocked = false;
  for_each_troop_on_site(
      world,
      building_type,
      x,
      z,
      facing_degrees,
      crew,
      [&](Engine::Core::EntityID id, const Engine::Core::UnitComponent& unit) {
        if (unit.owner_id == yielding_owner && can_step_aside(world, id)) {
          return false;
        }
        blocked = true;
        return true;
      });
  return blocked;
}

auto troops_to_step_aside(const Engine::Core::World& world,
                          const std::string& building_type,
                          float x,
                          float z,
                          float facing_degrees,
                          std::span<const Engine::Core::EntityID> crew,
                          int owner_id) -> std::vector<Engine::Core::EntityID> {
  std::vector<Engine::Core::EntityID> troops;
  if (is_wall_link_building_type(building_type)) {
    return troops;
  }
  for_each_troop_on_site(
      world,
      building_type,
      x,
      z,
      facing_degrees,
      crew,
      [&](Engine::Core::EntityID id, const Engine::Core::UnitComponent& unit) {
        if (unit.owner_id == owner_id && can_step_aside(world, id)) {
          troops.push_back(id);
        }
        return false;
      });
  return troops;
}

auto step_aside_point(const Engine::Core::World& world,
                      const std::string& building_type,
                      float x,
                      float z,
                      float facing_degrees,
                      Engine::Core::EntityID unit_id) -> QVector3D {
  constexpr float k_step_aside_margin = 1.0F;
  const auto* transform = world.try_get<Engine::Core::TransformComponent>(unit_id);
  if (transform == nullptr) {
    return {x, 0.0F, z};
  }
  const float reach = troop_reach(world, unit_id) + k_step_aside_margin;
  const auto extents = site_half_extents(building_type, facing_degrees);
  const float dx = transform->position.x - x;
  const float dz = transform->position.z - z;
  const float to_x_edge = extents.half_width - std::abs(dx);
  const float to_z_edge = extents.half_depth - std::abs(dz);
  QVector3D target(transform->position.x, transform->position.y, transform->position.z);
  if (to_x_edge <= to_z_edge) {
    const float side = dx < 0.0F ? -1.0F : 1.0F;
    target.setX(x + side * (extents.half_width + reach));
  } else {
    const float side = dz < 0.0F ? -1.0F : 1.0F;
    target.setZ(z + side * (extents.half_depth + reach));
  }
  return target;
}

auto wall_ground_probe(const Engine::Core::World& world) -> GroundProbe {
  return [&world](float world_x,
                  float world_z,
                  const std::string& building_type,
                  Engine::Core::EntityID ignore_entity_id) {
    return assess_ground(world, building_type, world_x, world_z, ignore_entity_id);
  };
}

} // namespace Game::Systems
