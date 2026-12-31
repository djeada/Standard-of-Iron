#pragma once

#include <array>
#include <optional>
#include <string_view>

#include "builder_product_types.h"
#include "resource_types.h"

namespace Game::Systems {

inline constexpr int k_cut_tree_wood_reward = 80;
inline constexpr int k_collect_stone_reward = 35;
inline constexpr int k_collect_iron_ore_reward = 45;
inline constexpr int k_harvest_grain_food_reward = 60;
inline constexpr int k_slaughter_sheep_food_reward = 35;

inline constexpr float k_farm_growth_cycle_seconds = 60.0F;

struct HarvestProduct {
  ResourceType resource;
  std::string_view product;
  int reward;
};

// Grain is the default food order. Slaughter requires a specific animal.
inline constexpr std::array k_harvest_products{
    HarvestProduct{
        ResourceType::Wood, k_builder_product_cut_tree, k_cut_tree_wood_reward},
    HarvestProduct{
        ResourceType::Stone, k_builder_product_collect_stone, k_collect_stone_reward},
    HarvestProduct{ResourceType::Iron,
                   k_builder_product_collect_iron_ore,
                   k_collect_iron_ore_reward},
    HarvestProduct{ResourceType::Food,
                   k_builder_product_harvest_grain,
                   k_harvest_grain_food_reward},
    HarvestProduct{ResourceType::Food,
                   k_builder_product_slaughter_sheep,
                   k_slaughter_sheep_food_reward},
};

[[nodiscard]] constexpr auto
harvest_product_for_resource(ResourceType type) -> std::string_view {
  for (const auto& entry : k_harvest_products) {
    if (entry.resource == type) {
      return entry.product;
    }
  }
  return {};
}

[[nodiscard]] constexpr auto is_gatherable_resource(ResourceType type) -> bool {
  return !harvest_product_for_resource(type).empty();
}

[[nodiscard]] constexpr auto resource_for_harvest_product(std::string_view product_type)
    -> std::optional<ResourceType> {
  for (const auto& entry : k_harvest_products) {
    if (entry.product == product_type) {
      return entry.resource;
    }
  }
  return std::nullopt;
}

[[nodiscard]] constexpr auto
harvest_product_yield(std::string_view product_type) -> int {
  for (const auto& entry : k_harvest_products) {
    if (entry.product == product_type) {
      return entry.reward;
    }
  }
  return 0;
}

[[nodiscard]] constexpr auto harvest_yield(ResourceType type) -> int {
  return harvest_product_yield(harvest_product_for_resource(type));
}

} // namespace Game::Systems
