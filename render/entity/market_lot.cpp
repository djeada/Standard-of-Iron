#include "render/entity/market_lot.h"

#include <cmath>

#include "game/visuals/town_layout.h"

namespace Render::GL {

auto portico_visual_variant(float world_x, float world_z) -> int {
  return portico_run_variant(lot_run_seed(world_x, world_z, 0.0F, 1.0F));
}

auto dock_visual_variant(float world_x, float world_z) -> int {
  if (!std::isfinite(world_x) || !std::isfinite(world_z)) {
    return 0;
  }
  constexpr float k_lot = 5.5F;
  const auto lot_x = static_cast<std::int32_t>(std::lround(world_x / k_lot));
  const auto lot_z = static_cast<std::int32_t>(std::lround(world_z / k_lot));

  if (((lot_x + lot_z) & 1) == 0) {
    return (Game::Visuals::Town::cell_hash(lot_x, lot_z, 0x3C6EF372U) & 1U) != 0U
               ? k_dock_galley_variant
               : k_dock_merchantman_variant;
  }
  return 1 + static_cast<int>(
                 Game::Visuals::Town::cell_hash(lot_x, lot_z, 0xBB67AE85U) & 1U);
}

} // namespace Render::GL
