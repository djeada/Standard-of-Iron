#include "wall_network_service.h"

#include <QCoreApplication>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <optional>
#include <ranges>
#include <string_view>
#include <utility>
#include <vector>

#include "core/ambient_session.h"
#include "core/component_gameplay.h"
#include "core/wall_walk_geometry.h"
#include "core/world.h"
#include "gate_service.h"
#include "led_ground.h"
#include "map/scatter/world_prop_clearance_index.h"
#include "nav_grid.h"
#include "navigation_service.h"
#include "systems/building_collision_registry.h"
#include "units/spawn_type.h"
#include "util/planar_math.h"
#include "visuals/building_asset_key.h"
#include "wall_town_side.h"
#include "wall_walk_network.h"

namespace Game::Systems {

namespace {

using Engine::Core::BuildingComponent;
using Engine::Core::ConstructionPreviewComponent;
using Engine::Core::GateComponent;
using Engine::Core::PendingRemovalComponent;
using Engine::Core::RenderableComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Engine::Core::WallConstructionSiteComponent;
using Engine::Core::WallSegmentComponent;

constexpr std::string_view k_wall_variant_isolated = "wall_segment_isolated";
constexpr std::string_view k_wall_variant_end = "wall_segment_end";
constexpr std::string_view k_wall_variant_straight = "wall_segment_straight";
constexpr std::string_view k_wall_variant_corner = "wall_segment_corner";
constexpr std::string_view k_wall_variant_tee = "wall_segment_tee";
constexpr std::string_view k_wall_variant_cross = "wall_segment_cross";
constexpr std::string_view k_wall_gate_variant = "wall_gate";

auto is_excluded_from_wall_network(const Engine::Core::Entity* entity) -> bool {
  return entity == nullptr || entity->has_component<PendingRemovalComponent>() ||
         entity->has_component<ConstructionPreviewComponent>();
}

auto is_live_wall_entity(Engine::Core::Entity* entity,
                         bool include_construction_sites) -> bool {
  if (is_excluded_from_wall_network(entity)) {
    return false;
  }

  auto* wall = entity->get_component<WallSegmentComponent>();
  if (wall == nullptr) {
    return false;
  }

  if (const auto* unit = entity->get_component<UnitComponent>()) {
    return Game::Units::is_wall_network_spawn(unit->spawn_type) && unit->health > 0;
  }

  return include_construction_sites &&
         entity->get_component<WallConstructionSiteComponent>() != nullptr;
}

auto is_live_tower_socket_entity(Engine::Core::Entity* entity) -> bool {
  if (is_excluded_from_wall_network(entity) ||
      !entity->has_component<BuildingComponent>()) {
    return false;
  }

  const auto* unit = entity->get_component<UnitComponent>();
  return unit != nullptr && unit->spawn_type == Game::Units::SpawnType::DefenseTower &&
         unit->health > 0;
}

auto walks_of(const Engine::Core::World& world) -> WallWalkNetwork& {
  return Game::Session::services_for(world).navigation->wall_walks();
}

// Whether one leans on this piece of wall, or is being built there.
auto carries_a_ladder(const Engine::Core::World& world,
                      Engine::Core::EntityID wall) -> bool {
  return std::ranges::any_of(walks_of(world).places(), [wall](const auto& place) {
    return place.wall == wall && place.ladder != 0U;
  });
}

auto resolve_wall_network_owner_id(const Engine::Core::Entity* entity)
    -> std::optional<int> {
  if (entity == nullptr) {
    return std::nullopt;
  }

  if (const auto* unit = entity->get_component<UnitComponent>()) {
    return unit->owner_id;
  }
  if (const auto* site = entity->get_component<WallConstructionSiteComponent>()) {
    return site->owner_id;
  }
  return std::nullopt;
}

auto cell_of(const TransformComponent& transform) -> WallGridPosition {
  return WallNetworkService::snap_world_position(transform.position.x,
                                                 transform.position.z);
}

// Standing or still being built.
auto is_gate(const Engine::Core::Entity& entity) -> bool {
  const auto* site = entity.get_component<WallConstructionSiteComponent>();
  return entity.has_component<GateComponent>() ||
         (site != nullptr && site->product_type == Game::Units::SpawnType::WallGate);
}

auto wall_network_cells(const Engine::Core::Entity& entity,
                        const TransformComponent& transform)
    -> std::vector<WallGridPosition> {
  const auto center = cell_of(transform);
  if (!is_gate(entity)) {
    return {center};
  }

  constexpr int k_spacing = WallNetworkService::k_segment_spacing;
  if (GateComponent::spans_x_axis(transform.rotation.y)) {
    return {{center.x - k_spacing, center.z}, center, {center.x + k_spacing, center.z}};
  }
  return {{center.x, center.z - k_spacing}, center, {center.x, center.z + k_spacing}};
}

// Such a wall is no part of the grid: it keeps the way it was built, and joins nothing.
auto stands_at_an_angle(const Engine::Core::Entity& entity,
                        const TransformComponent& transform) -> bool {
  return !is_gate(entity) &&
         WallSegmentComponent::is_freeform_rotation(transform.rotation.y);
}

auto decode_key(std::uint64_t key) -> WallGridPosition {
  return {
      .x = static_cast<int>(static_cast<std::int32_t>(key >> 32U)),
      .z = static_cast<int>(static_cast<std::int32_t>(key & 0xFFFFFFFFU)),
  };
}

void add_owner_occupancy(WallNetworkService::OwnerOccupancyMap& out,
                         int owner_id,
                         int grid_x,
                         int grid_z) {
  if (owner_id <= 0) {
    return;
  }
  out[owner_id].insert(WallNetworkService::encode_key(grid_x, grid_z));
}

auto is_wall_key_occupied(Engine::Core::World& world,
                          int grid_x,
                          int grid_z,
                          bool include_construction_sites,
                          Engine::Core::EntityID ignore_entity_id = 0) -> bool {
  for (auto [entity, wall, transform] :
       world.entity_view<WallSegmentComponent, TransformComponent>()) {
    if (entity.get_id() == ignore_entity_id ||
        !is_live_wall_entity(&entity, include_construction_sites)) {
      continue;
    }
    const auto cell = cell_of(transform);
    if (cell.x == grid_x && cell.z == grid_z) {
      return true;
    }
  }
  return false;
}

auto canonical_variant_for_mask(std::uint8_t mask)
    -> std::pair<std::string_view, float> {
  using Service = WallNetworkService;

  auto has = [mask](std::uint8_t bit) {
    return (mask & bit) != 0U;
  };
  int const degree_count = static_cast<int>(has(Service::k_connection_north)) +
                           static_cast<int>(has(Service::k_connection_east)) +
                           static_cast<int>(has(Service::k_connection_south)) +
                           static_cast<int>(has(Service::k_connection_west));

  if (degree_count <= 0) {
    return {k_wall_variant_isolated, 0.0F};
  }

  if (degree_count == 4) {
    return {k_wall_variant_cross, 0.0F};
  }

  if (degree_count == 1) {
    if (has(Service::k_connection_east)) {
      return {k_wall_variant_end, 0.0F};
    }
    if (has(Service::k_connection_north)) {
      return {k_wall_variant_end, 90.0F};
    }
    if (has(Service::k_connection_west)) {
      return {k_wall_variant_end, 180.0F};
    }
    return {k_wall_variant_end, -90.0F};
  }

  if (degree_count == 2) {
    if (has(Service::k_connection_east) && has(Service::k_connection_west)) {
      return {k_wall_variant_straight, 0.0F};
    }
    if (has(Service::k_connection_north) && has(Service::k_connection_south)) {
      return {k_wall_variant_straight, 90.0F};
    }
    if (has(Service::k_connection_north) && has(Service::k_connection_east)) {
      return {k_wall_variant_corner, 0.0F};
    }
    if (has(Service::k_connection_west) && has(Service::k_connection_north)) {
      return {k_wall_variant_corner, 90.0F};
    }
    if (has(Service::k_connection_south) && has(Service::k_connection_west)) {
      return {k_wall_variant_corner, 180.0F};
    }
    return {k_wall_variant_corner, -90.0F};
  }

  if (!has(Service::k_connection_west)) {
    return {k_wall_variant_tee, 0.0F};
  }
  if (!has(Service::k_connection_south)) {
    return {k_wall_variant_tee, 90.0F};
  }
  if (!has(Service::k_connection_east)) {
    return {k_wall_variant_tee, 180.0F};
  }
  return {k_wall_variant_tee, -90.0F};
}

constexpr std::uint8_t k_runs_on_both_ways =
    WallNetworkService::k_connection_east | WallNetworkService::k_connection_west;

auto normalize_rotation_degrees(float angle) -> float {
  while (angle < 0.0F) {
    angle += 360.0F;
  }
  while (angle >= 360.0F) {
    angle -= 360.0F;
  }
  return angle;
}

auto preserved_isolated_rotation(float current_rotation_y) -> float {
  int const quarter_turns = static_cast<int>(
      std::round(normalize_rotation_degrees(current_rotation_y) / 90.0F));
  return (quarter_turns % 2) == 0 ? 0.0F : 90.0F;
}

// Which ways a wall goes on, how it looks and how it is turned for that.
void shape_wall(Engine::Core::World& world,
                Engine::Core::Entity& entity,
                WallSegmentComponent& wall,
                TransformComponent& transform,
                std::uint8_t connections) {
  const bool gate = is_gate(entity);
  const bool at_an_angle = stands_at_an_angle(entity, transform);
  wall.piece.connections = at_an_angle ? 0U : connections;

  auto nation_id = Game::Systems::NationID::RomanRepublic;
  if (const auto* unit = entity.get_component<UnitComponent>()) {
    nation_id = unit->nation_id;
  } else if (const auto* site = entity.get_component<WallConstructionSiteComponent>()) {
    nation_id = site->nation_id;
  }
  const auto look =
      gate ? WallNetworkService::resolve_gate_appearance(
                 nation_id, connections, transform.rotation.y)
           : WallNetworkService::resolve_appearance(
                 nation_id, at_an_angle ? k_runs_on_both_ways : connections);
  if (!at_an_angle) {
    transform.rotation.y = connections == 0U && !gate
                               ? preserved_isolated_rotation(transform.rotation.y)
                               : look.rotation_y;
  }
  if (auto* renderable = entity.get_component<RenderableComponent>()) {
    const auto* building = world.try_get<BuildingComponent>(entity.get_id());
    renderable->renderer_id =
        building != nullptr
            ? Game::Visuals::apply_wall_style(look.renderer_id, building->visual_style)
            : look.renderer_id;
  }
}

} // namespace

auto WallNetworkService::snap_grid_coordinate(int grid_value) -> int {
  return static_cast<int>(std::round(static_cast<float>(grid_value) /
                                     static_cast<float>(k_segment_spacing))) *
         k_segment_spacing;
}

auto WallNetworkService::snap_world_position(float world_x,
                                             float world_z) -> WallGridPosition {
  const Point grid = NavGrid::world_to_grid(world_x, world_z);
  return {.x = snap_grid_coordinate(grid.x), .z = snap_grid_coordinate(grid.y)};
}

auto WallNetworkService::on_the_grid(PlanarPoint place, MapGrid grid) -> PlanarPoint {
  const auto settled = [](float at, int cells) {
    const float first_cell = 0.5F - (static_cast<float>(cells) * 0.5F);
    const auto cell = static_cast<int>(std::round(at - first_cell));
    return static_cast<float>(snap_grid_coordinate(cell)) + first_cell;
  };
  return {.x = settled(place.x, grid.width), .z = settled(place.z, grid.height)};
}

auto WallNetworkService::pieces_along(PlanarPoint from,
                                      PlanarPoint to,
                                      MapGrid grid) -> std::vector<LaidPiece> {
  // Pieces at an angle reach a little into each other.
  constexpr float k_freeform_pitch = 1.9F;
  auto way = to - from;
  float yaw = yaw_degrees_from_direction(-way.z, way.x);
  float pitch = k_freeform_pitch;
  if (planar_length(way) <= static_cast<float>(k_segment_spacing) ||
      !WallSegmentComponent::is_freeform_rotation(yaw)) {
    from = on_the_grid(from, grid);
    way = on_the_grid(to, grid) - from;
    (std::abs(way.x) >= std::abs(way.z) ? way.z : way.x) = 0.0F;
    yaw = 0.0F;
    pitch = static_cast<float>(k_segment_spacing);
  }
  const float steps = std::ceil(planar_length(way) / pitch);
  const auto step = way * (1.0F / std::max(steps, 1.0F));
  std::vector<LaidPiece> pieces;
  for (int piece = 0; piece <= static_cast<int>(steps); ++piece) {
    const auto at = from + (step * static_cast<float>(piece));
    pieces.push_back({.x = at.x, .z = at.z, .yaw_degrees = yaw});
  }
  return pieces;
}

auto WallNetworkService::build_axis_aligned_chain(const WallGridPosition& start,
                                                  const WallGridPosition& end)
    -> std::vector<WallGridPosition> {
  std::vector<WallGridPosition> chain;

  const int dx = end.x - start.x;
  const int dz = end.z - start.z;
  const bool horizontal = std::abs(dx) >= std::abs(dz);

  if (horizontal) {
    const int final_x = end.x;
    const int step = final_x >= start.x ? k_segment_spacing : -k_segment_spacing;
    for (int x = start.x;; x += step) {
      chain.push_back({.x = x, .z = start.z});
      if (x == final_x) {
        break;
      }
    }
    return chain;
  }

  const int final_z = end.z;
  const int step = final_z >= start.z ? k_segment_spacing : -k_segment_spacing;
  for (int z = start.z;; z += step) {
    chain.push_back({.x = start.x, .z = z});
    if (z == final_z) {
      break;
    }
  }
  return chain;
}

auto WallNetworkService::build_chain(const WallGridPosition& start,
                                     const WallGridPosition& end,
                                     WallCorner corner)
    -> std::vector<WallGridPosition> {
  if (corner == WallCorner::Straight || start.x == end.x || start.z == end.z) {
    return build_axis_aligned_chain(start, end);
  }
  const WallGridPosition elbow = corner == WallCorner::XFirst
                                     ? WallGridPosition{end.x, start.z}
                                     : WallGridPosition{start.x, end.z};
  auto chain = build_axis_aligned_chain(start, elbow);
  const auto second = build_axis_aligned_chain(elbow, end);
  chain.insert(chain.end(), second.begin() + 1, second.end());
  return chain;
}

auto WallNetworkService::encode_key(int grid_x, int grid_z) -> std::uint64_t {
  return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(grid_x)) << 32U) |
         static_cast<std::uint32_t>(grid_z);
}

