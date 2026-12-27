#pragma once

#include <QVector3D>

#include <string_view>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/market_goods.h"
#include "render/entity/market_lot.h"
#include "render/entity/town_dress.h"

namespace Render::GL {

struct PorticoLook {
  std::string_view name_prefix;
  const Dress::Style& dress;
  MarketGoodsPalette goods;
};

[[nodiscard]] auto roman_portico_look() -> const PorticoLook&;
[[nodiscard]] auto carthage_portico_look() -> const PorticoLook&;

auto build_portico_desc(const PorticoLook& look,
                        BuildingState state,
                        int variant) -> BuildingArchetypeDesc;

} // namespace Render::GL
