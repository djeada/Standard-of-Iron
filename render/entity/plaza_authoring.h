#pragma once

#include <QVector3D>

#include <string_view>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/market_goods.h"

namespace Render::GL {

// What stands in the open of a square: market stalls and a public fountain.
// One description serves both nations; a look says which it is.
struct PlazaLook {
  std::string_view stalls_prefix;
  std::string_view fountain_prefix;
  bool punic{false};
  QVector3D stone;
  QVector3D stone_shade;
  QVector3D stone_dark;
  QVector3D marble;
  QVector3D cloth_pale;
  MarketGoodsPalette goods;
};

[[nodiscard]] auto roman_plaza_look() -> const PlazaLook&;
[[nodiscard]] auto carthage_plaza_look() -> const PlazaLook&;

auto build_stalls_desc(const PlazaLook& look,
                       BuildingState state,
                       int variant) -> BuildingArchetypeDesc;

auto build_fountain_desc(const PlazaLook& look,
                         BuildingState state) -> BuildingArchetypeDesc;

} // namespace Render::GL
