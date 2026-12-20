#pragma once

#include "game/visuals/town_layout.h"

namespace Render::GL {

namespace TenementLot = Game::Visuals::Town::TenementLot;
using Game::Visuals::Town::k_tenement_traits;
using Game::Visuals::Town::k_tenement_variant_count;
using Game::Visuals::Town::tenement_traits;
using Game::Visuals::Town::tenement_wall_top;
using Game::Visuals::Town::TenementGround;
using Game::Visuals::Town::TenementRoof;
using Game::Visuals::Town::TenementTraits;

[[nodiscard]] auto tenement_visual_variant(float world_x, float world_z) -> int;

} // namespace Render::GL
