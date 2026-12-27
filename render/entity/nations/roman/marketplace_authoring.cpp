#include "render/entity/nations/roman/marketplace_authoring.h"

#include "game/visuals/town_layout.h"
#include "render/entity/market_square_authoring.h"
#include "render/entity/plaza_authoring.h"
#include "render/entity/town_dress.h"

namespace Render::GL::Roman {

auto build_marketplace_desc(BuildingState state) -> BuildingArchetypeDesc {
  namespace Lot = Game::Visuals::Town::RomanMarketLot;
  static const MarketSquareLook k_look{
      .name = "roman_marketplace",
      .dress = Dress::roman_style(),
      .yard = Lot::k_yard,
      .range_front = Lot::k_range_front,
      .range_back = Lot::k_range_back,
      .wall_top = Lot::k_wall_top,
      .roof_low = Lot::k_roof_low,
      .roof_high = Lot::k_roof_high,
      .fountain = true,
      .goods = roman_plaza_look().goods,
  };
  return build_market_square_desc(k_look, state);
}

} // namespace Render::GL::Roman