void WallNetworkService::add_world_occupancy(Engine::Core::World& world,
                                             OccupancySet& out,
                                             bool include_construction_sites) {
  if (include_construction_sites) {
    for (auto [entity, site, transform] :
         world.entity_view<WallConstructionSiteComponent, TransformComponent>()) {
      if (site.replaced_walls.empty()) {
        continue;
      }
      for (const auto& cell : wall_network_cells(entity, transform)) {
        out.insert(encode_key(cell.x, cell.z));
      }
    }
  }
  for (auto [entity, wall, transform] :
       world.entity_view<WallSegmentComponent, TransformComponent>()) {
    if (!is_live_wall_entity(&entity, include_construction_sites)) {
      continue;
    }
    for (const auto& cell : wall_network_cells(entity, transform)) {
      out.insert(encode_key(cell.x, cell.z));
    }
  }
}

void WallNetworkService::build_connection_occupancy(Engine::Core::World& world,
                                                    OwnerOccupancyMap& out,
                                                    bool include_construction_sites,
                                                    bool include_towers) {
  out.clear();

  for (auto [entity, wall, transform] :
       world.entity_view<WallSegmentComponent, TransformComponent>()) {
    const auto owner_id = resolve_wall_network_owner_id(&entity);
    if (!is_live_wall_entity(&entity, include_construction_sites) ||
        !owner_id.has_value() || stands_at_an_angle(entity, transform)) {
      continue;
    }
    for (const auto& cell : wall_network_cells(entity, transform)) {
      add_owner_occupancy(out, *owner_id, cell.x, cell.z);
    }
  }

  if (!include_towers) {
    return;
  }

  for (auto [entity, unit, transform] :
       world.entity_view<UnitComponent, TransformComponent>()) {
    if (!is_live_tower_socket_entity(&entity)) {
      continue;
    }

    const auto snapped =
        snap_world_position(transform.position.x, transform.position.z);
    add_owner_occupancy(out, unit.owner_id, snapped.x, snapped.z);
  }
}

