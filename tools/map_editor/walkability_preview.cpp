#include "walkability_preview.h"

#include <QColor>

#include <algorithm>
#include <cmath>
#include <utility>

#include "game/map/ground_type.h"
#include "game/map/map_definition.h"
#include "game/map/map_loader.h"
#include "game/map/map_transformer.h"
#include "game/map/terrain.h"
#include "game/map/terrain_service.h"
#include "game/map/terrain_world_props.h"
#include "game/session/session_context.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/navigation_service.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/units/factory.h"
#include "map_data.h"

namespace MapEditor {

namespace {

using Game::Systems::Pathfinding;
using Game::Systems::Point;

auto passability(MovementClass movement) -> Pathfinding::Passability {
  return movement == MovementClass::Light ? Pathfinding::Passability::Light
                                          : Pathfinding::Passability::Heavy;
}

auto colour_of(WalkCell cell, MovementClass movement) -> QRgb {
  switch (cell) {
  case WalkCell::Open:
    return qRgba(90, 190, 110, 46);
  case WalkCell::Crossing:
    return qRgba(240, 210, 90, 160);
  case WalkCell::Ford:
    return qRgba(80, 235, 190, 170);
  case WalkCell::HillEntrance:
    return qRgba(120, 220, 230, 170);
  case WalkCell::Water:
    return qRgba(60, 110, 230, 130);
  case WalkCell::Forest:
    return movement == MovementClass::Light ? qRgba(80, 190, 95, 92)
                                            : qRgba(225, 70, 60, 140);
  case WalkCell::Structure:
    return qRgba(178, 100, 240, 180);
  case WalkCell::Prop:
    return qRgba(238, 92, 161, 170);
  case WalkCell::Blocked:
    return qRgba(225, 70, 60, 140);
  }
  return 0;
}

auto classify(const Pathfinding& paths,
              const Game::Map::TerrainService& terrain,
              int x,
              int z) -> WalkCell {
  if (!paths.is_walkable(x, z)) {
    if (paths.is_world_prop_cell(x, z)) {
      return WalkCell::Prop;
    }
    if (paths.is_terrain_walkable(x, z)) {
      return WalkCell::Structure;
    }
    return Game::Map::is_water_terrain(terrain.get_terrain_type(x, z))
               ? WalkCell::Water
               : WalkCell::Blocked;
  }
  if (paths.is_forest(x, z)) {
    return WalkCell::Forest;
  }
  const auto* heights = terrain.get_height_map();
  if (heights->isBridgeCell(x, z) || heights->isBridgeCenterline(x, z)) {
    return WalkCell::Crossing;
  }
  if (heights->is_ford_cell(x, z)) {
    return WalkCell::Ford;
  }
  return terrain.is_hill_entrance(x, z) ? WalkCell::HillEntrance : WalkCell::Open;
}

auto blocked_reason(const WalkabilityGrid& grid, QPoint cell) -> QString {
  if (!grid.in_bounds(cell)) {
    return QStringLiteral("outside the map");
  }
  switch (grid.at(cell)) {
  case WalkCell::Water:
    return QStringLiteral("in water with no bridge or ford");
  case WalkCell::Prop:
    return QStringLiteral("inside a solid prop");
  case WalkCell::Structure:
    return QStringLiteral("blocked by a structure or closed gate");
  case WalkCell::Forest:
    return QStringLiteral("in a forest that heavy troops cannot enter");
  default:
    return QStringLiteral("on blocked terrain, such as a cliff or steep hillside");
  }
}

auto inspect_spawn(const WalkabilityGrid& grid,
                   const Game::Map::UnitSpawn& spawn) -> SpawnFootprint {
  const auto movement = Game::Units::can_enter_forest(spawn.type)
                            ? MovementClass::Light
                            : MovementClass::Heavy;
  SpawnFootprint result{.position = QPointF(spawn.x, spawn.z),
                        .clearance_radius =
                            Game::Map::spawn_clearance_radius(spawn.type)};
  const QPoint cell = grid.cell_of(result.position);
  const auto& paths = *grid.session->navigation().pathfinder();
  // Check the authored point before runtime relocation. A fractional position
  // can overlap a neighbour even when the centre of its cell is clear.
  const float x =
      grid.world_coordinates ? spawn.x : spawn.x + paths.get_grid_offset_x();
  const float z =
      grid.world_coordinates ? spawn.z : spawn.z + paths.get_grid_offset_z();
  const QVector3D start(x, 0.0F, z);
  result.blocked = !paths.is_world_position_walkable(
      start, passability(movement), Game::Systems::k_person_body_radius);
  if (!result.blocked) {
    for (QPoint step : {QPoint(1, 0), QPoint(-1, 0), QPoint(0, 1), QPoint(0, -1)}) {
      const auto next = cell + step;
      if (grid.in_bounds(next) &&
          paths.is_world_segment_walkable(start,
                                          paths.grid_to_world({next.x(), next.y()}),
                                          passability(movement),
                                          Game::Systems::k_person_body_radius)) {
        ++result.exits;
      }
    }
  }
  return result;
}

} // namespace

auto WalkabilityGrid::passable(QPoint cell, MovementClass movement) const -> bool {
  return in_bounds(cell) && session &&
         session->navigation().pathfinder()->is_walkable(
             cell.x(), cell.y(), passability(movement));
}

auto WalkabilityGrid::narrow(QPoint cell, MovementClass movement) const -> bool {
  if (!passable(cell, movement)) {
    return false;
  }
  const bool left = passable(cell - QPoint(1, 0), movement);
  const bool right = passable(cell + QPoint(1, 0), movement);
  const bool up = passable(cell - QPoint(0, 1), movement);
  const bool down = passable(cell + QPoint(0, 1), movement);
  return (left && right && !up && !down) || (up && down && !left && !right);
}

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
  return build_walkability(map.to_canonical_json_bytes());
}

