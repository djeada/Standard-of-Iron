#include "wall_network_service.h"

#include <QCoreApplication>

#include <algorithm>
#include <array>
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
#include "map/terrain_service.h"
#include "nav_grid.h"
#include "systems/building_collision_registry.h"
#include "units/spawn_type.h"
#include "util/planar_math.h"
#include "visuals/building_asset_key.h"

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

auto wall_network_cells(const Engine::Core::Entity* entity,
                        const WallGridPosition& center)
    -> std::vector<WallGridPosition> {
  const auto* transform =
      entity != nullptr ? entity->get_component<TransformComponent>() : nullptr;
  const bool is_gate =
      entity != nullptr &&
      (entity->has_component<GateComponent>() ||
       (entity->get_component<WallConstructionSiteComponent>() != nullptr &&
        entity->get_component<WallConstructionSiteComponent>()->product_type ==
            Game::Units::SpawnType::WallGate));
  if (!is_gate || transform == nullptr) {
    return {center};
  }

  constexpr int k_spacing = WallNetworkService::k_segment_spacing;
  if (GateComponent::spans_x_axis(transform->rotation.y)) {
    return {{center.x - k_spacing, center.z}, center, {center.x + k_spacing, center.z}};
  }
  return {{center.x, center.z - k_spacing}, center, {center.x, center.z + k_spacing}};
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
  for (auto [entity, wall_ref, transform_ref] :
       world.entity_view<WallSegmentComponent, TransformComponent>()) {
    auto* wall = &wall_ref;
    const auto* transform = &transform_ref;
    if (entity.get_id() == ignore_entity_id ||
        !is_live_wall_entity(&entity, include_construction_sites)) {
      continue;
    }

    const auto snapped = WallNetworkService::snap_world_position(transform->position.x,
                                                                 transform->position.z);
    wall->grid_x = snapped.x;
    wall->grid_z = snapped.z;
    if (snapped.x == grid_x && snapped.z == grid_z) {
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

void sync_wall_body(Engine::Core::World& world,
                    Engine::Core::EntityID entity_id,
                    std::uint8_t connection_mask,
                    float yaw) {
  using Service = WallNetworkService;
  auto* registry = Game::Session::services_for(world).building_collision;
  auto const* footprint =
      registry != nullptr ? registry->find_building(entity_id) : nullptr;
  if (footprint == nullptr || footprint->wall_gate) {
    return;
  }
  if (connection_mask == 0U) {
    registry->apply_building_body(entity_id, "wall_segment", yaw);
    return;
  }
  auto const body = BuildingCollisionRegistry::get_building_body("wall_segment");
  float const reach = body.width * 0.5F;
  float const thickness = std::min(body.width, body.depth) * 0.5F;
  auto const joined = [connection_mask](std::uint8_t bit) {
    return (connection_mask & bit) != 0U;
  };
  bool east = joined(Service::k_connection_east);
  bool west = joined(Service::k_connection_west);
  bool north = joined(Service::k_connection_north);
  bool south = joined(Service::k_connection_south);
  if (!north && !south) {
    east = true;
    west = true;
  } else if (!east && !west) {
    north = true;
    south = true;
  }
  registry->set_building_body(entity_id,
                              footprint->center_x - (west ? reach : thickness),
                              footprint->center_x + (east ? reach : thickness),
                              footprint->center_z - (north ? reach : thickness),
                              footprint->center_z + (south ? reach : thickness));
}

void update_wall_entity_visuals(Engine::Core::World& world,
                                Engine::Core::Entity* entity,
                                WallSegmentComponent* wall,
                                std::uint8_t connection_mask) {
  if (entity == nullptr || wall == nullptr) {
    return;
  }

  auto* transform = entity->get_component<TransformComponent>();
  auto* renderable = entity->get_component<RenderableComponent>();
  if (transform == nullptr || renderable == nullptr) {
    wall->connection_mask = connection_mask;
    return;
  }

  Game::Systems::NationID nation_id = Game::Systems::NationID::RomanRepublic;
  bool is_gate = entity->has_component<GateComponent>();
  if (const auto* unit = entity->get_component<UnitComponent>()) {
    nation_id = unit->nation_id;
  } else if (const auto* site =
                 entity->get_component<WallConstructionSiteComponent>()) {
    nation_id = site->nation_id;

    is_gate = site->product_type == Game::Units::SpawnType::WallGate;
  }

  if (wall->freeform && !is_gate) {

    connection_mask = 0U;
  }

  const std::uint8_t look_mask =
      (wall->freeform && !is_gate)
          ? static_cast<std::uint8_t>(WallNetworkService::k_connection_east |
                                      WallNetworkService::k_connection_west)
          : connection_mask;
  const auto appearance =
      is_gate ? WallNetworkService::resolve_gate_appearance(
                    nation_id, connection_mask, transform->rotation.y)
              : WallNetworkService::resolve_appearance(nation_id, look_mask);
  const bool keeps_authored_yaw = wall->freeform && !is_gate;
  if (!keeps_authored_yaw) {
    transform->rotation.y = (connection_mask == 0U && !is_gate)
                                ? preserved_isolated_rotation(transform->rotation.y)
                                : appearance.rotation_y;
  }
  const auto* building = world.try_get<BuildingComponent>(entity->get_id());
  renderable->renderer_id =
      building != nullptr ? Game::Visuals::apply_wall_style(appearance.renderer_id,
                                                            building->visual_style)
                          : appearance.renderer_id;
  wall->connection_mask = connection_mask;
  if (!is_gate) {
    sync_wall_body(world, entity->get_id(), connection_mask, transform->rotation.y);
  }

  if (is_gate && entity->has_component<GateComponent>()) {
    GateService::sync_gate_footprint(world, entity->get_id(), transform->rotation.y);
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

auto WallNetworkService::freeform_run(float start_x,
                                      float start_z,
                                      float end_x,
                                      float end_z) -> std::vector<FreeformPiece> {
  const float run_dx = end_x - start_x;
  const float run_dz = end_z - start_z;
  const float run_length = std::hypot(run_dx, run_dz);
  constexpr float k_rad_to_deg = 57.29577951308232F;
  const float yaw = std::atan2(-run_dz, run_dx) * k_rad_to_deg;
  std::vector<FreeformPiece> pieces;
  if (run_length <= static_cast<float>(k_segment_spacing) ||
      !Engine::Core::WallSegmentComponent::is_freeform_rotation(yaw)) {
    return pieces;
  }

  constexpr float k_freeform_pitch = 1.9F;
  const int count =
      std::max(1, static_cast<int>(std::ceil(run_length / k_freeform_pitch)));
  pieces.reserve(static_cast<std::size_t>(count) + 1U);
  for (int piece = 0; piece <= count; ++piece) {
    const float along = static_cast<float>(piece) / static_cast<float>(count);
    pieces.push_back({.x = start_x + (run_dx * along),
                      .z = start_z + (run_dz * along),
                      .yaw_degrees = yaw});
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
      const auto center =
          snap_world_position(transform.position.x, transform.position.z);
      for (const auto& cell : wall_network_cells(&entity, center)) {
        out.insert(encode_key(cell.x, cell.z));
      }
    }
  }
  for (auto [entity, wall_ref, transform_ref] :
       world.entity_view<WallSegmentComponent, TransformComponent>()) {
    auto* wall = &wall_ref;
    const auto* transform = &transform_ref;
    if (!is_live_wall_entity(&entity, include_construction_sites)) {
      continue;
    }

    const auto snapped =
        snap_world_position(transform->position.x, transform->position.z);
    wall->grid_x = snapped.x;
    wall->grid_z = snapped.z;
    for (const auto& cell : wall_network_cells(&entity, snapped)) {
      out.insert(encode_key(cell.x, cell.z));
    }
  }
}

void WallNetworkService::build_connection_occupancy(Engine::Core::World& world,
                                                    OwnerOccupancyMap& out,
                                                    bool include_construction_sites,
                                                    bool include_towers) {
  out.clear();

  for (auto [entity, wall_ref, transform_ref] :
       world.entity_view<WallSegmentComponent, TransformComponent>()) {
    auto* wall = &wall_ref;
    const auto* transform = &transform_ref;
    if (!is_live_wall_entity(&entity, include_construction_sites)) {
      continue;
    }

    auto owner_id = resolve_wall_network_owner_id(&entity);
    if (!owner_id.has_value()) {
      continue;
    }

    const auto snapped =
        snap_world_position(transform->position.x, transform->position.z);
    wall->grid_x = snapped.x;
    wall->grid_z = snapped.z;
    if (wall->freeform) {

      continue;
    }
    for (const auto& cell : wall_network_cells(&entity, snapped)) {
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
    const auto cell = snap_world_position(transform.position.x, transform.position.z);
    const auto sockets = wall_network_cells(&entity, cell);
    return std::ranges::any_of(sockets, covers);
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
    const auto cell = snap_world_position(transform.position.x, transform.position.z);
    const auto* unit = world.try_get<UnitComponent>(id);
    if (wall.freeform || wall.ladder != WallSegmentComponent::Ladder::None || !unit ||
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

  for (auto [entity, gate, wall_ref, transform_ref] :
       world.entity_view<GateComponent, WallSegmentComponent, TransformComponent>()) {
    (void)gate;
    const auto* wall = &wall_ref;
    const auto* transform = &transform_ref;
    if (!is_live_wall_entity(&entity, false)) {
      continue;
    }

    if (!emitted.insert(WallNetworkService::encode_key(wall->grid_x, wall->grid_z))
             .second) {
      continue;
    }
    const auto lane =
        GateService::lane_center(transform->position.x, transform->position.z);
    const auto extent = GateService::lane_extent(transform->rotation.y);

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

struct TownCentre {
  double x{0.0};
  double z{0.0};
  int count{0};
};

auto lateral_sign(float town, float wall) -> std::int8_t {
  constexpr float k_on_line = 0.05F;
  if (town > wall + k_on_line) {
    return 1;
  }
  if (town < wall - k_on_line) {
    return -1;
  }
  return 1;
}

void assign_wall_walk_sides(Engine::Core::World& world) {
  std::unordered_map<int, TownCentre> buildings;
  std::unordered_map<int, TownCentre> walls;
  for (auto [id, unit, transform] :
       world.view<const UnitComponent, const TransformComponent>()) {
    if (unit.health <= 0 || world.has<PendingRemovalComponent>(id) ||
        world.has<ConstructionPreviewComponent>(id)) {
      continue;
    }
    const bool wall_piece = Game::Units::is_wall_network_spawn(unit.spawn_type);
    if (unit.spawn_type == Game::Units::SpawnType::WallLadder ||
        (!wall_piece && !world.has<BuildingComponent>(id))) {
      continue;
    }
    auto& bucket = wall_piece ? walls[unit.owner_id] : buildings[unit.owner_id];
    bucket.x += transform.position.x;
    bucket.z += transform.position.z;
    ++bucket.count;
  }

  for (auto [id, wall, transform] :
       world.view<WallSegmentComponent, const TransformComponent>()) {
    wall.inner_x = 0;
    wall.inner_z = 0;
    wall.has_stair = false;
    wall.ladder = WallSegmentComponent::Ladder::None;
    wall.ladder_id = 0;
    std::optional<int> owner_id;
    if (const auto* unit = world.try_get<UnitComponent>(id)) {
      owner_id = unit->owner_id;
    } else if (const auto* site = world.try_get<WallConstructionSiteComponent>(id)) {
      owner_id = site->owner_id;
    }
    if (!owner_id.has_value() || world.has<GateComponent>(id)) {
      continue;
    }
    const auto building = buildings.find(*owner_id);
    const auto& centre = building != buildings.end() && building->second.count > 0
                             ? building->second
                             : walls[*owner_id];
    if (centre.count <= 0) {
      continue;
    }
    const auto town_x = static_cast<float>(centre.x / centre.count);
    const auto town_z = static_cast<float>(centre.z / centre.count);

    const std::uint8_t mask = wall.connection_mask;
    bool runs_east_west = (mask & (WallNetworkService::k_connection_east |
                                   WallNetworkService::k_connection_west)) != 0U;
    bool runs_north_south = (mask & (WallNetworkService::k_connection_north |
                                     WallNetworkService::k_connection_south)) != 0U;
    if (!runs_east_west && !runs_north_south) {
      const bool quarter =
          static_cast<int>(std::lround(transform.rotation.y / 90.0F)) % 2 != 0;
      runs_east_west = !quarter;
      runs_north_south = quarter;
    }
    if (runs_east_west) {
      wall.inner_z = lateral_sign(town_z, transform.position.z);
    }
    if (runs_north_south) {
      wall.inner_x = lateral_sign(town_x, transform.position.x);
    }

    const bool straight_east_west = mask == (WallNetworkService::k_connection_east |
                                             WallNetworkService::k_connection_west);
    const bool straight_north_south = mask == (WallNetworkService::k_connection_north |
                                               WallNetworkService::k_connection_south);
    wall.has_stair =
        !wall.freeform && ((straight_east_west && WallWalk::stair_slot(wall.grid_x)) ||
                           (straight_north_south && WallWalk::stair_slot(wall.grid_z)));
  }
}

auto ladder_owner(Engine::Core::World& world,
                  Engine::Core::EntityID id,
                  bool& standing) -> std::optional<int> {
  if (world.has<PendingRemovalComponent>(id) ||
      world.has<ConstructionPreviewComponent>(id)) {
    return std::nullopt;
  }
  if (const auto* unit = world.try_get<UnitComponent>(id)) {
    if (unit->spawn_type != Game::Units::SpawnType::WallLadder || unit->health <= 0) {
      return std::nullopt;
    }
    standing = true;
    return unit->owner_id;
  }
  if (const auto* site = world.try_get<WallConstructionSiteComponent>(id);
      site != nullptr && site->product_type == Game::Units::SpawnType::WallLadder) {
    standing = false;
    return site->owner_id;
  }
  return std::nullopt;
}

struct LadderHostCandidate {
  Engine::Core::EntityID id{0};
  float node_x{0.0F};
  float node_z{0.0F};
  std::int8_t inner_x{0};
  std::int8_t inner_z{0};
  float along{0.0F};
  float across{0.0F};
  bool has_stair{false};
  WallSegmentComponent::Ladder ladder{WallSegmentComponent::Ladder::None};
  Engine::Core::EntityID ladder_id{0};
};

auto nearest_ladder_host(Engine::Core::World& world,
                         int owner_id,
                         float x,
                         float z) -> std::optional<LadderHostCandidate> {
  std::optional<LadderHostCandidate> best;
  float best_score = std::numeric_limits<float>::max();
  for (auto [id, unit, transform, wall] : world.view<const UnitComponent,
                                                     const TransformComponent,
                                                     WallSegmentComponent>()) {
    if (unit.owner_id != owner_id || unit.health <= 0 ||
        unit.spawn_type != Game::Units::SpawnType::WallSegment ||
        world.has<PendingRemovalComponent>(id) ||
        world.has<WallConstructionSiteComponent>(id) || wall.freeform) {
      continue;
    }
    bool const runs_x = wall.inner_z != 0 && wall.inner_x == 0;
    bool const runs_z = wall.inner_x != 0 && wall.inner_z == 0;
    if (!runs_x && !runs_z) {
      continue;
    }
    float const dx = x - transform.position.x;
    float const dz = z - transform.position.z;
    float const along = runs_x ? dx : dz;
    float const across = runs_x ? dz * static_cast<float>(wall.inner_z)
                                : dx * static_cast<float>(wall.inner_x);
    if (std::abs(along) > WallWalk::k_ladder_host_reach || across < -3.0F ||
        across > 3.5F) {
      continue;
    }
    float const score = std::abs(along) + std::abs(across - 1.2F) * 0.5F;
    if (score < best_score) {
      best_score = score;
      best = LadderHostCandidate{id,
                                 transform.position.x,
                                 transform.position.z,
                                 wall.inner_x,
                                 wall.inner_z,
                                 along,
                                 across,
                                 wall.has_stair,
                                 wall.ladder,
                                 wall.ladder_id};
    }
  }
  return best;
}

auto ladder_spot(const LadderHostCandidate& host) -> std::pair<float, float> {
  float const reach = WallWalk::k_deck_outer_edge + WallWalk::k_ladder_run * 0.5F;
  return {host.node_x + static_cast<float>(host.inner_x) * reach,
          host.node_z + static_cast<float>(host.inner_z) * reach};
}

void hang_ladders(Engine::Core::World& world) {
  std::vector<Engine::Core::EntityID> ladders;
  for (auto [id, transform] : world.view<const TransformComponent>()) {
    (void)transform;
    bool standing = false;
    if (ladder_owner(world, id, standing).has_value()) {
      ladders.push_back(id);
    }
  }
  for (auto const id : ladders) {
    bool standing = false;
    auto const owner = ladder_owner(world, id, standing);
    auto const* transform = world.try_get<TransformComponent>(id);
    if (!owner.has_value() || transform == nullptr) {
      continue;
    }
    auto const host = nearest_ladder_host(
        world, *owner, transform->position.x, transform->position.z);
    if (!host.has_value() || host->across < 0.2F) {
      continue;
    }
    auto* wall = world.try_get<WallSegmentComponent>(host->id);
    if (wall == nullptr ||
        (wall->ladder == WallSegmentComponent::Ladder::Standing && !standing)) {
      continue;
    }
    wall->ladder = standing ? WallSegmentComponent::Ladder::Standing
                            : WallSegmentComponent::Ladder::Site;
    wall->ladder_id = id;
  }
}

} // namespace

auto WallNetworkService::find_ladder_placement(Engine::Core::World& world,
                                               int owner_id,
                                               float world_x,
                                               float world_z,
                                               Engine::Core::EntityID ignore_entity_id)
    -> LadderPlacement {
  LadderPlacement out;
  auto const host = nearest_ladder_host(world, owner_id, world_x, world_z);
  if (!host.has_value()) {
    out.failure_reason =
        QCoreApplication::translate("WallNetworkService",
                                    "A ladder leans on the town side of your own wall.")
            .toStdString();
    return out;
  }
  if (host->across < -0.3F) {
    out.failure_reason = QCoreApplication::translate(
                             "WallNetworkService",
                             "Ladders go on the town side of the wall, not outside it.")
                             .toStdString();
    return out;
  }
  if (host->has_stair) {
    out.failure_reason =
        QCoreApplication::translate("WallNetworkService",
                                    "This stretch of wall already has a stair.")
            .toStdString();
    return out;
  }
  if (host->ladder != WallSegmentComponent::Ladder::None &&
      host->ladder_id != ignore_entity_id) {
    out.failure_reason =
        QCoreApplication::translate("WallNetworkService",
                                    "This stretch of wall already has a ladder.")
            .toStdString();
    return out;
  }
  auto const [x, z] = ladder_spot(*host);
  out.valid = true;
  out.host_id = host->id;
  out.x = x;
  out.z = z;

  out.rotation_y = yaw_degrees_from_direction(-static_cast<float>(host->inner_x),
                                              -static_cast<float>(host->inner_z));
  return out;
}

void WallNetworkService::refresh_world(Engine::Core::World& world) {
  OwnerOccupancyMap connection_occupancy;
  build_connection_occupancy(world, connection_occupancy, true, true);
  OccupancySet const empty_occupancy;

  for (auto [entity, wall_ref] : world.entity_view<WallSegmentComponent>()) {
    auto* wall = &wall_ref;
    if (!is_live_wall_entity(&entity, true)) {
      continue;
    }

    auto owner_id = resolve_wall_network_owner_id(&entity);

    const auto occupancy_it = owner_id.has_value()
                                  ? connection_occupancy.find(*owner_id)
                                  : connection_occupancy.end();
    const auto& occupancy = occupancy_it != connection_occupancy.end()
                                ? occupancy_it->second
                                : empty_occupancy;
    OccupancySet self_cells;
    for (const auto& cell :
         wall_network_cells(&entity, {.x = wall->grid_x, .z = wall->grid_z})) {
      self_cells.insert(encode_key(cell.x, cell.z));
    }
    const auto mask =
        compute_connection_mask(occupancy, wall->grid_x, wall->grid_z, self_cells);
    update_wall_entity_visuals(world, &entity, wall, mask);
  }
  assign_wall_walk_sides(world);
  hang_ladders(world);

  Game::Session::services_for(world).building_collision->set_navigation_passages(
      collect_navigation_passages(world, connection_occupancy));
}

} // namespace Game::Systems