auto WallNetworkService::compute_connection_mask(const OccupancySet& occupancy,
                                                 int grid_x,
                                                 int grid_z) -> std::uint8_t {
  static const OccupancySet k_nothing_ignored;
  return compute_connection_mask(occupancy, grid_x, grid_z, k_nothing_ignored);
}

auto WallNetworkService::compute_connection_mask(const OccupancySet& occupancy,
                                                 int grid_x,
                                                 int grid_z,
                                                 const OccupancySet& ignored)
    -> std::uint8_t {
  const auto joined = [&](int x, int z) {
    const auto key = encode_key(x, z);
    return ignored.find(key) == ignored.end() && occupancy.find(key) != occupancy.end();
  };

  std::uint8_t mask = 0;
  if (joined(grid_x, grid_z - k_segment_spacing)) {
    mask |= k_connection_north;
  }
  if (joined(grid_x + k_segment_spacing, grid_z)) {
    mask |= k_connection_east;
  }
  if (joined(grid_x, grid_z + k_segment_spacing)) {
    mask |= k_connection_south;
  }
  if (joined(grid_x - k_segment_spacing, grid_z)) {
    mask |= k_connection_west;
  }
  return mask;
}

auto WallNetworkService::validate_wall_segment_placement(
    Engine::Core::World& world,
    const WallGridPosition& position,
    const GroundProbe& ground,
    bool include_construction_sites,
    Engine::Core::EntityID ignore_entity_id) -> WallPlacementValidation {
  if (is_wall_key_occupied(world,
                           position.x,
                           position.z,
                           include_construction_sites,
                           ignore_entity_id)) {
    return {.valid = false,
            .failure_reason = QCoreApplication::translate(
                                  "WallNetworkService", "Blocked by an existing wall.")
                                  .toStdString()};
  }

  const auto world_position = NavGrid::grid_to_world(Point{position.x, position.z});
  if (const auto verdict = ground(
          world_position.x(), world_position.z(), "wall_segment", ignore_entity_id);
      verdict != GroundVerdict::Clear) {
    return {.valid = false,
            .verdict = verdict,
            .failure_reason =
                QCoreApplication::translate("WallNetworkService", "Cannot build there.")
                    .toStdString()};
  }

  return {.valid = true};
}

