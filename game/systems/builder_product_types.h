#pragma once

#include <algorithm>
#include <string_view>

namespace Game::Systems {

inline constexpr std::string_view k_builder_product_cut_tree = "cut_tree";
inline constexpr std::string_view k_builder_product_collect_stone = "collect_stone";
inline constexpr std::string_view k_builder_product_collect_iron_ore =
    "collect_iron_ore";
inline constexpr std::string_view k_builder_product_harvest_grain = "harvest_grain";
inline constexpr std::string_view k_builder_product_slaughter_sheep = "slaughter_sheep";
inline constexpr std::string_view k_builder_product_repair = "repair_structure";
inline constexpr std::string_view k_builder_product_dismantle = "dismantle_structure";

inline constexpr float k_builder_repair_tick_seconds = 1.2F;

inline constexpr float k_site_bypass_reach = 2.5F;

// How long a crew leaves a resource alone after failing to reach it. A node
// the walk gave up on stays off the list longer than one the route search
// merely could not connect, since the walk cost real time to learn it.
inline constexpr float k_unreachable_gather_node_skip_seconds = 90.0F;
inline constexpr float k_unrouted_gather_node_skip_seconds = 45.0F;

[[nodiscard]] inline auto gather_bypass_reach(float navigation_clearance) -> float {
  return k_site_bypass_reach + std::max(0.0F, navigation_clearance);
}

inline constexpr std::string_view k_builder_product_wall_segment = "wall_segment";
inline constexpr std::string_view k_builder_product_wall_gate = "wall_gate";
inline constexpr std::string_view k_builder_product_wall_ladder = "wall_ladder";

[[nodiscard]] inline auto
is_harvest_builder_product(std::string_view product_type) -> bool {
  return product_type == k_builder_product_cut_tree ||
         product_type == k_builder_product_collect_stone ||
         product_type == k_builder_product_collect_iron_ore;
}

[[nodiscard]] inline auto
is_food_builder_product(std::string_view product_type) -> bool {
  return product_type == k_builder_product_harvest_grain ||
         product_type == k_builder_product_slaughter_sheep;
}

[[nodiscard]] inline auto
is_gather_builder_product(std::string_view product_type) -> bool {
  return is_harvest_builder_product(product_type) ||
         is_food_builder_product(product_type);
}

[[nodiscard]] inline auto
is_wall_builder_product(std::string_view product_type) -> bool {
  return product_type == k_builder_product_wall_segment ||
         product_type == k_builder_product_wall_gate ||
         product_type == k_builder_product_wall_ladder;
}

} // namespace Game::Systems
