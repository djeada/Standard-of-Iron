#pragma once

#include <array>
#include <optional>
#include <string_view>

#include "../core/wall_walk_geometry.h"

namespace Game::Units {

struct BuildingBodyExtent {
  std::string_view type;
  float width;
  float depth;
  float offset_x;
  float offset_z;
};

// The gate is drawn half as large again as it is authored.
inline constexpr float k_wall_gate_scale = 1.5F;

inline constexpr std::array<BuildingBodyExtent, 9> k_building_body_extents{{
    {"barracks", 3.85F, 3.80F, 0.0F, -0.02F},
    {"home", 2.36F, 2.42F, 0.0F, 0.03F},
    {"marketplace", 2.80F, 2.80F, 0.0F, 0.0F},
    {"temple", 6.32F, 4.66F, -0.38F, 0.0F},
    {"farm", 1.98F, 2.04F, 0.0F, 0.03F},
    {"defense_tower", 2.60F, 2.60F, 0.0F, 0.0F},
    {"wall_segment",
     2.0F * Game::Systems::WallWalk::k_piece_half_length,
     2.0F * Game::Systems::WallWalk::k_half_thickness,
     0.0F,
     0.0F},
    {"wall_gate",
     2.0F * Game::Systems::WallWalk::k_gatehouse.half_span() / k_wall_gate_scale,
     2.0F * Game::Systems::WallWalk::k_gatehouse.tower_half / k_wall_gate_scale,
     0.0F,
     0.0F},
    // A barracks the Iron Sepulcher holds draws no hall, only its shrine.
    {"sepulcher_shrine", 1.2F, 1.2F, 0.0F, 0.0F},
}};

// These civic buildings occupy market lots but have their own ground plans.
// Dimensions are in world metres. The amphitheatre's rectangular bodies
// follow the chord halfway down each wedge, clear of the gate passages.
struct LandmarkPlan {
  std::string_view style;
  float width;
  float depth;
};

inline constexpr std::array<LandmarkPlan, 11> k_marketplace_landmark_plans{{
    {"curia_julia", 18.0F, 20.0F},
    {"pantheon", 15.0F, 18.0F},
    {"trajan_column", 4.4F, 4.4F},
    {"triumphal_arch", 10.0F, 4.0F},
    {"byrsa_palace", 28.0F, 20.0F},
    {"colosseum", 4.30F, 14.0F},
    {"colosseum_left", 4.30F, 14.0F},
    {"colosseum_right", 4.30F, 14.0F},
    {"colosseum_turn", 3.84F, 14.0F},
    {"colosseum_turn_left", 3.84F, 14.0F},
    {"colosseum_turn_right", 3.84F, 14.0F},
}};

[[nodiscard]] constexpr auto
find_marketplace_landmark_plan(std::string_view style) -> const LandmarkPlan* {
  for (const auto& plan : k_marketplace_landmark_plans) {
    if (plan.style == style) {
      return &plan;
    }
  }
  return nullptr;
}

// Below this share of its health a building is drawn battered, and what it hung out
// over the street is down.
inline constexpr float k_whole_building = 0.70F;

[[nodiscard]] constexpr auto is_battered(int health, int max_health) -> bool {
  return static_cast<float>(health) < k_whole_building * static_cast<float>(max_health);
}

struct BuildingSpawnScale {
  std::string_view type;
  float horizontal;
  float vertical;
};

// Heights are set against the people: a ground storey stands about two metres,
// so a door clears a soldier and a commander has to look up at an upper window.
inline constexpr std::array<BuildingSpawnScale, 11> k_building_spawn_scales{{
    {"barracks", 2.34F, 2.0F},
    {"home", 1.8F, 2.0F},
    {"temple", 1.30F, 1.65F},
    {"marketplace", 1.95F, 2.0F},
    {"farm", 7.14F, 5.1F},
    {"defense_tower", 1.25F, 2.0F},
    {"wall_gate", k_wall_gate_scale, k_wall_gate_scale},

    // The four nation-unique buildings are authored in world units.
    {"mercenary_camp", 1.0F, 1.0F},
    {"elephant_stables", 1.0F, 1.0F},
    {"fabrica", 1.0F, 1.0F},
    {"castra", 1.0F, 1.0F},
}};

[[nodiscard]] constexpr auto
building_spawn_scale(std::string_view type) -> BuildingSpawnScale {
  for (const auto& scale : k_building_spawn_scales) {
    if (scale.type == type) {
      return scale;
    }
  }
  return {type, 1.0F, 1.0F};
}

[[nodiscard]] constexpr auto
find_building_body_extent(std::string_view type) -> std::optional<BuildingBodyExtent> {
  for (const auto& extent : k_building_body_extents) {
    if (extent.type == type) {
      return extent;
    }
  }
  return std::nullopt;
}

// The hall with its drill ground, forge and stock yard.
inline constexpr std::array<BuildingBodyExtent, 1> k_building_foundation_extents{{
    {"barracks", 6.70F, 4.78F, -0.49F, -0.48F},
}};

[[nodiscard]] constexpr auto find_building_foundation_extent(std::string_view type)
    -> std::optional<BuildingBodyExtent> {
  for (const auto& extent : k_building_foundation_extents) {
    if (extent.type == type) {
      return extent;
    }
  }
  return find_building_body_extent(type);
}

[[nodiscard]] constexpr auto as_built(std::optional<BuildingBodyExtent> extent)
    -> std::optional<BuildingBodyExtent> {
  if (extent.has_value()) {
    float const scale = building_spawn_scale(extent->type).horizontal;
    extent->width *= scale;
    extent->depth *= scale;
    extent->offset_x *= scale;
    extent->offset_z *= scale;
  }
  return extent;
}

[[nodiscard]] constexpr auto find_building_body_world_extent(std::string_view type)
    -> std::optional<BuildingBodyExtent> {
  return as_built(find_building_body_extent(type));
}

[[nodiscard]] constexpr auto find_building_foundation_world_extent(
    std::string_view type) -> std::optional<BuildingBodyExtent> {
  return as_built(find_building_foundation_extent(type));
}

} // namespace Game::Units
