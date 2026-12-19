#include <QApplication>
#include <QMouseEvent>
#include <QRandomGenerator>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>

#include "tools/map_editor/canvas_transform.h"
#include "tools/map_editor/map_canvas.h"
#include "tools/map_editor/move_handle.h"
#include "tools/map_editor/wall_geometry.h"

namespace {
using namespace MapEditor;

auto pick(MapCanvas& canvas, QPoint pos) -> ElementRef {
  canvas.clear_selection();
  for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
    const auto buttons =
        type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton;
    QMouseEvent event(
        type, pos, canvas.mapToGlobal(pos), Qt::LeftButton, buttons, Qt::NoModifier);
    QApplication::sendEvent(&canvas, &event);
  }
  return {canvas.selected_element_type(), canvas.selected_element_index()};
}

// Independent exhaustive reference for the fixture's point, area, lake,
// gate and road types. Respect the old traversal and almost-equal tie rule.
auto exhaustive(const MapCanvas& canvas,
                const MapData& data,
                QPoint pos) -> ElementRef {
  const auto view = canvas.view_state();
  const auto at = [&](float x, float z) {
    return QVector2D(
        CanvasTransform::grid_to_widget(x, z, data.grid(), view.zoom, view.pan, 8));
  };
  const QVector2D cursor(pos);
  const float cell = 8 * view.zoom;
  const float marker = std::round(16 * std::clamp(view.zoom, 0.35F, 2.25F)) + 4;
  ElementRef hit;
  float best = std::numeric_limits<float>::infinity();
  int priority = std::numeric_limits<int>::max();
  const auto consider = [&](int kind, int i, float distance, float reach, int rank) {
    if (canvas.layer_visible(kind) && distance <= reach &&
        (distance < best || (std::abs(distance - best) < 0.01F && rank < priority))) {
      hit = {kind, i};
      priority = rank;
      best = distance;
    }
  };
  const auto points = [&](const auto& items, int kind, int rank, auto reach) {
    for (int i = items.size() - 1; i >= 0; --i) {
      const auto& elem = items[i];
      consider(kind, i, (cursor - at(elem.x, elem.z)).length(), reach(elem), rank);
    }
  };
  const auto icon = [&](const auto&) {
    return marker;
  };
  const auto area = [&](const auto& elem) {
    return elem.radius * cell + 4;
  };
  points(data.troop_spawns(), MapCanvas::LayerTroopSpawn, 0, icon);
  points(data.undead_zones(), MapCanvas::LayerUndeadZone, 6, area);
  points(data.forests(), MapCanvas::LayerForest, 8, area);
  points(data.wildlife_areas(), MapCanvas::LayerWildlifeArea, 7, icon);
  points(data.structures(), MapCanvas::LayerStructure, 1, [&](const auto&) {
    return std::max(marker, WallGeometry::k_gate_span * 0.5F * cell);
  });
  points(data.world_props(), MapCanvas::LayerWorldProp, 2, icon);
  points(data.terrain_elements(), MapCanvas::LayerTerrain, 3, [&](const auto& lake) {
    return std::max(marker, std::round(lake.radius / data.grid().tile_size * cell) + 4);
  });
  for (int i = data.linear_elements().size() - 1; i >= 0; --i) {
    const auto& line = data.linear_elements()[i];
    const auto path = linear_polyline(line);
    float distance = std::numeric_limits<float>::infinity();
    for (int j = 1; j < path.size(); ++j) {
      const auto a = at(path[j - 1].x(), path[j - 1].y());
      const auto b = at(path[j].x(), path[j].y());
      const auto span = b - a;
      const float t = span.isNull()
                          ? 0.0F
                          : std::clamp(QVector2D::dotProduct(cursor - a, span) /
                                           span.lengthSquared(),
                                       0.0F,
                                       1.0F);
      distance = std::min(distance, (cursor - (a + t * span)).length());
    }
    const float reach =
        std::max(1.0F, line.width / data.grid().tile_size * cell * 0.5F) + 4;
    consider(MapCanvas::LayerLinear, i, distance, reach, 5);
  }
  return hit;
}

