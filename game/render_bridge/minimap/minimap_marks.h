#pragma once

#include <QPointF>
#include <QRect>

#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "../../units/spawn_type.h"
#include "minimap_palette.h"

class QPainter;

namespace Game::Map::Minimap {

// What tells the sides apart before any colour does: friends have a light edge and
// are round or square, foes have a dark edge and stand on their point.
enum class MarkSide : std::uint8_t {
  Own,
  Ally,
  Foe,
  Neutral
};

[[nodiscard]] constexpr auto is_friendly(MarkSide side) -> bool {
  return side == MarkSide::Own || side == MarkSide::Ally;
}

// Half the width of the mark of a barracks or a village, in stroke units.
inline constexpr float k_place_half = 5.0F;

void draw_place(QPainter& painter,
                const QPointF& centre,
                float unit,
                MarkSide side,
                const Pigment& owner);

struct Block {
  float world_x = 0.0F;
  float world_z = 0.0F;
  float rotation_deg = 0.0F;
  Game::Units::SpawnType type = Game::Units::SpawnType::Home;
  MarkSide side = MarkSide::Neutral;
  Pigment owner;
  bool selected = false;
};

using ToPixel = std::function<std::pair<float, float>(float world_x, float world_z)>;

// Buildings seen from above at their true size and turn. Rows of houses grow
// together into one mass, because a gap thinner than a pixel is only noise, and what
// stays open are the streets. Walls are lines on top of it. Only `part` of the picture
// is painted, exactly as it would look if all of it were.
void draw_town(QPainter& painter,
               const std::vector<Block>& blocks,
               const ToPixel& to_pixel,
               float unit,
               const QRect& part);

// How far from its place a building of this type can change the picture, in pixels.
[[nodiscard]] auto
block_reach(Game::Units::SpawnType type, float pixels_per_metre, float unit) -> float;

// The same for a flame.
inline constexpr float k_fire_reach = 8.0F;

// Flames over everything that burns. Neighbouring fires become one.
void draw_fires(QPainter& painter, const std::vector<QPointF>& places, float unit);

} // namespace Game::Map::Minimap