auto build_walkability(const QByteArray& document) -> WalkabilityGrid {
  WalkabilityGrid grid;
  Game::Map::MapDefinition definition;
  if (!Game::Map::MapLoader::load_from_json_bytes(document, definition, &grid.error)) {
    return grid;
  }
  grid.width = definition.grid.width;
  grid.height = definition.grid.height;
  grid.tile_size = definition.grid.tile_size;
  grid.world_coordinates = definition.coordSystem == Game::Map::CoordSystem::World;
  // NavigationService uses one world unit per cell, even on maps that
  // scale the terrain. A route there would be drawn at the wrong position.
  if (grid.tile_size != 1.0F) {
    grid.error = QStringLiteral("Path inspection requires a tile size of 1.");
    return grid;
  }
  if (static_cast<qint64>(grid.width) * grid.height > 4096LL * 4096LL) {
    grid.error = QStringLiteral("This map exceeds the path preview's 16M cell limit.");
    return grid;
  }
  grid.session = std::make_shared<Game::Session::SessionContext>();
  auto& session = *grid.session;
  const Game::Session::ScopedThreadSession active(session);
  auto& terrain = session.terrain();
  terrain.initialize(definition);
  session.navigation().initialize(grid.width, grid.height);

  // Terrain needs the spawns when scattering props. The collision pass only
  // needs structures, including the game's wall segmentation and gate lanes.
  const auto spawns = std::exchange(definition.spawns, {});
  if (!definition.structures.empty()) {
    auto units = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*units);
    session.set_units(std::move(units));
    Game::Map::MapTransformer::apply_to_world(definition, session.world());
    Game::Systems::GateService::refresh_blockers(session.world());
  }
  auto& paths = *session.navigation().pathfinder();
  paths.mark_navigation_grid_dirty();
  paths.update_navigation_grid();
  grid.cells.resize(static_cast<qsizetype>(grid.width) * grid.height);
  for (int z = 0; z < grid.height; ++z) {
    for (int x = 0; x < grid.width; ++x) {
      grid.cells[z * grid.width + x] = classify(paths, terrain, x, z);
    }
  }
  for (const auto& spawn : spawns) {
    if (!spawn.on_wall) {
      grid.spawns.append(inspect_spawn(grid, spawn));
    }
  }
  grid.loaded = true;
  return grid;
}

auto walkability_image(const WalkabilityGrid& grid, MovementClass movement) -> QImage {
  if (!grid.loaded) {
    return {};
  }
  QImage image(grid.width, grid.height, QImage::Format_ARGB32);
  if (image.isNull()) {
    return {};
  }
  for (int z = 0; z < grid.height; ++z) {
    auto* row = reinterpret_cast<QRgb*>(image.scanLine(z));
    for (int x = 0; x < grid.width; ++x) {
      const auto cell = grid.at({x, z});
      row[x] = grid.narrow({x, z}, movement) ? qRgba(250, 145, 35, 205)
                                             : colour_of(cell, movement);
    }
  }
  return image;
}

auto check_route(const WalkabilityGrid& grid,
                 QPointF from,
                 QPointF to,
                 MovementClass movement) -> RouteCheck {
  RouteCheck check;
  if (!grid.loaded) {
    check.explanation = grid.error;
    return check;
  }
  const QPoint source = grid.cell_of(from);
  const QPoint target = grid.cell_of(to);
  if (!grid.passable(source, movement) || !grid.passable(target, movement)) {
    const bool start = !grid.passable(source, movement);
    check.explanation = (start ? QStringLiteral("No path. The start is %1.")
                               : QStringLiteral("No path. The destination is %1."))
                            .arg(blocked_reason(grid, start ? source : target));
    return check;
  }

  const Game::Session::ScopedThreadSession active(*grid.session);
  auto& paths = *grid.session->navigation().pathfinder();
  const Point begin{source.x(), source.y()};
  const Point end{target.x(), target.y()};
  const auto cells = paths.find_path(
      begin, end, passability(movement), Game::Systems::k_person_body_radius);
  // A game order can settle for the closest point on the near bank. A map
  // author needs to know whether the requested destination itself was reached.
  if (cells.empty() || cells.front() != begin || cells.back() != end) {
    check.explanation = QStringLiteral(
        "No path. The runtime route stops short of the destination. Check crossings, "
        "slopes, forests and closed gates.");
    return check;
  }
  Point previous{};
  int narrow = 0;
  for (std::size_t i = 0; i < cells.size(); ++i) {
    const auto cell = cells[i];
    const QPoint at(cell.x, cell.y);
    if (grid.narrow(at, movement)) {
      ++narrow;
    }
    const Point step{cell.x - previous.x, cell.y - previous.y};
    if (i == 0 || i + 1 == cells.size() ||
        step != Point{cells[i + 1].x - cell.x, cells[i + 1].y - cell.y}) {
      check.route.append(grid.centre_of(at));
    }
    previous = cell;
  }
  check.reachable = true;
  check.explanation = QStringLiteral("Reachable over %1 cells.").arg(cells.size());
  if (narrow > 0) {
    check.explanation +=
        QStringLiteral(" %1 cells are only one lane wide.").arg(narrow);
  }
  return check;
}

} // namespace MapEditor
