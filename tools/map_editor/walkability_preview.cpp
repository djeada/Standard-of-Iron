#include "walkability_preview.h"

#include <QColor>

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>

#include "game/map/ground_type.h"
#include "game/map/map_definition.h"
#include "game/map/map_loader.h"
#include "game/map/terrain_service.h"
#include "map_data.h"

namespace MapEditor {

namespace {

constexpr std::array<QPoint, 8> k_steps = {QPoint(1, 0),
                                           QPoint(-1, 0),
                                           QPoint(0, 1),
                                           QPoint(0, -1),
                                           QPoint(1, 1),
                                           QPoint(1, -1),
                                           QPoint(-1, 1),
                                           QPoint(-1, -1)};

auto colour_of(WalkCell cell) -> QRgb {
  switch (cell) {
  case WalkCell::Open:
    return qRgba(90, 190, 110, 46);
  case WalkCell::Crossing:
    return qRgba(240, 210, 90, 150);
  case WalkCell::HillEntrance:
    return qRgba(120, 220, 230, 170);
  case WalkCell::Water:
    return qRgba(60, 110, 230, 120);
  case WalkCell::Blocked:
    break;
  }
  return qRgba(225, 70, 60, 140);
}

auto step_allowed(const WalkabilityGrid& grid, QPoint from, QPoint step) -> bool {
  const QPoint to = from + step;
  if (!grid.passable(to)) {
    return false;
  }
  if (step.x() != 0 && step.y() != 0) {
    // No squeezing diagonally between two blocked cells.
    return grid.passable(from + QPoint(step.x(), 0)) ||
           grid.passable(from + QPoint(0, step.y()));
  }
  return true;
}

auto nearest_passable(const WalkabilityGrid& grid, QPoint cell) -> QPoint {
  if (grid.passable(cell)) {
    return cell;
  }
  for (int radius = 1; radius <= 3; ++radius) {
    for (int dz = -radius; dz <= radius; ++dz) {
      for (int dx = -radius; dx <= radius; ++dx) {
        const QPoint candidate = cell + QPoint(dx, dz);
        if (grid.passable(candidate)) {
          return candidate;
        }
      }
    }
  }
  return {-1, -1};
}

} // namespace

auto WalkabilityGrid::cell_of(QPointF document) const -> QPoint {
  if (world_coordinates) {
    const double tile = std::max(0.0001F, tile_size);
    return {static_cast<int>(std::lround(document.x() / tile + (width - 1) * 0.5)),
            static_cast<int>(std::lround(document.y() / tile + (height - 1) * 0.5))};
  }
  return {static_cast<int>(std::lround(document.x())),
          static_cast<int>(std::lround(document.y()))};
}

auto WalkabilityGrid::centre_of(QPoint cell) const -> QPointF {
  if (world_coordinates) {
    return {(cell.x() - (width - 1) * 0.5) * tile_size,
            (cell.y() - (height - 1) * 0.5) * tile_size};
  }
  return {static_cast<double>(cell.x()), static_cast<double>(cell.y())};
}

auto WalkabilityGrid::document_rect() const -> QRectF {
  const QPointF first = centre_of({0, 0});
  const double cell = world_coordinates ? tile_size : 1.0;
  return {first.x() - cell * 0.5, first.y() - cell * 0.5, width * cell, height * cell};
}

auto build_walkability(const MapData& map) -> WalkabilityGrid {
  WalkabilityGrid grid;
  Game::Map::MapDefinition definition;
  if (!Game::Map::MapLoader::load_from_json_bytes(
          map.to_json_bytes(), definition, &grid.error)) {
    return grid;
  }
  Game::Map::TerrainService terrain;
  terrain.initialize(definition);
  grid.loaded = true;
  grid.width = definition.grid.width;
  grid.height = definition.grid.height;
  grid.tile_size = definition.grid.tile_size;
  grid.world_coordinates = map.uses_world_coordinates();
  grid.cells.resize(static_cast<qsizetype>(grid.width) * grid.height);
  for (int z = 0; z < grid.height; ++z) {
    for (int x = 0; x < grid.width; ++x) {
      const auto type = terrain.get_terrain_type(x, z);
      const bool water = Game::Map::is_water_terrain(type);
      WalkCell cell = WalkCell::Open;
      if (terrain.is_walkable(x, z)) {
        if (terrain.is_hill_entrance(x, z)) {
          cell = WalkCell::HillEntrance;
        } else if (water) {
          cell = WalkCell::Crossing;
        }
      } else {
        cell = water ? WalkCell::Water : WalkCell::Blocked;
      }
      grid.cells[z * grid.width + x] = cell;
    }
  }
  return grid;
}

auto walkability_image(const WalkabilityGrid& grid) -> QImage {
  QImage image(grid.width, grid.height, QImage::Format_ARGB32);
  for (int z = 0; z < grid.height; ++z) {
    auto* row = reinterpret_cast<QRgb*>(image.scanLine(z));
    for (int x = 0; x < grid.width; ++x) {
      row[x] = colour_of(grid.cells[z * grid.width + x]);
    }
  }
  return image;
}

auto check_route(const WalkabilityGrid& grid, QPointF from, QPointF to) -> RouteCheck {
  RouteCheck check;
  if (!grid.loaded) {
    check.explanation =
        QStringLiteral("The game would refuse this map: %1").arg(grid.error);
    return check;
  }
  const QPoint source = nearest_passable(grid, grid.cell_of(from));
  const QPoint target_cell = grid.cell_of(to);
  const QPoint target = nearest_passable(grid, target_cell);
  if (!grid.in_bounds(source)) {
    check.explanation =
        QStringLiteral("The start is on water or blocked ground with no "
                       "open ground beside it.");
    return check;
  }
  if (!grid.in_bounds(target)) {
    check.explanation =
        grid.in_bounds(target_cell) && grid.at(target_cell) == WalkCell::Water
            ? QStringLiteral("The destination is in water with no bridge or ford.")
            : QStringLiteral(
                  "The destination is on blocked ground (a cliff, a mountain "
                  "or a hill's steep side).");
    return check;
  }

  QVector<int> came_from(grid.cells.size(), -1);
  const auto index = [&grid](QPoint cell) {
    return cell.y() * grid.width + cell.x();
  };
  std::deque<QPoint> frontier{source};
  came_from[index(source)] = index(source);
  while (!frontier.empty()) {
    const QPoint cell = frontier.front();
    frontier.pop_front();
    ++check.reachable_cells;
    for (const QPoint step : k_steps) {
      const QPoint next = cell + step;
      if (step_allowed(grid, cell, step) && came_from[index(next)] < 0) {
        came_from[index(next)] = index(cell);
        frontier.push_back(next);
      }
    }
  }
  if (came_from[index(target)] < 0) {
    check.explanation =
        QStringLiteral(
            "No path: the start's open ground (%1 cells) does not reach the "
            "destination. Water without a bridge or ford, cliffs or a hill's "
            "steep side cut them apart.")
            .arg(check.reachable_cells);
    return check;
  }

  QVector<QPoint> cells;
  for (int at = index(target);; at = came_from[at]) {
    cells.prepend({at % grid.width, at / grid.width});
    if (at == index(source)) {
      break;
    }
  }
  // Keep the turns only.
  for (qsizetype i = 0; i < cells.size(); ++i) {
    const bool turn = i == 0 || i + 1 == cells.size() ||
                      cells[i] - cells[i - 1] != cells[i + 1] - cells[i];
    if (turn) {
      check.route.append(grid.centre_of(cells[i]));
    }
  }
  check.reachable = true;
  check.explanation =
      QStringLiteral("Reachable over open ground, %1 cells. Buildings, props placed at "
                     "runtime, formation width and traffic are not part of this check.")
          .arg(cells.size());
  return check;
}

} // namespace MapEditor
