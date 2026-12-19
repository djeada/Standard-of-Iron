#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QThread>

#include <gtest/gtest.h>
#include <memory>

#include "editor_window.h"
#include "game/map/terrain_world_props.h"
#include "game/session/session_context.h"
#include "game/systems/navigation/navigation_service.h"
#include "game/systems/navigation/pathfinding.h"
#include "map_data.h"
#include "walkability_preview.h"

namespace {

using namespace MapEditor;

auto line(QPointF a, QPointF b, const QString& type, float width) -> LinearElement {
  LinearElement element;
  element.type = type;
  element.start = QVector2D(static_cast<float>(a.x()), static_cast<float>(a.y()));
  element.end = QVector2D(static_cast<float>(b.x()), static_cast<float>(b.y()));
  element.waypoints = {a, b};
  element.width = width;
  return element;
}

// A field cut north to south by a river.
// The river runs past both edges so no edge cell is left dry.
auto river_map(float width = 6.0F) -> std::unique_ptr<MapData> {
  auto map = std::make_unique<MapData>();
  map->set_name(QStringLiteral("walk"));
  // Keep the crossing fixtures independent of the procedural scatter seed.
  map->set_biome({{"procedural_boulders_enabled", false},
                  {"procedural_iron_ore_enabled", false},
                  {"procedural_trees_enabled", false}});
  map->set_grid({.width = 101, .height = 101, .tile_size = 1.0F});
  map->add_linear_element(line({50, -10}, {50, 110}, QStringLiteral("river"), width));
  return map;
}

void expect_runtime_route(const WalkabilityGrid& grid,
                          QPoint from,
                          QPoint to,
                          MovementClass movement = MovementClass::Light) {
  ASSERT_TRUE(grid.loaded) << grid.error.toStdString();
  const auto route =
      check_route(grid, grid.centre_of(from), grid.centre_of(to), movement);
  const Game::Session::ScopedThreadSession active(*grid.session);
  auto& paths = *grid.session->navigation().pathfinder();
  using Game::Systems::Pathfinding;
  using Game::Systems::Point;
  const auto passability = movement == MovementClass::Light
                               ? Pathfinding::Passability::Light
                               : Pathfinding::Passability::Heavy;
  const Point start(from.x(), from.y());
  const Point end(to.x(), to.y());
  const auto actual =
      paths.find_path(start, end, passability, Game::Systems::k_person_body_radius);
  const bool reached =
      !actual.empty() && actual.front() == start && actual.back() == end;
  ASSERT_EQ(route.reachable, reached) << route.explanation.toStdString();
  if (!reached) {
    EXPECT_TRUE(route.route.isEmpty());
    return;
  }
  // Expand the displayed straight legs. Every runtime turn must survive.
  std::size_t next = 0;
  QPoint previous = from;
  for (const auto& turn : route.route) {
    const auto at = grid.cell_of(turn);
    const auto delta = at - previous;
    const auto length = std::max(std::abs(delta.x()), std::abs(delta.y()));
    const auto step = length == 0 ? QPoint{} : delta / length;
    for (int i = next == 0 ? 0 : 1; i <= length; ++i) {
      ASSERT_LT(next, actual.size());
      EXPECT_EQ(previous + step * i, QPoint(actual[next].x, actual[next].y));
      ++next;
    }
    previous = at;
  }
  EXPECT_EQ(next, actual.size());
}

} // namespace

TEST(Walkability, TheGameSeesTheRiverAsWater) {
  const auto map = river_map();
  const WalkabilityGrid grid = build_walkability(*map);
  ASSERT_TRUE(grid.loaded) << grid.error.toStdString();
  EXPECT_EQ(grid.width, 101);
  EXPECT_EQ(grid.at({50, 50}), WalkCell::Water);
  EXPECT_EQ(grid.at({20, 50}), WalkCell::Open);
  EXPECT_EQ(grid.cell_of(grid.centre_of({33, 44})), QPoint(33, 44));
}

