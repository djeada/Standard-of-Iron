#pragma once

#include <QVector3D>

#include <string_view>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/market_goods.h"
#include "render/entity/town_dress.h"

namespace Render::GL {

// A house for many families, wall to wall with its neighbours: a shop, a door or a
// passage at the street, lodgings over it, and a roof they share. One description
// serves both nations; a look says which it is.
struct TenementLook {
  std::string_view name_prefix;
  const Dress::Style& dress;
  MarketGoodsPalette goods;
};

auto build_tenement_desc(const TenementLook& look,
                         BuildingState state,
                         int variant) -> BuildingArchetypeDesc;

// Where its smoke rises.
[[nodiscard]] auto tenement_vent(const Dress::Style& dress, int variant) -> QVector3D;

} // namespace Render::GL
