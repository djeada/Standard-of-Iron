#pragma once

#include <QVector3D>

#include "render/entity/barracks_activity.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

namespace Render::GL::Roman {

namespace barracks_detail {

inline constexpr QVector3D k_cookhouse_vent{0.78F, 2.36F, -0.64F};

inline constexpr BarracksGrounds k_grounds{.parade_centre = {-2.86F, 0.0F, 0.10F},
                                           .parade_half_x = 0.92F,
                                           .parade_half_z = 1.30F,
                                           .smithy_centre = {-0.30F, 0.0F, -2.24F}};

} // namespace barracks_detail

auto build_barracks_desc(BuildingState state) -> BuildingArchetypeDesc;
auto build_barracks_grounds_desc(BuildingState state) -> BuildingArchetypeDesc;

} // namespace Render::GL::Roman