TEST(Walkability, ARiverWithNoCrossingCutsTheFieldInTwo) {
  const auto map = river_map();
  const WalkabilityGrid grid = build_walkability(*map);
  expect_runtime_route(grid, {20, 50}, {80, 50});
  const RouteCheck across = check_route(grid, {20, 50}, {80, 50});
  EXPECT_FALSE(across.reachable);
  EXPECT_TRUE(across.route.isEmpty());
  EXPECT_TRUE(across.explanation.startsWith(QStringLiteral("No path")))
      << across.explanation.toStdString();

  const RouteCheck same_bank = check_route(grid, {20, 20}, {20, 80});
  EXPECT_TRUE(same_bank.reachable) << same_bank.explanation.toStdString();
  ASSERT_GE(same_bank.route.size(), 2);
  EXPECT_EQ(same_bank.route.first(), QPointF(20, 20));
  EXPECT_EQ(same_bank.route.last(), QPointF(20, 80));
}

TEST(Walkability, ABridgeJoinsTheBanks) {
  const auto map = river_map();
  map->add_linear_element(line({42, 50}, {58, 50}, QStringLiteral("bridge"), 5.0F));
  const WalkabilityGrid grid = build_walkability(*map);
  EXPECT_EQ(grid.at({50, 50}), WalkCell::Crossing);
  expect_runtime_route(grid, {20, 50}, {80, 50});
  const RouteCheck across = check_route(grid, {20, 50}, {80, 50});
  EXPECT_TRUE(across.reachable) << across.explanation.toStdString();
  for (const QPointF& turn : across.route) {
    EXPECT_TRUE(grid.passable(grid.cell_of(turn)));
  }
}

TEST(Walkability, ATargetInTheRiverSaysSo) {
  const auto map = river_map(20.0F);
  const WalkabilityGrid grid = build_walkability(*map);
  ASSERT_EQ(grid.at({50, 50}), WalkCell::Water);
  const RouteCheck into = check_route(grid, {20, 50}, {50, 50});
  EXPECT_FALSE(into.reachable);
  EXPECT_TRUE(into.explanation.contains(QStringLiteral("water")))
      << into.explanation.toStdString();
}

TEST(Walkability, FordPaintsSeparatelyFromDeepWaterAndRoutesAcross) {
  const auto map = river_map();
  map->add_linear_element(line({42, 50}, {58, 50}, QStringLiteral("ford"), 12.0F));
  const auto grid = build_walkability(*map);
  ASSERT_TRUE(grid.loaded) << grid.error.toStdString();
  EXPECT_EQ(grid.at({50, 50}), WalkCell::Ford);
  EXPECT_EQ(grid.at({50, 20}), WalkCell::Water);
  EXPECT_TRUE(check_route(grid, {20, 50}, {80, 50}).reachable);
  expect_runtime_route(grid, {20, 50}, {80, 50});
}

TEST(Walkability, ForestPassageDistinguishesTheGamesTwoMovementClasses) {
  MapData map;
  map.set_grid({.width = 65, .height = 17});
  map.add_forest({.x = 32, .z = 8, .radius = 15});
  const auto grid = build_walkability(map);
  ASSERT_TRUE(grid.loaded) << grid.error.toStdString();
  EXPECT_EQ(grid.at({32, 8}), WalkCell::Forest);
  EXPECT_TRUE(check_route(grid, {4, 8}, {60, 8}, MovementClass::Light).reachable);
  EXPECT_FALSE(check_route(grid, {4, 8}, {60, 8}, MovementClass::Heavy).reachable);
  expect_runtime_route(grid, {4, 8}, {60, 8}, MovementClass::Light);
  expect_runtime_route(grid, {4, 8}, {60, 8}, MovementClass::Heavy);
  EXPECT_NE(walkability_image(grid, MovementClass::Light).pixel(32, 8),
            walkability_image(grid, MovementClass::Heavy).pixel(32, 8));
}

