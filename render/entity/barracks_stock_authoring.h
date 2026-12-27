#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/town_dress.h"

// The stores beside every barracks, in the units of the world.
namespace Render::GL {

// Three bays behind a low wall, open towards the carriers who fill them.
[[nodiscard]] auto build_stock_yard_desc(const Dress::Style& style,
                                         BuildingState state) -> BuildingArchetypeDesc;

enum class StockLoad : std::uint8_t {
  Wood,
  Stone,
  Iron,
  Food
};
inline constexpr std::array k_stock_loads{
    StockLoad::Wood, StockLoad::Stone, StockLoad::Iron, StockLoad::Food};

// So many pieces of it lie there when the stores are full.
[[nodiscard]] constexpr auto stock_pieces(StockLoad load) -> int {
  switch (load) {
  case StockLoad::Wood:
  case StockLoad::Iron:
    return 9;
  case StockLoad::Stone:
    return 10;
  case StockLoad::Food:
    return 6;
  }
  return 0;
}
[[nodiscard]] auto stock_load_name(StockLoad load, int pieces) -> std::string;

// What a load is painted with, from the palette of its instance.
inline constexpr std::uint8_t k_stock_main_slot = 1;
inline constexpr std::uint8_t k_stock_second_slot = 2;
// The first so many pieces of a load.
[[nodiscard]] auto build_stock_load_desc(StockLoad load,
                                         int pieces) -> BuildingArchetypeDesc;

} // namespace Render::GL
