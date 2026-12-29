#pragma once

#include <cstdint>

#include "game/visuals/town_layout.h"

namespace Render::GL {

namespace MarketLot = Game::Visuals::Town::MarketLot;

inline constexpr std::uint8_t k_lot_team_slot = 0;
inline constexpr std::uint8_t k_lot_wall_slot = 1;
inline constexpr std::uint8_t k_lot_accent_slot = 2;
inline constexpr std::uint8_t k_lot_cloth_slot = 3;

using Game::Visuals::Town::k_portico_walk_variants;
inline constexpr int k_portico_basilica_variant = 3;
inline constexpr int k_portico_variant_count = 4;
using Game::Visuals::Town::DockLot::k_dock_galley_variant;
using Game::Visuals::Town::DockLot::k_dock_merchantman_variant;
inline constexpr int k_dock_variant_count = 4;

[[nodiscard]] constexpr auto dock_variant_moors_ship(int variant) noexcept -> bool {
  return variant == k_dock_merchantman_variant || variant == k_dock_galley_variant;
}

using Game::Visuals::Town::lot_run_seed;
using Game::Visuals::Town::portico_run_variant;
[[nodiscard]] auto portico_visual_variant(float world_x, float world_z) -> int;

using Game::Visuals::Town::DockLot::dock_visual_variant;

} // namespace Render::GL
