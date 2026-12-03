#pragma once

#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

#include <cstdint>

namespace MapEditor {

class MapData;

// The battlefield's walkability as the game builds it (#1652): the map in
// memory goes through the game's MapLoader into a TerrainService, and every
// cell is asked the game's own is_walkable. Nothing here is an editor rule.
//
// What it does not know, and says so: buildings and props placed at runtime,
// formation width and crowd traffic. A route found here is necessary for
// troops to get there, not a promise that a whole formation will.
enum class WalkCell : std::uint8_t {
  Open,
  // Water a bridge deck or a ford makes passable.
  Crossing,
  // A hill's way up.
  HillEntrance,
  Water,
  // Mountain, cliff or a hill's steep side.
  Blocked,
};

struct WalkabilityGrid {
  bool loaded = false;
  QString error;
  int width = 0;
  int height = 0;
  bool world_coordinates = false;
  float tile_size = 1.0F;
  QVector<WalkCell> cells;

  [[nodiscard]] auto in_bounds(QPoint cell) const -> bool {
    return cell.x() >= 0 && cell.y() >= 0 && cell.x() < width && cell.y() < height;
  }
  [[nodiscard]] auto at(QPoint cell) const -> WalkCell {
    return cells[cell.y() * width + cell.x()];
  }
  [[nodiscard]] auto passable(QPoint cell) const -> bool {
    return in_bounds(cell) && at(cell) <= WalkCell::HillEntrance;
  }
  // Document coordinates (what the canvas uses) to and from cells.
  [[nodiscard]] auto cell_of(QPointF document) const -> QPoint;
  [[nodiscard]] auto centre_of(QPoint cell) const -> QPointF;
  // The document-space rectangle the grid covers.
  [[nodiscard]] auto document_rect() const -> QRectF;
};

[[nodiscard]] auto build_walkability(const MapData& map) -> WalkabilityGrid;

// One pixel per cell, translucent; row z, column x.
[[nodiscard]] auto walkability_image(const WalkabilityGrid& grid) -> QImage;

struct RouteCheck {
  bool reachable = false;
  // Document coordinates, from the source cell to the destination, thinned to
  // the turns; empty when unreachable.
  QVector<QPointF> route;
  // Why there is no route, or what the route leaves out.
  QString explanation;
  // How many cells the source can reach: the size of its walkable region.
  int reachable_cells = 0;
};

// 8-connected, no corner cutting between two blocked cells, as the game's
// grid pathfinder moves.
[[nodiscard]] auto check_route(const WalkabilityGrid& grid, QPointF from, QPointF to)
    -> RouteCheck;

} // namespace MapEditor