auto WallNetworkService::find_tower_snap_socket(Engine::Core::World& world,
                                                int owner_id,
                                                float world_x,
                                                float world_z,
                                                const GroundProbe& ground,
                                                float max_snap_distance)
    -> std::optional<WallGridPosition> {
  if (owner_id <= 0 || max_snap_distance <= 0.0F) {
    return std::nullopt;
  }

  OwnerOccupancyMap connection_occupancy;
  build_connection_occupancy(world, connection_occupancy, true, true);

  const auto owner_it = connection_occupancy.find(owner_id);
  if (owner_it == connection_occupancy.end() || owner_it->second.empty()) {
    return std::nullopt;
  }

  OccupancySet candidate_keys;
  for (const auto key : owner_it->second) {
    const auto base = decode_key(key);
    candidate_keys.insert(encode_key(base.x, base.z - k_segment_spacing));
    candidate_keys.insert(encode_key(base.x + k_segment_spacing, base.z));
    candidate_keys.insert(encode_key(base.x, base.z + k_segment_spacing));
    candidate_keys.insert(encode_key(base.x - k_segment_spacing, base.z));
  }

  const float max_distance_sq = max_snap_distance * max_snap_distance;
  float best_distance_sq = max_distance_sq;
  std::optional<WallGridPosition> best_position;

  for (const auto key : candidate_keys) {
    if (owner_it->second.find(key) != owner_it->second.end()) {
      continue;
    }

    const auto candidate = decode_key(key);
    if (is_wall_key_occupied(world, candidate.x, candidate.z, true, 0)) {
      continue;
    }

    const auto candidate_world =
        NavGrid::grid_to_world(Point{candidate.x, candidate.z});
    if (ground(candidate_world.x(), candidate_world.z(), "defense_tower", 0) !=
        GroundVerdict::Clear) {
      continue;
    }

    const float dx = candidate_world.x() - world_x;
    const float dz = candidate_world.z() - world_z;
    const float distance_sq = dx * dx + dz * dz;
    if (distance_sq <= best_distance_sq) {
      best_distance_sq = distance_sq;
      best_position = candidate;
    }
  }

  return best_position;
}