TEST(MapEditorCanvasGeometryTest, MatchesExhaustiveScanAcrossLayersViewsAndTies) {
  MapData data;
  data.set_grid({512, 512, 2});
  QRandomGenerator random(1647);
  const auto coord = [&]() {
    return static_cast<float>(random.bounded(51200)) / 100;
  };
  for (int i = 0; i < 50; ++i) {
    data.add_troop_spawn({.type = "archer", .x = coord(), .z = coord()});
    data.add_world_prop({.x = coord(), .z = coord()});
    data.add_structure({.type = "wall_gate", .x = coord(), .z = coord()});
    data.add_undead_zone({.x = coord(), .z = coord()});
    data.add_wildlife_area({.x = coord(), .z = coord()});
    data.add_forest({.x = coord(), .z = coord()});
    data.add_terrain_element(
        {.type = "lake", .x = coord(), .z = coord(), .radius = 21});
  }
  data.add_forest({.x = 124, .z = 130, .radius = 130});
  data.add_world_prop({.x = 256, .z = 256});
  data.add_troop_spawn({.type = "archer", .x = 256, .z = 256});
  data.add_troop_spawn({.type = "archer", .x = 256, .z = 256});
  data.add_linear_element(
      {.type = "road",
       .start = {-20, -20},
       .end = {550, 550},
       .waypoints =
           {{-20, -20}, {3, 32}, {128, 128}, {384, 384}, {384.1, 384.1}, {550, 550}},
       .width = 13});
  MapCanvas canvas;
  canvas.set_world_view(false);
  canvas.resize(640, 480);
  canvas.set_map_data(&data);
  canvas.show();
  canvas.set_view_state({1, {-1728, -1808}});
  EXPECT_EQ(pick(canvas, {320, 240}), (ElementRef{MapCanvas::LayerTroopSpawn, 51}));
  for (float zoom : {0.05F, 0.23F, 0.87F, 1.0F, 5.0F}) {
    canvas.set_view_state({zoom, {320.25 - 2048 * zoom, 240.75 - 2048 * zoom}});
    for (int i = 0; i < 300; ++i) {
      canvas.set_layer_visible(MapCanvas::LayerLinear, i % 3 != 0);
      canvas.set_layer_visible(MapCanvas::LayerTroopSpawn, i % 4 != 0);
      const int x = random.bounded(640);
      const QPoint pos(x, random.bounded(480));
      ASSERT_EQ(pick(canvas, pos), exhaustive(canvas, data, pos))
          << "zoom " << zoom << ", at " << x << ", " << pos.y();
    }
  }
}

TEST(MapEditorCanvasGeometryTest, OffscreenAnchorsKeepVisibleRoadsAndAreaEdges) {
  MapData data;
  data.set_grid({512, 512, 1});
  data.add_linear_element({.type = "road", .start = {0, 80}, .end = {512, 80}});
  data.add_forest({.x = 128, .z = 80, .radius = 60});
  MapCanvas canvas;
  canvas.set_world_view(false);
  canvas.resize(480, 320);
  canvas.set_map_data(&data);
  canvas.show();
  canvas.set_zoom(1.0F);
  canvas.center_on({72, 80});
  QImage image(canvas.size(), QImage::Format_ARGB32_Premultiplied);
  const auto center_color = [&]() {
    canvas.render(&image);
    return image.pixelColor(240, 160);
  };
  const auto road = center_color();
  EXPECT_EQ(pick(canvas, {240, 160}), (ElementRef{MapCanvas::LayerLinear, 0}));
  canvas.set_layer_visible(MapCanvas::LayerLinear, false);
  const auto forest = center_color();
  EXPECT_NE(road, forest);
  EXPECT_EQ(pick(canvas, {240, 160}), (ElementRef{MapCanvas::LayerForest, 0}));
  canvas.set_layer_visible(MapCanvas::LayerForest, false);
  const auto empty = center_color();
  EXPECT_NE(forest, empty);
  EXPECT_FALSE(pick(canvas, {240, 160}).is_valid());

  // A distant hill can have an authored entrance right in the viewport.
  data.add_terrain_element(
      {.type = "hill",
       .x = 400,
       .z = 400,
       .entrances = {QJsonObject{{"x", 72}, {"z", 80}, {"radius", 2}}}});
  EXPECT_NE(empty, center_color());
}

