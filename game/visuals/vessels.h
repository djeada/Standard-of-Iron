#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "game/util/turned_box.h"
#include "game/visuals/town_layout.h"

// The boats and ships of a harbour: what they measure and where one of them lies at a
// quay. The game decides by it where a hull fits, and the renderer planks the same
// hull.
namespace Game::Visuals::Vessels {

enum class Kind : std::uint8_t {
  Boat,
  Merchantman,
  Galley
};
inline constexpr std::array k_kinds{Kind::Boat, Kind::Merchantman, Kind::Galley};

// By this name the renderer knows them.
inline constexpr const char* k_renderer = "troops/vessel";

// All lengths are the mesh's own, so many metres to each, and its heights are above the
// water.
inline constexpr float k_scale = 1.95F;
// A quay stands so high out of the water a dock is built for.
inline constexpr float k_quay = 0.42F;

// Along the hull runs t, from the stern at -1 to the bow at 1.
struct HullLines {
  // The open water between the quay and the hull.
  float quay_gap{0.0F};
  float half_length{0.0F};
  float half_beam{0.0F};
  float freeboard{0.0F};
  float bow_sheer{0.0F};
  float stern_sheer{0.0F};
  float fullness{0.0F};
  float bulwark{0.0F};
  int sections{0};
  // What stands out past the planks: the stem with its figurehead or ram, the
  // sternpost, and the oars and shields on the side of the quay and that of the sea.
  float past_bow{0.0F};
  float past_stern{0.0F};
  float past_quay_side{0.0F};
  float past_sea_side{0.0F};

