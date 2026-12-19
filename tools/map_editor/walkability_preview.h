#pragma once

#include <QByteArray>
#include <QImage>
#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

#include <cstdint>
#include <memory>

namespace Game::Session {
class SessionContext;
}

namespace MapEditor {

class MapData;

enum class MovementClass {
  Light,
  Heavy
};

enum class WalkCell : std::uint8_t {
  Open,
  Crossing,
  Ford,
  HillEntrance,
  Forest,
  Water,
  Blocked,
  Structure,
  Prop,
};

struct SpawnFootprint {
  QPointF position;
  float clearance_radius = 0.0F;
  bool blocked = false;
  int exits = 0;
  [[nodiscard]] auto at_risk() const -> bool { return blocked || exits < 2; }
};

struct WalkabilityGrid {
  bool loaded = false;
  QString error;
  int width = 0;
  int height = 0;
  bool world_coordinates = false;
  float tile_size = 1.0F;
  QVector<WalkCell> cells;
  QVector<SpawnFootprint> spawns;

  // Keep the game's navigation, collision and terrain services together for
  // repeat queries. Never borrow or mutate the editor's ambient session.
  std::shared_ptr<Game::Session::SessionContext> session;

  [[nodiscard]] auto in_bounds(QPoint cell) const -> bool {
    return cell.x() >= 0 && cell.y() >= 0 && cell.x() < width && cell.y() < height;
  }
  [[nodiscard]] auto at(QPoint cell) const -> WalkCell {
    return cells[cell.y() * width + cell.x()];
  }
  [[nodiscard]] auto
  passable(QPoint cell, MovementClass movement = MovementClass::Light) const -> bool;
  // A warning about a one-cell lane, never an additional routing restriction.
  [[nodiscard]] auto narrow(QPoint cell, MovementClass movement) const -> bool;
  [[nodiscard]] auto cell_of(QPointF document) const -> QPoint;
  [[nodiscard]] auto centre_of(QPoint cell) const -> QPointF;
  [[nodiscard]] auto document_rect() const -> QRectF;
};

[[nodiscard]] auto build_walkability(const MapData& map) -> WalkabilityGrid;
[[nodiscard]] auto build_walkability(const QByteArray& document) -> WalkabilityGrid;

[[nodiscard]] auto
walkability_image(const WalkabilityGrid& grid,
                  MovementClass movement = MovementClass::Light) -> QImage;

struct RouteCheck {
  bool reachable = false;
  // Document coordinates, thinned to the turns. Empty for partial paths too.
  QVector<QPointF> route;
  QString explanation;
};

[[nodiscard]] auto
check_route(const WalkabilityGrid& grid,
            QPointF from,
            QPointF to,
            MovementClass movement = MovementClass::Light) -> RouteCheck;

} // namespace MapEditor
