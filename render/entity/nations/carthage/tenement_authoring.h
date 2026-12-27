#pragma once

#include <QVector3D>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

namespace Render::GL::Carthage {

auto build_tenement_desc(BuildingState state, int variant) -> BuildingArchetypeDesc;

[[nodiscard]] auto tenement_vent(int variant) -> QVector3D;

} // namespace Render::GL::Carthage
