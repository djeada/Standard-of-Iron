#include <gtest/gtest.h>

#include <memory>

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
  map->set_grid({.width = 101, .height = 101, .tile_size = 1.0F});
  map->add_linear_element(line({50, -10}, {50, 110}, QStringLiteral("river"), width));
  return map;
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
