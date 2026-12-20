#include "render/entity/tenement_layout.h"

#include "game/visuals/town_layout.h"

namespace Render::GL {

auto tenement_visual_variant(float world_x, float world_z) -> int {
  return Game::Visuals::Town::tenement_visual_variant(world_x, world_z);
}

} // namespace Render::GL