auto WallNetworkService::has_wall_at(Engine::Core::World& world,
                                     WallGridPosition cell) -> bool {
  return is_wall_key_occupied(world, cell.x, cell.z, true);
}

auto WallNetworkService::replacement_walls(Engine::Core::World& world,
                                           int owner_id,
                                           WallGridPosition center,
                                           bool gate,
                                           float rotation_y,
                                           Engine::Core::EntityID site_id,
                                           std::vector<Engine::Core::EntityID>& walls)
    -> bool {
  const bool along_x = GateComponent::spans_x_axis(rotation_y);
  const auto covers = [&](WallGridPosition cell) {
    const int dx = cell.x - center.x;
    const int dz = cell.z - center.z;
    return (dx == 0 && dz == 0) ||
           (gate && (along_x ? dz == 0 && std::abs(dx) == k_segment_spacing
                             : dx == 0 && std::abs(dz) == k_segment_spacing));
  };
  // Gate piers reserve the two sockets on either side of their center.
  const auto overlaps = [&](Engine::Core::Entity& entity,
                            const TransformComponent& transform) {
    return std::ranges::any_of(wall_network_cells(entity, transform), covers);
  };
  for (auto [entity, site, transform] :
       world.entity_view<WallConstructionSiteComponent, TransformComponent>()) {
    if (entity.get_id() != site_id && overlaps(entity, transform)) {
      return false;
    }
  }
  for (auto [entity, building, transform] :
       world.entity_view<BuildingComponent, TransformComponent>()) {
    if (is_live_tower_socket_entity(&entity) && overlaps(entity, transform)) {
      return false;
    }
  }
  bool center_wall = false;
  OccupancySet occupied;
  for (auto [entity, wall, transform] :
       world.entity_view<WallSegmentComponent, TransformComponent>()) {
    if (!is_live_wall_entity(&entity, false) || !overlaps(entity, transform)) {
      continue;
    }
    const auto id = entity.get_id();
    const auto cell = cell_of(transform);
    const auto* unit = world.try_get<UnitComponent>(id);
    if (stands_at_an_angle(entity, transform) || carries_a_ladder(world, id) || !unit ||
        unit->spawn_type != Game::Units::SpawnType::WallSegment ||
        unit->owner_id != owner_id ||
        world.has<Engine::Core::DismantleSiteComponent>(id) ||
        !occupied.insert(encode_key(cell.x, cell.z)).second) {
      return false;
    }
    center_wall |= cell.x == center.x && cell.z == center.z;
    walls.push_back(id);
  }
  std::sort(walls.begin(), walls.end());
  return walls.empty() ? gate : center_wall;
}

auto WallNetworkService::resolve_gate_appearance(Game::Systems::NationID nation_id,
                                                 std::uint8_t mask,
                                                 float current_rotation_y)
    -> WallAppearance {
  const bool spans_east_west = (mask & (k_connection_east | k_connection_west)) != 0U;
  const bool spans_north_south =
      (mask & (k_connection_north | k_connection_south)) != 0U;

  float rotation_y = preserved_isolated_rotation(current_rotation_y);
  if (spans_east_west && !spans_north_south) {
    rotation_y = 0.0F;
  } else if (spans_north_south && !spans_east_west) {
    rotation_y = 90.0F;
  }

  return {
      .renderer_id = Game::Visuals::building_asset_key(nation_id, k_wall_gate_variant),
      .rotation_y = rotation_y,
      .connection_mask = mask,
  };
}

auto WallNetworkService::resolve_appearance(Game::Systems::NationID nation_id,
                                            std::uint8_t mask) -> WallAppearance {
  const auto [variant_name, rotation_y] = canonical_variant_for_mask(mask);
  return {
      .renderer_id = Game::Visuals::building_asset_key(nation_id, variant_name),
      .rotation_y = rotation_y,
      .connection_mask = mask,
  };
}