TEST(MapEditorCanvasGeometryTest, GroupDragCommitsUnpaintedMembersAndFinalDeltaOnce) {
  MapData data;
  data.set_grid({512, 512, 1});
  data.add_linear_element(
      {.type = "road",
       .start = {408, 400},
       .end = {508, 400},
       .waypoints = {{408, 400}, {430, 415}, {480, 405}, {508, 400}}});
  data.add_world_prop({.x = 64, .z = 64});
  MapCanvas canvas;
  canvas.set_world_view(false);
  canvas.resize(480, 320);
  canvas.set_map_data(&data);
  canvas.show();
  canvas.set_zoom(1.0F);
  ASSERT_EQ(canvas.select_elements(
                {{MapCanvas::LayerLinear, 0}, {MapCanvas::LayerWorldProp, 0}}, true),
            2);
  const auto handle =
      move_handle_rect(QPointF(240, 160), canvas.rect()).center().toPoint();
  const auto send = [&](QEvent::Type type, QPoint delta) {
    const auto at = handle + delta;
    QMouseEvent event(type,
                      at,
                      canvas.mapToGlobal(at),
                      type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                      type == QEvent::MouseButtonRelease ? Qt::NoButton
                                                         : Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(&canvas, &event);
  };
  send(QEvent::MouseButtonPress, {});
  send(QEvent::MouseMove, {24, 0});
  QImage image(canvas.size(), QImage::Format_ARGB32_Premultiplied);
  canvas.render(&image);
  EXPECT_EQ(data.world_props().first().x, 64);
  EXPECT_FALSE(data.can_undo());
  send(QEvent::MouseButtonRelease, {56, 8});
  EXPECT_EQ(data.world_props().first().x, 57);
  const QVector<QPointF> moved{{401, 399}, {423, 414}, {473, 404}, {501, 399}};
  const QVector<QPointF> original{{408, 400}, {430, 415}, {480, 405}, {508, 400}};
  EXPECT_EQ(data.linear_elements().first().waypoints, moved);
  EXPECT_EQ(data.linear_elements().first().start.toPointF(), moved.front());
  EXPECT_EQ(data.linear_elements().first().end.toPointF(), moved.back());
  data.undo();
  EXPECT_FALSE(data.can_undo());
  EXPECT_EQ(data.world_props().first().x, 64);
  EXPECT_EQ(data.linear_elements().first().waypoints, original);
  data.redo();
  EXPECT_EQ(data.linear_elements().first().waypoints, moved);
  EXPECT_EQ(data.world_props().first().x, 57);
}

TEST(MapEditorCanvasGeometryTest, SameCountEditsUndoAndRebindingRefreshGeometry) {
  MapData data;
  MapData other;
  const LinearElement before{.type = "road", .start = {0, 50}, .end = {100, 50}};
  const LinearElement after{.type = "road", .start = {0, 90}, .end = {100, 90}};
  data.add_linear_element(before);
  other.add_linear_element(after);
  MapCanvas canvas;
  canvas.set_world_view(false);
  canvas.set_map_data(&data);
  canvas.resize(800, 800);
  canvas.show();
  canvas.set_view_state({1, {}});
  const ElementRef line{MapCanvas::LayerLinear, 0};
  EXPECT_EQ(pick(canvas, {400, 400}), line);
  data.execute_command(std::make_unique<UpdateLinearCmd>(&data, 0, before, after));
  EXPECT_FALSE(pick(canvas, {400, 400}).is_valid());
  EXPECT_EQ(pick(canvas, {400, 80}), line);
  data.undo();
  EXPECT_EQ(pick(canvas, {400, 400}), line);
  data.redo();
  EXPECT_EQ(pick(canvas, {400, 80}), line);
  data.undo();
  canvas.set_map_data(&other);
  canvas.set_view_state({1, {}});
  EXPECT_FALSE(pick(canvas, {400, 400}).is_valid());
  EXPECT_EQ(pick(canvas, {400, 80}), line);
}

} // namespace
