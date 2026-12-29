#include "render/entity/market_lot.h"

#include "game/visuals/town_layout.h"

namespace Render::GL {

auto portico_visual_variant(float world_x, float world_z) -> int {
  return portico_run_variant(lot_run_seed(world_x, world_z, 0.0F, 1.0F));
}

} // namespace Render::GL