namespace {

auto blocking_building_covers(const Engine::Core::World& world,
                              float world_x,
                              float world_z) -> bool {
  for (const auto& building :
       Game::Session::services_for(world).building_collision->get_all_buildings()) {
    if (!building.blocks_navigation) {
      continue;
    }
    const float half_width = building.width / 2.0F;
    const float half_depth = building.depth / 2.0F;
    if (world_x >= building.center_x - half_width &&
        world_x <= building.center_x + half_width &&
        world_z >= building.center_z - half_depth &&
        world_z <= building.center_z + half_depth) {
      return true;
    }
  }
  return false;
}

auto collect_navigation_passages(
    Engine::Core::World& world,
    const WallNetworkService::OwnerOccupancyMap& connection_occupancy)
    -> std::vector<NavigationPassage> {
  std::vector<NavigationPassage> passages;
  WallNetworkService::OccupancySet emitted;

  const float crossing_depth =
      2.0F + (2.0F * BuildingCollisionRegistry::get_grid_padding());

  const auto emit_passage = [&passages, &emitted, crossing_depth](
                                int grid_x, int grid_z, std::uint8_t mask) {
    if (!emitted.insert(WallNetworkService::encode_key(grid_x, grid_z)).second) {
      return;
    }

    const bool spans_east_west = (mask & (WallNetworkService::k_connection_east |
                                          WallNetworkService::k_connection_west)) != 0U;
    const bool spans_north_south =
        (mask & (WallNetworkService::k_connection_north |
                 WallNetworkService::k_connection_south)) != 0U;

    const auto center = NavGrid::grid_to_world(Point{grid_x, grid_z});
    passages.push_back(
        NavigationPassage{.center_x = center.x(),
                          .center_z = center.z(),
                          .width = spans_north_south ? crossing_depth : 2.0F,
                          .depth = spans_east_west ? crossing_depth : 2.0F});
  };

  for (auto [entity, gate, wall, transform] :
       world.entity_view<GateComponent, WallSegmentComponent, TransformComponent>()) {
    const auto cell = cell_of(transform);
    if (!is_live_wall_entity(&entity, false) ||
        !emitted.insert(WallNetworkService::encode_key(cell.x, cell.z)).second) {
      continue;
    }
    const auto lane =
        GateService::lane_center(transform.position.x, transform.position.z);
    const auto extent = GateService::lane_extent(transform.rotation.y);

    passages.push_back(NavigationPassage{.center_x = lane.x(),
                                         .center_z = lane.z(),
                                         .width = extent.half_x * 2.0F,
                                         .depth = extent.half_z * 2.0F,
                                         .source_entity_id = entity.get_id()});
  }

  constexpr int k_spacing = WallNetworkService::k_segment_spacing;
  const std::array<WallGridPosition, 4> k_offsets{WallGridPosition{0, -k_spacing},
                                                  WallGridPosition{k_spacing, 0},
                                                  WallGridPosition{0, k_spacing},
                                                  WallGridPosition{-k_spacing, 0}};

  for (const auto& [owner_id, occupancy] : connection_occupancy) {
    for (const auto key : occupancy) {
      const auto occupied = decode_key(key);
      for (const auto& offset : k_offsets) {
        const int gap_x = occupied.x + offset.x;
        const int gap_z = occupied.z + offset.z;
        if (occupancy.find(WallNetworkService::encode_key(gap_x, gap_z)) !=
            occupancy.end()) {
          continue;
        }

        const auto mask =
            WallNetworkService::compute_connection_mask(occupancy, gap_x, gap_z);
        const bool spans_east_west =
            (mask & WallNetworkService::k_connection_east) != 0U &&
            (mask & WallNetworkService::k_connection_west) != 0U;
        const bool spans_north_south =
            (mask & WallNetworkService::k_connection_north) != 0U &&
            (mask & WallNetworkService::k_connection_south) != 0U;
        if (!spans_east_west && !spans_north_south) {
          continue;
        }

        const auto center = NavGrid::grid_to_world(Point{gap_x, gap_z});
        if (blocking_building_covers(world, center.x(), center.z())) {
          continue;
        }
        emit_passage(gap_x, gap_z, mask);
      }
    }
  }

  return passages;
}

// Where the town of every owner lies: in the middle of what he built, or of his walls
// while they are all he has.
class Towns {
public:
  explicit Towns(Engine::Core::World& world) {
    for (auto [id, unit, transform] :
         world.view<const UnitComponent, const TransformComponent>()) {
      const bool wall = Game::Units::is_wall_network_spawn(unit.spawn_type);
      if (unit.health <= 0 || world.has<PendingRemovalComponent>(id) ||
          world.has<ConstructionPreviewComponent>(id) ||
          unit.spawn_type == Game::Units::SpawnType::WallLadder ||
          (!wall && !world.has<BuildingComponent>(id))) {
        continue;
      }
      auto& sum = (wall ? m_walls : m_buildings)[unit.owner_id];
      sum.x += transform.position.x;
      sum.z += transform.position.z;
      ++sum.count;
    }
  }

