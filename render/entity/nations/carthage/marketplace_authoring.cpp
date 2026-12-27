#include "render/entity/nations/carthage/marketplace_authoring.h"

#include "game/visuals/town_layout.h"
#include "render/entity/market_square_authoring.h"
#include "render/entity/plaza_authoring.h"
#include "render/entity/town_dress.h"

namespace Render::GL::Carthage {

auto build_marketplace_desc(BuildingState state) -> BuildingArchetypeDesc {
  namespace Lot = Game::Visuals::Town::PunicMarketLot;
  static const MarketSquareLook k_look{
      .name = "carthage_marketplace",
      .dress = Dress::carthage_style(),
      .yard = Lot::k_yard,
      .range_front = Lot::k_range_front,
      .range_back = Lot::k_range_back,
      .wall_top = 0.14F + Lot::k_range_wall,
      .roof_low = Lot::k_range_roof,
      .roof_high = Lot::k_range_roof,
      .goods = carthage_plaza_look().goods,
  };
  return build_market_square_desc(k_look, state);
}

} // namespace Render::GL::Carthage