TEST(Walkability, ASteepHillCanBeClimbedThroughItsAuthoredEntrance) {
  MapData map;
  map.set_grid({.width = 41, .height = 41});
  map.add_terrain_element({.type = "hill",
                           .x = 20,
                           .z = 20,
                           .width = 20,
                           .depth = 20,
                           .height = 5,
                           .entrances = {QJsonObject{{"x", 10}, {"z", 20}}}});
  const auto grid = build_walkability(map);
  ASSERT_TRUE(grid.loaded) << grid.error.toStdString();
  EXPECT_EQ(grid.at({27, 20}), WalkCell::Blocked);
  EXPECT_EQ(grid.at({10, 20}), WalkCell::HillEntrance);
  EXPECT_FALSE(check_route(grid, {33, 20}, {27, 20}).reachable);
  EXPECT_TRUE(check_route(grid, {33, 20}, {20, 20}).reachable);
  expect_runtime_route(grid, {33, 20}, {20, 20});
}

TEST(Walkability, WallsClosedGatesAndPropsUseAnIsolatedRuntime) {
  using Game::Session::SessionContext;
  auto* previous = SessionContext::active_or_null();
  MapData map;
  map.set_grid({.width = 41, .height = 25});
  map.add_linear_element(line({20, 0}, {20, 24}, QStringLiteral("wall"), 2));
  map.add_structure({.type = "wall_gate", .x = 32, .z = 12});
  map.add_world_prop({.type = "boulder", .x = 6, .z = 12});
  const auto grid = build_walkability(map);
  ASSERT_TRUE(grid.loaded) << grid.error.toStdString();
  EXPECT_NE(grid.session.get(), previous);
  EXPECT_EQ(grid.at({20, 12}), WalkCell::Structure);
  EXPECT_EQ(grid.at({32, 12}), WalkCell::Structure);
  EXPECT_EQ(grid.at({6, 12}), WalkCell::Prop);
  EXPECT_FALSE(check_route(grid, {12, 12}, {26, 12}).reachable);
  expect_runtime_route(grid, {12, 12}, {26, 12});
  EXPECT_EQ(SessionContext::active_or_null(), previous);
}

TEST(Walkability, BlockedSpawnDoesNotSnapToAnUnrelatedCell) {
  MapData map;
  map.set_grid({.width = 31, .height = 31});
  map.add_terrain_element({.type = "mountain", .x = 15, .z = 15, .radius = 5});
  map.add_troop_spawn({.type = "archer", .x = 15, .z = 15, .player_id = 1});
  map.add_troop_spawn({.type = "builder", .x = 4, .z = 4, .player_id = 1});
  const auto grid = build_walkability(map);
  ASSERT_TRUE(grid.loaded) << grid.error.toStdString();
  EXPECT_EQ(grid.at({15, 15}), WalkCell::Blocked);
  ASSERT_EQ(grid.spawns.size(), 2);
  EXPECT_TRUE(grid.spawns[0].blocked);
  EXPECT_TRUE(grid.spawns[0].at_risk());
  EXPECT_FALSE(grid.spawns[1].at_risk());
  EXPECT_FLOAT_EQ(grid.spawns[1].clearance_radius,
                  Game::Map::spawn_clearance_radius(Game::Units::SpawnType::Builder));
  EXPECT_FALSE(check_route(grid, {15, 15}, {4, 4}).reachable);
  EXPECT_FALSE(check_route(grid, {-1, 0}, {4, 4}).reachable);
}