  [[nodiscard]] auto way_there(int owner_id, PlanarPoint from) const -> PlanarPoint {
    const auto built = m_buildings.find(owner_id);
    const auto walls = m_walls.find(owner_id);
    if (built == m_buildings.end() && walls == m_walls.end()) {
      return {};
    }
    const auto& sum = built != m_buildings.end() ? built->second : walls->second;
    return {.x = static_cast<float>(sum.x / sum.count) - from.x,
            .z = static_cast<float>(sum.z / sum.count) - from.z};
  }

private:
  struct Sum {
    double x{0.0};
    double z{0.0};
    int count{0};
  };
  std::unordered_map<int, Sum> m_buildings;
  std::unordered_map<int, Sum> m_walls;
};

// Square to a straight piece, and into the corner of one that turns. Where walls cross,
// the town may lie on either side of each of them.
auto across_of(std::uint8_t connections, float yaw_degrees) -> PlanarPoint {
  using Service = WallNetworkService;
  const bool along_x =
      (connections & (Service::k_connection_east | Service::k_connection_west)) != 0U;
  const bool along_z =
      (connections & (Service::k_connection_north | Service::k_connection_south)) != 0U;
  if (along_x != along_z) {
    return along_x ? PlanarPoint{.x = 0.0F, .z = 1.0F}
                   : PlanarPoint{.x = 1.0F, .z = 0.0F};
  }
  if (!along_x) {
    return direction_from_yaw_degrees(yaw_degrees);
  }
  PlanarPoint corner;
  for (const auto& arm : WallWalk::k_arms) {
    if ((connections & arm.bit) != 0U) {
      corner = corner + arm.run;
    }
  }
  return std::popcount(connections) == 2 ? corner : PlanarPoint{};
}

auto line_piece_of(const Engine::Core::Entity& entity,
                   int owner_id,
                   const TransformComponent& transform,
                   std::uint8_t connections) -> WallLinePiece {
  const bool gate = is_gate(entity);
  return {.owner_id = owner_id,
          .middle = {.x = transform.position.x, .z = transform.position.z},
          .across = gate ? GateComponent::road(transform.rotation.y)
                         : across_of(connections, transform.rotation.y),
          .reach =
              gate ? WallWalk::k_gatehouse.half_span() : WallWalk::k_piece_half_length};
}

// Where walls cross, the walk lies towards the middle of the town.
auto inward_of(const WallLinePiece& piece,
               float side,
               PlanarPoint town) -> WallWalk::Inward {
  if (side == 0.0F) {
    return {.x = std::copysign(1.0F, town.x), .z = std::copysign(1.0F, town.z)};
  }
  return {.x = piece.across.x * side, .z = piece.across.z * side};
}

// Everything that ends a walk or leaves no room for a stair: the crests of the walls,
// the gatehouses and the roads through them, the towers and houses that stand against a
// wall, and the trees and stones about it.
auto stones_of(Engine::Core::World& world) -> std::vector<TurnedBox> {
  std::vector<TurnedBox> stones =
      Game::Map::shared_world_prop_clearance_index()->ground().boxes();
  const auto& buildings = *Game::Session::services_for(world).building_collision;
  for (const auto& building : buildings.get_all_buildings()) {
    if (!building.wall_link) {
      stones.push_back(body_box_of(building));
    }
  }
  for (auto [entity, wall, transform] :
       world.entity_view<WallSegmentComponent, TransformComponent>()) {
    if (!is_live_wall_entity(&entity, false)) {
      continue;
    }
    const PlanarPoint middle{.x = transform.position.x, .z = transform.position.z};
    if (is_gate(entity)) {
      constexpr float k_road_kept_clear = 6.0F;
      const auto road = GateComponent::road(transform.rotation.y);
      stones.push_back(box_facing(middle,
                                  road,
                                  WallWalk::k_gatehouse.half_span(),
                                  WallWalk::k_gatehouse.tower_half));
      stones.push_back(box_facing(
          middle, road, WallWalk::k_gatehouse.passage_half, k_road_kept_clear));
      continue;
    }
    WallWalk::for_each_stone(wall.piece, [&](const TurnedBox& stone) {
      stones.push_back(stone.moved(middle));
    });
  }
  return stones;
}

auto towers_of(Engine::Core::World& world) -> std::vector<TurnedBox> {
  std::vector<TurnedBox> towers;
  for (const auto& building :
       Game::Session::services_for(world).building_collision->get_all_buildings()) {
    if (building.wall_tower) {
      towers.push_back(body_box_of(building));
    }
  }
  return towers;
}

auto ladders_of(Engine::Core::World& world) -> std::vector<WallWalkNetwork::Ladder> {
  std::vector<WallWalkNetwork::Ladder> ladders;
  for (auto [id, transform] : world.view<const TransformComponent>()) {
    const auto* unit = world.try_get<UnitComponent>(id);
    const auto* site = world.try_get<WallConstructionSiteComponent>(id);
    const bool standing = unit != nullptr && unit->health > 0 &&
                          unit->spawn_type == Game::Units::SpawnType::WallLadder;
    const bool being_built = unit == nullptr && site != nullptr &&
                             site->product_type == Game::Units::SpawnType::WallLadder;
    if ((standing || being_built) && !world.has<PendingRemovalComponent>(id) &&
        !world.has<ConstructionPreviewComponent>(id)) {
      ladders.push_back({.id = id,
                         .owner_id = standing ? unit->owner_id : site->owner_id,
                         .at = {.x = transform.position.x, .z = transform.position.z},
                         .standing = standing});
    }
  }
  return ladders;
}

// The finished pieces of wall whose walk a man can stand on. Those within a gatehouse
// have none.
auto places_of(Engine::Core::World& world) -> std::vector<WallWalkNetwork::Place> {
  std::vector<WallWalkNetwork::Place> places;
  const auto within_a_gatehouse = [&world](PlanarPoint middle) {
    for (auto [id, gate, transform] :
         world.view<const GateComponent, const TransformComponent>()) {
      const auto off =
          middle - PlanarPoint{.x = transform.position.x, .z = transform.position.z};
      const auto road = GateComponent::road(transform.rotation.y);
      if (std::abs((off.x * road.z) + (off.z * road.x)) <
              WallWalk::k_gatehouse.half_span() &&
          std::abs(planar_dot(off, road)) < WallWalk::k_gatehouse.tower_half) {
        return true;
      }
    }
    return false;
  };
  for (auto [entity, wall, transform] :
       world.entity_view<WallSegmentComponent, TransformComponent>()) {
    const PlanarPoint middle{.x = transform.position.x, .z = transform.position.z};
    if (is_gate(entity) || !is_live_wall_entity(&entity, false) ||
        within_a_gatehouse(middle)) {
      continue;
    }
    places.push_back({.wall = entity.get_id(),
                      .owner_id = *resolve_wall_network_owner_id(&entity),
                      .middle = middle,
                      .foot = LedGround::surface_height(middle.x, middle.z),
                      .piece = wall.piece});
    places.back().piece.walk = true;
  }
  return places;
}

auto refused(QString why) -> LadderPlacement {
  LadderPlacement placement;
  placement.failure_reason = why.toStdString();
  return placement;
}

} // namespace

