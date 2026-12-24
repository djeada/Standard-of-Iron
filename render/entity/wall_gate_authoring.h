#pragma once

#include <string_view>

#include "game/core/wall_walk_geometry.h"
#include "game/units/building_body.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/wall_authoring.h"

namespace Render::GL {

// The gatehouse is authored in the units its spawn scale blows up. One metre of them,
// and the masses people meet, measured in them.
inline constexpr float k_gate_metre =
    1.0F / Game::Units::building_spawn_scale("wall_gate").vertical;
inline constexpr auto k_gatehouse =
    Game::Systems::WallWalk::k_gatehouse.times(k_gate_metre);

// Two of these grates, one above the other, shut the passage.
inline constexpr float k_gate_leaf_height = k_gatehouse.passage_top * 0.5F;

auto build_wall_gate_desc(std::string_view name_prefix,
                          const WallPalette& palette,
                          const WallGeometry& geometry) -> BuildingArchetypeDesc;

auto build_wall_gate_leaf_desc(std::string_view name_prefix,
                               const WallPalette& palette) -> BuildingArchetypeDesc;

} // namespace Render::GL
