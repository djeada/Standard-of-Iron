#include "builder_site_geometry.h"

#include <algorithm>

#include "../../builder_product_types.h"
#include "../../building_collision_registry.h"
#include "../../economy/build_site.h"
#include "../ai_utils.h"
#include "builder_catalog.h"

namespace Game::Systems::AI {

namespace {
constexpr float k_wall_slot_clearance = 1.45F;
constexpr float k_gate_half_span = 4.5F;
constexpr float MAP_EDGE_PADDING = 5.0F;
} // namespace

auto footprint_half_extent(const std::string& building_type) -> float {
  if (building_type == BUILDING_TYPE_WALL_GATE) {
    return k_gate_half_span;
  }
  const auto size = BuildingCollisionRegistry::get_building_size(building_type);
  return 0.5F * std::max(size.width, size.depth);
}

auto slot_clearance(const char* building_type,
                    Game::Units::SpawnType standing) -> float {
  if (building_type == nullptr) {
    return k_slot_gap;
  }
  const std::string_view type_view(building_type);
  if ((type_view == BUILDING_TYPE_WALL_SEGMENT ||
       type_view == BUILDING_TYPE_WALL_GATE) &&
      Game::Units::is_wall_network_spawn(standing)) {
    return k_wall_slot_clearance;
  }
  return footprint_half_extent(std::string(type_view)) +
         footprint_half_extent(Game::Units::spawn_typeToString(standing)) + k_slot_gap;
}

auto site_lies_on_the_map(const AISnapshot& snapshot,
                          const char* building_type,
                          float world_x,
                          float world_z) -> bool {
  if (!snapshot.has_map_bounds || building_type == nullptr) {
    return true;
  }
  const float reach =
      std::max(MAP_EDGE_PADDING, footprint_half_extent(std::string(building_type)));
  return world_x >= snapshot.map_min_x + reach &&
         world_x <= snapshot.map_max_x - reach &&
         world_z >= snapshot.map_min_z + reach && world_z <= snapshot.map_max_z - reach;
}

auto site_is_free(const AISnapshot& snapshot,
                  const char* building_type,
                  float world_x,
                  float world_z) -> bool {
  if (!site_lies_on_the_map(snapshot, building_type, world_x, world_z)) {
    return false;
  }
  for (const auto& entity : snapshot.friendly_units) {
    if (!entity.is_building) {
      continue;
    }
    const float clearance = slot_clearance(building_type, entity.spawn_type);
    if (distance_squared(entity.pos_x, 0.0F, entity.pos_z, world_x, 0.0F, world_z) <=
        clearance * clearance) {
      return false;
    }
  }
  return true;
}

auto builders_can_reach_site(const AISnapshot& snapshot,
                             const char* building_type,
                             float world_x,
                             float world_z) -> bool {
  if (building_type == nullptr || is_wall_builder_product(building_type)) {
    return true;
  }
  bool cut_off = false;
  for (const auto& entity : snapshot.friendly_units) {
    if (entity.spawn_type != Game::Units::SpawnType::Builder || entity.health <= 0) {
      continue;
    }
    switch (site_access_on_foot(entity.pos_x, entity.pos_z, world_x, world_z)) {
    case SiteAccess::Reachable:
      return true;
    case SiteAccess::CutOff:
      cut_off = true;
      break;
    case SiteAccess::Unknown:
      break;
    }
  }
  return !cut_off;
}

void clamp_to_map_bounds(const AISnapshot& snapshot, float& x, float& z) {
  if (!snapshot.has_map_bounds) {
    return;
  }

  const float min_x = snapshot.map_min_x + MAP_EDGE_PADDING;
  const float max_x = snapshot.map_max_x - MAP_EDGE_PADDING;
  const float min_z = snapshot.map_min_z + MAP_EDGE_PADDING;
  const float max_z = snapshot.map_max_z - MAP_EDGE_PADDING;

  x = std::clamp(x, min_x, max_x);
  z = std::clamp(z, min_z, max_z);
}

} // namespace Game::Systems::AI