auto WallNetworkService::find_ladder_placement(Engine::Core::World& world,
                                               int owner_id,
                                               float world_x,
                                               float world_z,
                                               Engine::Core::EntityID ignore_entity_id)
    -> LadderPlacement {
  const auto& walks = walks_of(world);
  const auto host = walks.ladder_host(owner_id, {.x = world_x, .z = world_z});
  if (!host.has_value()) {
    return refused(QCoreApplication::translate(
        "WallNetworkService", "A ladder leans on the town side of your own wall."));
  }
  constexpr float k_outside = -0.3F;
  if (host->across < k_outside) {
    return refused(QCoreApplication::translate(
        "WallNetworkService",
        "Ladders go on the town side of the wall, not outside it."));
  }
  if (walks.beside_a_stair(host->place)) {
    return refused(QCoreApplication::translate(
        "WallNetworkService", "This stretch of wall already has a stair."));
  }
  const auto& place = walks[host->place];
  if (place.ladder != 0U && place.ladder != ignore_entity_id) {
    return refused(QCoreApplication::translate(
        "WallNetworkService", "This stretch of wall already has a ladder."));
  }
  const auto inward = place.piece.inward;
  const auto at = WallWalk::beside(place.middle, inward, 0.0F, WallWalk::k_ladder_lane);
  return {.valid = true,
          .host_id = place.wall,
          .x = at.x,
          .z = at.z,
          .rotation_y = yaw_degrees_from_direction(-inward.x, -inward.z)};
}

void WallNetworkService::refresh_world(Engine::Core::World& world) {
  OwnerOccupancyMap connection_occupancy;
  build_connection_occupancy(world, connection_occupancy, true, true);

  std::vector<WallLinePiece> line;
  std::vector<WallSegmentComponent*> walls;
  for (auto [entity, wall, transform] :
       world.entity_view<WallSegmentComponent, TransformComponent>()) {
    wall.piece = {};
    const auto owner_id = resolve_wall_network_owner_id(&entity);
    if (!is_live_wall_entity(&entity, true) || !owner_id.has_value()) {
      continue;
    }
    OccupancySet self_cells;
    for (const auto& cell : wall_network_cells(entity, transform)) {
      self_cells.insert(encode_key(cell.x, cell.z));
    }
    const auto cell = cell_of(transform);
    shape_wall(world,
               entity,
               wall,
               transform,
               compute_connection_mask(
                   connection_occupancy[*owner_id], cell.x, cell.z, self_cells));
    line.push_back(line_piece_of(entity, *owner_id, transform, wall.piece.connections));
    walls.push_back(&wall);
  }

  const Towns towns(world);
  const auto way_to_town = [&towns](const WallLinePiece& piece) {
    return towns.way_there(piece.owner_id, piece.middle);
  };
  const auto sides = town_sides(line, towers_of(world), way_to_town);
  for (std::size_t at = 0; at < walls.size(); ++at) {
    walls[at]->piece.inward = inward_of(line[at], sides[at], way_to_town(line[at]));
  }
  lay_walks(world);
  Game::Session::services_for(world).building_collision->set_navigation_passages(
      collect_navigation_passages(world, connection_occupancy));
}

void WallNetworkService::lay_walks(Engine::Core::World& world) {
  auto& walks = walks_of(world);
  walks.lay(places_of(world), stones_of(world), ladders_of(world));
  for (const auto& place : walks.places()) {
    world.try_get<WallSegmentComponent>(place.wall)->piece = place.piece;
  }
  auto& buildings = *Game::Session::services_for(world).building_collision;
  for (auto [id, wall, transform] :
       world.view<const WallSegmentComponent, const TransformComponent>()) {
    buildings.shape_wall(id, wall.piece, transform.rotation.y);
  }
}

} // namespace Game::Systems