  [[nodiscard]] auto beam(float t) const -> float {
    float const body = std::max(0.0F, 1.0F - std::pow(std::abs(t), fullness));
    return half_beam * std::pow(body, 0.6F);
  }
  [[nodiscard]] auto rail(float t) const -> float {
    float const rise = t >= 0.0F ? bow_sheer : stern_sheer;
    return freeboard + (rise * std::pow(std::abs(t), 2.2F));
  }
  [[nodiscard]] auto deck(float t) const -> float { return rail(t) - bulwark; }
};

// The merchantman keeps close to the 14.5 : 4 of the Kyrenia ship.
[[nodiscard]] constexpr auto lines_of(Kind kind) -> HullLines {
  switch (kind) {
  case Kind::Merchantman:
    return {.quay_gap = 0.14F,
            .half_length = 1.95F,
            .half_beam = 0.54F,
            .freeboard = 0.46F,
            .bow_sheer = 0.20F,
            .stern_sheer = 0.30F,
            .fullness = 2.3F,
            .bulwark = 0.11F,
            .sections = 18,
            .past_bow = 0.46F,
            .past_stern = 0.15F,
            .past_quay_side = 0.04F,
            .past_sea_side = 0.04F};
  case Kind::Galley:
    return {.quay_gap = 0.40F,
            .half_length = 2.40F,
            .half_beam = 0.30F,
            .freeboard = 0.30F,
            .bow_sheer = 0.10F,
            .stern_sheer = 0.40F,
            .fullness = 2.0F,
            .bulwark = 0.06F,
            .sections = 16,
            .past_bow = 0.46F,
            .past_stern = 0.15F,
            .past_quay_side = 0.12F,
            .past_sea_side = 0.76F};
  case Kind::Boat:
    break;
  }
  return {.quay_gap = 0.12F,
          .half_length = 0.98F,
          .half_beam = 0.31F,
          .freeboard = 0.24F,
          .bow_sheer = 0.13F,
          .stern_sheer = 0.10F,
          .fullness = 2.2F,
          .bulwark = 0.13F,
          .sections = 12,
          .past_bow = 0.30F,
          .past_stern = 0.07F,
          .past_quay_side = 0.04F,
          .past_sea_side = 0.04F};
}

// The ground plan of a vessel that lies at `at` with its bow towards `yaw`. The quay is
// on the side its own x axis points to.
[[nodiscard]] inline auto hull_box(Kind kind,
                                   Game::Systems::PlanarPoint at,
                                   float yaw_degrees) -> Game::Systems::TurnedBox {
  auto const lines = lines_of(kind);
  auto box = Game::Systems::box_facing(
      at,
      yaw_degrees,
      (lines.half_beam + (0.5F * (lines.past_quay_side + lines.past_sea_side))) *
          k_scale,
      (lines.half_length + (0.5F * (lines.past_bow + lines.past_stern))) * k_scale);
  return box.moved(
      box.out_of_body(0.5F * (lines.past_quay_side - lines.past_sea_side) * k_scale,
                      0.5F * (lines.past_bow - lines.past_stern) * k_scale));
}

// What a boat holds: benches for its rowers, who sit with their backs to the bow and
// hold their oars that far before them, and the place of whoever steers.
inline constexpr std::array k_benches{0.44F, 0.02F};
inline constexpr float k_bench = 0.10F;
inline constexpr float k_reach = 0.15F;
inline constexpr float k_oar_loom = 0.19F;
inline constexpr float k_helm = -0.46F;
// The boards at the helm are so thick.
inline constexpr float k_boards = 0.016F;

// How high over the water he has his feet there.
[[nodiscard]] inline auto helm_floor() -> float {
  auto const boat = lines_of(Kind::Boat);
  // The helm boards are flat at the half-stern section of the curved deck.
  return boat.deck(-0.5F) + k_boards;
}

// How far along the quay from the middle of its dock a vessel lies. A ship has its
// gangplank and its bollards there; a boat goes wherever there is room for it.
inline constexpr float k_ship_berth = 0.30F;
inline constexpr std::array k_boat_berths{
    0.42F, 0.0F, 0.80F, -0.40F, -0.80F, 1.10F, -1.10F};

// So much further round than its dock every vessel faces: its bow lies along the quay.
inline constexpr float k_bow_from_quay = 90.0F;

[[nodiscard]] inline auto berth_at(Kind kind,
                                   Game::Systems::PlanarPoint dock,
                                   float dock_yaw,
                                   float along) -> Game::Systems::PlanarPoint {
  auto const lines = lines_of(kind);
  auto const quay = Game::Systems::box_facing(dock, dock_yaw, 0.0F, 0.0F);
  return quay.world(
      {.x = along * k_scale,
       .z = (Town::MarketLot::k_half + lines.quay_gap + lines.half_beam) * k_scale});
}

// What a dock deals in, and so what lies on its quay and who calls there.
inline constexpr int k_dock_trades = 4;
inline constexpr int k_fishing_dock = 2;

[[nodiscard]] inline auto dock_trade(float world_x, float world_z) -> int {
  if (!std::isfinite(world_x) || !std::isfinite(world_z)) {
    return 0;
  }
  constexpr float k_lot = 5.5F;
  constexpr int k_galleys = 3;
  auto const lot_x = static_cast<std::int32_t>(std::lround(world_x / k_lot));
  auto const lot_z = static_cast<std::int32_t>(std::lround(world_z / k_lot));
  // Only every other dock is one for ships: they are longer than their quay.
  if (((lot_x + lot_z) & 1) == 0) {
    return (Town::cell_hash(lot_x, lot_z, 0x3C6EF372U) & 1U) != 0U ? k_galleys : 0;
  }
  return 1 + static_cast<int>(Town::cell_hash(lot_x, lot_z, 0xBB67AE85U) & 1U);
}

// Who would like to moor there. Where there is no room for a ship a boat ties up.
[[nodiscard]] constexpr auto caller_at(int trade) -> Kind {
  switch (trade) {
  case 0:
    return Kind::Merchantman;
  case 3:
    return Kind::Galley;
  default:
    return Kind::Boat;
  }
}

} // namespace Game::Visuals::Vessels
