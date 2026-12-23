#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <set>
#include <utility>
#include <vector>

#include "render/geom/grid_mesh.h"
#include "render/geom/grid_surface.h"
#include "render/geom/mesh.h"
#include "render/geom/view_volume.h"
#include "render/geom/visible_pieces.h"

namespace {

using Render::GL::GridSurface;
using Render::GL::Mesh;
using Render::GL::MeshPiece;
using Render::GL::SurfaceValues;
using Render::GL::Vertex;
using Render::GL::ViewVolume;
using Render::GL::VisiblePieces;
using Corner = GridSurface::Corner;
using Triangle = GridSurface::Triangle;

// Heights on a grid of corners one metre apart.
struct Ground {
  int columns{0};
  int rows{0};
  std::vector<float> heights;

  [[nodiscard]] auto at(const Corner& corner) const -> float {
    return heights[static_cast<std::size_t>(corner.row * columns + corner.column)];
  }
};

auto bumpy_ground(int columns, int rows) -> Ground {
  Ground ground{.columns = columns, .rows = rows, .heights = {}};
  for (int row = 0; row < rows; ++row) {
    for (int column = 0; column < columns; ++column) {
      const auto x = static_cast<float>(column);
      const auto z = static_cast<float>(row);
      const float hill = std::max(0.0F, 5.0F - std::hypot(x - 20.0F, z - 14.0F) * 0.5F);
      const float cliff = column > 40 ? 3.0F : 0.0F;
      ground.heights.push_back(hill + cliff + 0.03F * std::sin(x * 1.7F + z * 0.9F));
    }
  }
  return ground;
}

void reduce(GridSurface& surface, const Ground& ground, float allowed) {
  SurfaceValues limits;
  limits.fill(allowed);
  surface.find_corners([&](const Triangle& triangle) {
    return Render::GL::strays_from_grid(
        triangle,
        1,
        [](const Corner& corner) {
          return std::array<float, 2>{static_cast<float>(corner.column),
                                      static_cast<float>(corner.row)};
        },
        [&](const Corner& corner) {
          SurfaceValues values{};
          values[0] = ground.at(corner);
          return values;
        },
        limits);
  });
}

auto triangles_of(const GridSurface& surface) -> std::vector<Triangle> {
  std::vector<Triangle> triangles;
  for (int down = 0; down < surface.pieces_down(); ++down) {
    for (int across = 0; across < surface.pieces_across(); ++across) {
      surface.triangles(across, down, [&](const Triangle& triangle) {
        triangles.push_back(triangle);
      });
    }
  }
  return triangles;
}

// Twice the area seen from above, positive for a triangle that faces up.
auto doubled_area(const Triangle& t) -> int {
  return (t[1].row - t[0].row) * (t[2].column - t[0].column) -
         (t[1].column - t[0].column) * (t[2].row - t[0].row);
}

auto total_area(const std::vector<Triangle>& triangles) -> int {
  int doubled = 0;
  for (const Triangle& triangle : triangles) {
    EXPECT_GT(doubled_area(triangle), 0) << "a triangle faces down";
    doubled += doubled_area(triangle);
  }
  return doubled / 2;
}

// The sides that belong to one triangle only, which is where a surface ends. A gap
// between two triangles would show up as such a side as well.
auto open_sides(const std::vector<Triangle>& triangles)
    -> std::vector<std::pair<Corner, Corner>> {
  using Key = std::array<int, 4>;
  std::map<Key, int> sides;
  for (const Triangle& t : triangles) {
    for (std::size_t i = 0; i < 3U; ++i) {
      const Corner& a = t[i];
      const Corner& b = t[(i + 1U) % 3U];
      ++sides[{a.column, a.row, b.column, b.row}];
    }
  }
  std::vector<std::pair<Corner, Corner>> open;
  for (const auto& [side, count] : sides) {
    EXPECT_EQ(count, 1) << "two triangles lie on top of each other";
    if (sides.count({side[2], side[3], side[0], side[1]}) == 0U) {
      open.push_back({{side[0], side[1]}, {side[2], side[3]}});
    }
  }
  return open;
}

TEST(GridSurface, LevelGroundTakesTwoTrianglesForEachPiece) {
  const Ground level{
      .columns = 65, .rows = 33, .heights = std::vector<float>(65U * 33U)};
  GridSurface surface(level.columns, level.rows, 32);
  reduce(surface, level, 0.01F);
  EXPECT_EQ(triangles_of(surface).size(), 4U);
}

TEST(GridSurface, NoCornerIsFurtherOffThanAllowedAndNoGapOpens) {
  // Neither side is a whole number of pieces.
  const Ground ground = bumpy_ground(50, 37);
  GridSurface surface(ground.columns, ground.rows, 32);
  constexpr float k_allowed = 0.05F;
  reduce(surface, ground, k_allowed);
  const auto triangles = triangles_of(surface);
  EXPECT_LT(triangles.size(), 2U * 49U * 36U * 3U / 4U) << "hardly anything was saved";
  EXPECT_EQ(total_area(triangles), 49 * 36);

  for (const auto& [from, to] : open_sides(triangles)) {
    const bool on_border =
        (from.column == to.column &&
         (from.column == 0 || from.column == ground.columns - 1)) ||
        (from.row == to.row && (from.row == 0 || from.row == ground.rows - 1));
    EXPECT_TRUE(on_border) << "a gap at " << from.column << ", " << from.row;
  }

  for (const Triangle& t : triangles) {
    const auto [top, bottom] = std::minmax({t[0].row, t[1].row, t[2].row});
    for (int row = top; row <= bottom; ++row) {
      const auto [first, last] = GridSurface::columns_in(t, row);
      for (int column = first; column <= last; ++column) {
        const Corner corner{column, row};
        const auto area = static_cast<float>(doubled_area(t));
        const auto share = [&](const Corner& a, const Corner& b) {
          return static_cast<float>(doubled_area({a, b, corner})) / area;
        };
        const float drawn = share(t[1], t[2]) * ground.at(t[0]) +
                            share(t[2], t[0]) * ground.at(t[1]) +
                            share(t[0], t[1]) * ground.at(t[2]);
        ASSERT_NEAR(drawn, ground.at(corner), k_allowed + 1.0e-4F)
            << "at " << column << ", " << row;
      }
    }
  }
}

TEST(GridSurface, WhatIsLeftOutStaysOpen) {
  const Ground ground = bumpy_ground(65, 65);
  GridSurface surface(ground.columns, ground.rows, 32);
  surface.leave_out({19, 22}, {44, 41});
  reduce(surface, ground, 0.05F);
  const auto triangles = triangles_of(surface);
  EXPECT_EQ(total_area(triangles), 64 * 64 - 25 * 19);
  for (const Triangle& t : triangles) {
    const float column =
        static_cast<float>(t[0].column + t[1].column + t[2].column) / 3.0F;
    const float row = static_cast<float>(t[0].row + t[1].row + t[2].row) / 3.0F;
    EXPECT_FALSE(column > 19.0F && column < 44.0F && row > 22.0F && row < 41.0F);
  }
}

auto mesh_of(const GridSurface& surface,
             const Ground& ground) -> std::unique_ptr<Mesh> {
  return Render::GL::make_grid_mesh(
      surface, ground.columns, ground.rows, [&](const Corner& corner) {
        Vertex vertex{};
        vertex.position = {static_cast<float>(corner.column),
                           ground.at(corner),
                           static_cast<float>(corner.row)};
        return vertex;
      });
}

TEST(GridMesh, HasOnePieceForEachSquareAndEveryCornerOnce) {
  const Ground ground = bumpy_ground(65, 65);
  GridSurface surface(ground.columns, ground.rows, 32);
  reduce(surface, ground, 0.05F);
  const auto mesh = mesh_of(surface, ground);
  ASSERT_NE(mesh, nullptr);
  ASSERT_EQ(mesh->pieces().size(), 4U);

  std::uint32_t next = 0;
  for (const MeshPiece& piece : mesh->pieces()) {
    EXPECT_EQ(piece.first_index, next);
    next += piece.index_count;
    for (std::uint32_t i = 0; i < piece.index_count; ++i) {
      const auto& at =
          mesh->get_vertices()[mesh->get_indices()[piece.first_index + i]].position;
      EXPECT_TRUE(at[0] >= piece.low.x() && at[0] <= piece.high.x());
      EXPECT_TRUE(at[1] >= piece.low.y() && at[1] <= piece.high.y());
      EXPECT_TRUE(at[2] >= piece.low.z() && at[2] <= piece.high.z());
    }
  }
  EXPECT_EQ(next, mesh->get_indices().size());

  std::set<std::pair<float, float>> places;
  for (const Vertex& vertex : mesh->get_vertices()) {
    EXPECT_TRUE(places.insert({vertex.position[0], vertex.position[2]}).second);
  }
}

auto square_at(float x, float z) -> std::unique_ptr<Mesh> {
  std::vector<Vertex> vertices(4U);
  vertices[0].position = {x, 0.0F, z};
  vertices[1].position = {x, 0.0F, z + 1.0F};
  vertices[2].position = {x + 1.0F, 0.0F, z + 1.0F};
  vertices[3].position = {x + 1.0F, 0.0F, z};
  return std::make_unique<Mesh>(vertices, std::vector<unsigned int>{0, 1, 2, 0, 2, 3});
}

TEST(Mesh, IsOnePieceUnlessItIsCut) {
  const auto mesh = square_at(4.0F, 6.0F);
  ASSERT_EQ(mesh->pieces().size(), 1U);
  EXPECT_EQ(mesh->pieces().front().index_count, 6U);
  EXPECT_EQ(mesh->pieces().front().low, QVector3D(4.0F, 0.0F, 6.0F));
  EXPECT_EQ(mesh->pieces().front().high, QVector3D(5.0F, 0.0F, 7.0F));
}

TEST(Mesh, JoinedMeshesKeepTheirOrderAndBecomePieces) {
  std::vector<std::unique_ptr<Mesh>> parts;
  parts.push_back(square_at(0.0F, 0.0F));
  parts.push_back(nullptr);
  parts.push_back(square_at(10.0F, 0.0F));
  const auto joined = Render::GL::join_as_pieces(parts);
  ASSERT_NE(joined, nullptr);
  EXPECT_EQ(joined->get_vertices().size(), 8U);
  ASSERT_EQ(joined->pieces().size(), 2U);
  EXPECT_FLOAT_EQ(joined->pieces()[0].low.x(), 0.0F);
  EXPECT_FLOAT_EQ(joined->pieces()[1].low.x(), 10.0F);
  EXPECT_EQ(joined->pieces()[1].first_index, 6U);

  EXPECT_EQ(Render::GL::join_as_pieces({}), nullptr);
}

auto looking_along_x() -> QMatrix4x4 {
  QMatrix4x4 projection;
  projection.perspective(60.0F, 1.0F, 0.1F, 100.0F);
  QMatrix4x4 view;
  view.lookAt({0.0F, 2.0F, 0.0F}, {10.0F, 2.0F, 0.0F}, {0.0F, 1.0F, 0.0F});
  return projection * view;
}

TEST(ViewVolume, TellsWhatMayBeInView) {
  const QVector3D eye(0.0F, 2.0F, 0.0F);
  const ViewVolume view(looking_along_x(), eye);
  EXPECT_TRUE(view.shows({5.0F, 0.0F, -1.0F}, {6.0F, 1.0F, 1.0F}));
  EXPECT_FALSE(view.shows({-6.0F, 0.0F, -1.0F}, {-5.0F, 1.0F, 1.0F}))
      << "behind the eye";
  EXPECT_FALSE(view.shows({5.0F, 0.0F, 30.0F}, {6.0F, 1.0F, 31.0F})) << "to the side";
  EXPECT_FALSE(view.shows({150.0F, 0.0F, -1.0F}, {151.0F, 1.0F, 1.0F})) << "too far";
  EXPECT_TRUE(ViewVolume().shows({150.0F, 0.0F, -1.0F}, {151.0F, 1.0F, 1.0F}));

  QMatrix4x4 moved;
  moved.translate(-11.0F, 0.0F, 0.0F);
  const ViewVolume of_moved = ViewVolume::of(looking_along_x(), eye, moved);
  EXPECT_FALSE(of_moved.shows({5.0F, 0.0F, -1.0F}, {6.0F, 1.0F, 1.0F}));
  EXPECT_TRUE(of_moved.shows({16.0F, 0.0F, -1.0F}, {17.0F, 1.0F, 1.0F}));
  EXPECT_FLOAT_EQ(of_moved.eye().x(), 11.0F);
}

TEST(VisiblePieces, DrawsNeighboursInOneStretchAndSkipsTheRest) {
  std::vector<std::unique_ptr<Mesh>> parts;
  for (const float x : {5.0F, 6.0F, -50.0F, 7.0F}) {
    parts.push_back(square_at(x, 0.0F));
  }
  const auto mesh = Render::GL::join_as_pieces(parts);
  VisiblePieces pieces;
  pieces.find(*mesh, [](const MeshPiece& piece) { return piece.low.x() > 0.0F; });
  ASSERT_EQ(pieces.stretches(), 2U);
  EXPECT_EQ(pieces.counts()[0], 12);
  EXPECT_EQ(pieces.counts()[1], 6);
  EXPECT_EQ(pieces.firsts()[1], 18U);
  EXPECT_EQ(pieces.index_count(), 18U);

  pieces.find(*mesh, [](const MeshPiece&) { return false; });
  EXPECT_TRUE(pieces.empty());
}

TEST(VisiblePieces, WhatIsNearComesFirst) {
  std::vector<std::unique_ptr<Mesh>> parts;
  for (const float x : {90.0F, 40.0F, 3.0F}) {
    parts.push_back(square_at(x, 0.0F));
  }
  const auto mesh = Render::GL::join_as_pieces(parts);
  VisiblePieces pieces;
  pieces.find_near_first(*mesh, ViewVolume(looking_along_x(), {0.0F, 2.0F, 0.0F}));
  ASSERT_EQ(pieces.stretches(), 3U);
  EXPECT_EQ(pieces.firsts()[0], 12U);
  EXPECT_EQ(pieces.firsts()[2], 0U);
}

} // namespace
