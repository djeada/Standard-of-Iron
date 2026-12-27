#pragma once

#include <QVector3D>

#include <string_view>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/market_goods.h"
#include "render/entity/market_lot.h"
#include "render/entity/town_dress.h"

namespace Render::GL {

struct DockLook {
  std::string_view name_prefix;
  const Dress::Style& dress;
  QVector3D hull;
  MarketGoodsPalette goods;
};

[[nodiscard]] auto roman_dock_look() -> const DockLook&;
[[nodiscard]] auto carthage_dock_look() -> const DockLook&;

auto build_dock_desc(const DockLook& look,
                     BuildingState state,
                     int variant) -> BuildingArchetypeDesc;

} // namespace Render::GL
