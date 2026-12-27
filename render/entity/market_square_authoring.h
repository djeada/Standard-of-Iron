#pragma once

#include <QVector3D>

#include <string_view>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/market_goods.h"
#include "render/entity/town_dress.h"

namespace Render::GL {

// A walled-in market: a paved square behind two gate pillars, a range of three shops
// along its far side, a booth to the left and right and water in the middle. Both
// nations trade on the same plan; the look says who built it.
struct MarketSquareLook {
  std::string_view name;
  const Dress::Style& dress;
  // Measures of the lot, as the collision knows them.
  float yard{0.14F};
  float range_front{0.5F};
  float range_back{1.24F};
  float wall_top{0.76F};
  float roof_low{0.84F};
  float roof_high{0.84F};
  // Running water, or a well.
  bool fountain{false};
  MarketGoodsPalette goods;
};

// It looks along -x.
auto build_market_square_desc(const MarketSquareLook& look,
                              BuildingState state) -> BuildingArchetypeDesc;

} // namespace Render::GL