TEST(Walkability, NarrowLanesAreWarningsAndCornersCannotBeCut) {
  MapData map;
  map.set_grid({.width = 21, .height = 21});
  const auto grid = build_walkability(map);
  ASSERT_TRUE(grid.loaded);
  auto& paths = *grid.session->navigation().pathfinder();
  paths.set_obstacle(10, 9, true);
  paths.set_obstacle(10, 11, true);
  EXPECT_TRUE(grid.narrow({10, 10}, MovementClass::Light));
  EXPECT_TRUE(check_route(grid, {9, 10}, {11, 10}).reachable);
  expect_runtime_route(grid, {9, 10}, {11, 10});
  const auto around = check_route(grid, {10, 10}, {11, 11});
  EXPECT_TRUE(around.reachable);
  EXPECT_GE(around.route.size(), 3);
  expect_runtime_route(grid, {10, 10}, {11, 11});
}

TEST(Walkability, UnsupportedCoordinatesAndBadDataYieldNoOverlay) {
  for (const auto& document :
       {QByteArray("{"),
        QByteArray(R"({"grid":{"width":21,"height":21,"tile_size":2}})")}) {
    const auto grid = build_walkability(document);
    EXPECT_FALSE(grid.loaded);
    EXPECT_FALSE(grid.error.isEmpty());
    EXPECT_TRUE(walkability_image(grid).isNull());
    EXPECT_FALSE(check_route(grid, {0, 0}, {1, 1}).reachable);
  }
  const auto world = build_walkability(
      QByteArray(R"({"coord_system":"world","grid":{"width":21,"height":21}})"));
  ASSERT_TRUE(world.loaded);
  EXPECT_EQ(world.cell_of({0, 0}), QPoint(10, 10));
  expect_runtime_route(world, {2, 2}, {18, 18});
}

TEST(Walkability, ClicksPreviewWithoutEditingAndAnEditClearsTheRoute) {
  EditorWindow window;
  auto* canvas = window.findChild<MapCanvas*>("battlefieldCanvas");
  auto* map = window.findChild<MapData*>();
  auto* inspect = window.findChild<QAction*>("inspectPath");
  auto* movement = window.findChild<QComboBox*>("pathMovement");
  auto* status = window.findChild<QLabel*>("pathStatus");
  ASSERT_NE(canvas, nullptr);
  ASSERT_NE(map, nullptr);
  ASSERT_NE(inspect, nullptr);
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(status, nullptr);
  canvas->set_world_view(false);
  map->set_grid({.width = 65, .height = 17});
  map->add_forest({.x = 32, .z = 8, .radius = 15});
  const auto original = map->to_json_bytes();
  const auto wait_for_status = [status](const QString& prefix) {
    QElapsedTimer timer;
    timer.start();
    while (!status->text().startsWith(prefix) && timer.elapsed() < 10000) {
      QApplication::processEvents();
      QThread::msleep(5);
    }
    return status->text().startsWith(prefix);
  };
  inspect->trigger();
  ASSERT_TRUE(wait_for_status("Click the start")) << status->text().toStdString();

  canvas->resize(640, 320);
  canvas->set_zoom(1.0F);
  canvas->center_on({32, 8});
  for (const QPoint click : {QPoint(544, 160), QPoint(96, 160)}) {
    for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
      QMouseEvent event(type,
                        click,
                        canvas->mapToGlobal(click),
                        Qt::LeftButton,
                        type == QEvent::MouseButtonPress ? Qt::LeftButton
                                                         : Qt::NoButton,
                        Qt::NoModifier);
      QApplication::sendEvent(canvas, &event);
    }
  }
  EXPECT_TRUE(wait_for_status("Reachable")) << status->text().toStdString();
  movement->setCurrentIndex(1);
  EXPECT_TRUE(wait_for_status("No path")) << status->text().toStdString();
  EXPECT_EQ(map->to_json_bytes(), original);
  EXPECT_FALSE(map->can_undo());
  movement->setCurrentIndex(0);
  map->remove_forest(0);
  EXPECT_TRUE(status->text().startsWith("Map changed"));
  EXPECT_TRUE(wait_for_status("Click the start")) << status->text().toStdString();
  QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
  QApplication::sendEvent(canvas, &escape);
  EXPECT_FALSE(inspect->isChecked());
}
