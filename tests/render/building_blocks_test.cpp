#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <ranges>
#include <tuple>
#include <utility>
#include <vector>

#include "game/units/landmark_walk.h"
#include "game/visuals/town_layout.h"
#include "render/entity/building_archetype_catalog.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_blocks.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/frame/render_archetype.h"
#include "render/geom/mesh.h"
#include "render/geom/primitives.h"

namespace {

using namespace Render::GL;

const QVector3D k_plaster{0.84F, 0.82F, 0.74F};
constexpr float k_face = 0.2F;

using Triangle = std::array<QVector3D, 3>;

auto triangles_of(const RenderArchetype& archetype) -> std::vector<Triangle> {
  std::vector<Triangle> triangles;
  for (const auto& draw : archetype.lods[0].draws) {
    const auto& vertices = draw.mesh->get_vertices();
    const auto& indices = draw.mesh->get_indices();
    for (std::size_t i = 0; i + 2U < indices.size(); i += 3U) {
      Triangle triangle;
      for (std::size_t corner = 0; corner < 3U; ++corner) {
        const auto& at = vertices[indices[i + corner]].position;
        triangle[corner] = draw.local_model.map(QVector3D(at[0], at[1], at[2]));
      }
      triangles.push_back(triangle);
    }
  }
  return triangles;
}

// How far in front of the middle of the wall its surface lies, looked at from the
// front. Nothing is there at all if this is far below zero.
auto front_at(const std::vector<Triangle>& triangles, float x, float y) -> float {
  float front = std::numeric_limits<float>::lowest();
  for (const auto& [a, b, c] : triangles) {
    const float whole =
        ((b.x() - a.x()) * (c.y() - a.y())) - ((c.x() - a.x()) * (b.y() - a.y()));
    if (std::abs(whole) < 1.0e-9F) {
      continue;
    }
    const float u =
        (((x - a.x()) * (c.y() - a.y())) - ((c.x() - a.x()) * (y - a.y()))) / whole;
    const float v =
        (((b.x() - a.x()) * (y - a.y())) - ((x - a.x()) * (b.y() - a.y()))) / whole;
    if (u >= 0.0F && v >= 0.0F && u + v <= 1.0F) {
      front = std::max(front, a.z() + (u * (b.z() - a.z())) + (v * (c.z() - a.z())));
    }
  }
  return front;
}

// A block of a wall that faces the z axis, from corner to corner.
void lay(BuildingArchetypeDesc& desc,
         float x0,
         float x1,
         float y0,
         float y1,
         float front = k_face) {
  BuildingPartMaterial const plaster(desc, k_building_material_limewash);
  desc.add_box({(x0 + x1) * 0.5F, (y0 + y1) * 0.5F, (front - k_face) * 0.5F},
               {(x1 - x0) * 0.5F, (y1 - y0) * 0.5F, (front + k_face) * 0.5F},
               k_plaster);
}

auto stand(const BuildingArchetypeDesc& desc) -> std::vector<Triangle> {
  return triangles_of(build_building_archetype(desc, BuildingState::Normal));
}

} // namespace

TEST(BuildingBlocks, AWallLaidFromBlocksIsAsFlatAsOneOfASinglePiece) {
  BuildingArchetypeDesc desc("wall_with_a_window");
  lay(desc, -2.0F, 2.0F, 0.0F, 1.0F);
  lay(desc, -2.0F, -0.4F, 1.0F, 1.8F);
  lay(desc, 0.4F, 2.0F, 1.0F, 1.8F);
  lay(desc, -2.0F, 2.0F, 1.8F, 2.6F);
  const auto wall = stand(desc);

  for (const float x : {-1.9F, -1.1F, -0.45F, 0.45F, 1.3F, 1.9F}) {
    for (float off = -0.02F; off <= 0.02F; off += 0.0013F) {
      EXPECT_NEAR(front_at(wall, x, 1.0F + off), k_face, 4.0e-4F) << x << ' ' << off;
      EXPECT_NEAR(front_at(wall, x, 1.8F + off), k_face, 4.0e-4F) << x << ' ' << off;
    }
  }
  EXPECT_LT(front_at(wall, 0.0F, 1.4F), -1.0F) << "the window is walled up";
}

TEST(BuildingBlocks, WhereAWallEndsItsEdgeIsStillWorn) {
  BuildingArchetypeDesc desc("wall_with_a_window");
  lay(desc, -2.0F, 2.0F, 0.0F, 1.0F);
  lay(desc, -2.0F, -0.4F, 1.0F, 1.8F);
  lay(desc, 0.4F, 2.0F, 1.0F, 1.8F);
  const auto wall = stand(desc);

  constexpr float k_hair = 0.001F;
  EXPECT_LT(front_at(wall, -2.0F + k_hair, 0.5F), k_face - 0.003F);
  EXPECT_LT(front_at(wall, 2.0F - k_hair, 1.4F), k_face - 0.003F);
  EXPECT_LT(front_at(wall, 1.0F, 1.8F - k_hair), k_face - 0.003F);
  EXPECT_LT(front_at(wall, -0.4F - k_hair, 1.4F), k_face - 0.003F)
      << "beside the window";
}

TEST(BuildingBlocks, ATurnedWallIsJoinedLikeAnyOther) {
  BuildingArchetypeDesc desc("turned");
  BuildingPartMaterial const plaster(desc, k_building_material_limewash);
  constexpr float k_turn = 33.0F;
  QMatrix4x4 turn;
  turn.rotate(k_turn, 0.0F, 1.0F, 0.0F);
  for (const float x : {-0.5F, 0.5F}) {
    desc.add_rotated_box(turn.map(QVector3D(x, 0.5F, 0.0F)),
                         {0.5F, 0.5F, k_face},
                         {0.0F, k_turn, 0.0F},
                         k_plaster);
  }
  auto wall = stand(desc);
  const QMatrix4x4 back = turn.inverted();
  for (auto& triangle : wall) {
    for (QVector3D& corner : triangle) {
      corner = back.map(corner);
    }
  }
  for (float off = -0.02F; off <= 0.02F; off += 0.0013F) {
    EXPECT_NEAR(front_at(wall, off, 0.5F), k_face, 4.0e-4F) << off;
  }
  EXPECT_LT(front_at(wall, 0.999F, 0.5F), k_face - 0.003F);
}

TEST(BuildingBlocks, WhatStandsProudOfTheWallKeepsItsOwnEdges) {
  BuildingArchetypeDesc desc("course");
  constexpr float k_proud = 0.03F;
  lay(desc, -2.0F, 2.0F, 0.0F, 1.0F);
  lay(desc, -2.0F, 2.0F, 1.0F, 1.2F, k_face + k_proud);
  lay(desc, -2.0F, 2.0F, 1.2F, 2.0F);
  const auto wall = stand(desc);

  EXPECT_NEAR(front_at(wall, 0.0F, 1.1F), k_face + k_proud, 4.0e-4F);
  EXPECT_LT(front_at(wall, 0.0F, 1.199F), k_face + k_proud - 0.003F);
  EXPECT_LT(front_at(wall, 0.0F, 1.001F), k_face + k_proud - 0.003F);
  EXPECT_NEAR(front_at(wall, 0.0F, 0.998F), k_face, 4.0e-4F);
  EXPECT_NEAR(front_at(wall, 0.0F, 1.202F), k_face, 4.0e-4F);
}

TEST(BuildingBlocks, BlocksThatOnlyMeetAtAnEdgeAreNotJoined) {
  const auto block = [](const QVector3D& center, const QVector3D& half) {
    return BuildingBlock{
        .center = center, .axes = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}, .half = half};
  };
  const QVector3D half(0.5F, 0.5F, 0.5F);
  const std::array apart{block({0, 0, 0}, half), block({1.0F, 1.0F, 0}, half)};
  EXPECT_EQ(joints_of(apart), std::vector<BlockJoints>(2U));

  const std::array gap{block({0, 0, 0}, half), block({1.05F, 0, 0}, half)};
  EXPECT_EQ(joints_of(gap), std::vector<BlockJoints>(2U));

  // Side by side, all four edges of the sides that touch are gone.
  const std::array row{block({0, 0, 0}, half), block({1.0F, 0, 0}, half)};
  const auto joints = joints_of(row);
  BlockEdges right = 0U;
  BlockEdges left = 0U;
  for (const bool other : {false, true}) {
    right |= block_edge(1, other, true) | block_edge(2, true, other);
    left |= block_edge(1, other, false) | block_edge(2, false, other);
  }
  EXPECT_EQ(joints[0], (BlockJoints{.edges = right, .sides = block_side(0, true)}));
  EXPECT_EQ(joints[1], (BlockJoints{.edges = left, .sides = block_side(0, false)}));
}

TEST(BuildingBlocks, OnlyWhereTheyTouchDoBlocksGrow) {
  BuildingBlock block{.center = {1.0F, 2.0F, 3.0F},
                      .axes = {{{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}}},
                      .half = {0.5F, 0.4F, 0.3F}};
  reach_into_neighbours(block, block_side(0, true));
  EXPECT_GT(block.half.x(), 0.5F);
  EXPECT_FLOAT_EQ(block.half.y(), 0.4F);
  EXPECT_FLOAT_EQ(block.half.z(), 0.3F);
  // Its first axis points up: the top moves and the bottom stays where it was.
  EXPECT_GT(block.center.y() + block.half.x(), 2.5F);
  EXPECT_NEAR(block.center.y() - block.half.x(), 1.5F, 1.0e-6F);
}

TEST(BuildingBlocks, NoSeamShowsBetweenTwoPiecesOfAWallOrAnArcade) {
  constexpr float k_proud = 0.03F;
  // Porticoes stand a finger apart, pieces of a wall do not. The course stops a little
  // short of the end of its piece.
  for (const auto& [half, apart] :
       {std::pair{1.405F, 0.0103F}, std::pair{1.0F, 0.0F}}) {
    BuildingArchetypeDesc desc("piece");
    desc.goes_on_at(0, half);
    desc.goes_on_at(0, -half);
    lay(desc, -half, half, 1.0F, 1.4F);
    lay(desc, -half + 0.008F, half - 0.008F, 1.4F, 1.5F, k_face + k_proud);
    auto row = stand(desc);
    for (Triangle triangle : stand(desc)) {
      for (QVector3D& corner : triangle) {
        corner += QVector3D((2.0F * half) + apart, 0.0F, 0.0F);
      }
      row.push_back(triangle);
    }

    for (float off = -0.03F; off <= 0.03F; off += 0.0013F) {
      const float x = half + (0.5F * apart) + off;
      EXPECT_NEAR(front_at(row, x, 1.2F), k_face, 4.0e-4F) << half << ' ' << off;
      EXPECT_NEAR(front_at(row, x, 1.45F), k_face + k_proud, 4.0e-4F)
          << half << ' ' << off;
    }
  }
}

TEST(BuildingBlocks, WhereNoPieceFollowsNothingSticksOutOfTheEndWall) {
  constexpr float k_end = 1.0F;
  const auto reach_of = [](float from, float to) {
    BuildingArchetypeDesc desc("end");
    desc.goes_on_at(0, k_end);
    lay(desc, from, to, 0.0F, 1.0F);
    float reach = 0.0F;
    for (const Triangle& triangle : stand(desc)) {
      for (const QVector3D& corner : triangle) {
        reach = std::max(reach, corner.x());
      }
    }
    return reach;
  };
  const float end_wall = reach_of(0.92F, k_end);
  EXPECT_NEAR(reach_of(-1.0F, k_end), end_wall, 1.0e-4F)
      << "the floor sticks out of it";
  EXPECT_LT(reach_of(-1.0F, k_end - 0.008F), end_wall - 0.001F)
      << "a course inside the wall fights with its outside";
  EXPECT_NEAR(reach_of(-1.0F, 0.7F), 0.7F, 1.0e-4F) << "this one ends well before";
}

TEST(BuildingBlocks, WhateverIsJoinedABlockStaysWholeAllAround) {
  const QVector3D half(0.3F, 0.4F, 0.5F);
  for (unsigned int joined = 0U; joined < 4096U; ++joined) {
    const Mesh* mesh = building_block_mesh(
        half, k_building_material_stone, static_cast<BlockEdges>(joined));
    ASSERT_NE(mesh, nullptr);
    const auto& vertices = mesh->get_vertices();
    const auto& indices = mesh->get_indices();
    using Place = std::tuple<long, long, long>;
    const auto place = [&](std::size_t index) {
      const auto& at = vertices[indices[index]].position;
      return Place{std::lround(at[0] * 1.0e5F),
                   std::lround(at[1] * 1.0e5F),
                   std::lround(at[2] * 1.0e5F)};
    };
    std::map<std::pair<Place, Place>, int> edges;
    bool faces_out = true;
    for (std::size_t i = 0; i + 2U < indices.size(); i += 3U) {
      std::array<QVector3D, 3> p;
      for (std::size_t corner = 0; corner < 3U; ++corner) {
        ++edges[{place(i + corner), place(i + ((corner + 1U) % 3U))}];
        const auto& at = vertices[indices[i + corner]].position;
        p[corner] = {at[0], at[1], at[2]};
      }
      const QVector3D across = QVector3D::crossProduct(p[1] - p[0], p[2] - p[0]);
      const auto& n = vertices[indices[i]].normal;
      faces_out = faces_out && QVector3D::dotProduct(across, p[0]) > 0.0F &&
                  QVector3D::dotProduct(across.normalized(),
                                        QVector3D(n[0], n[1], n[2])) > 0.999F;
    }
    EXPECT_TRUE(faces_out) << joined;
    const bool closed = std::all_of(edges.begin(), edges.end(), [&](const auto& edge) {
      const auto back = edges.find({edge.first.second, edge.first.first});
      return edge.second == 1 && back != edges.end() && back->second == 1;
    });
    ASSERT_TRUE(closed) << joined;
  }
}

TEST(BuildingBlocks, NoTenementShowsWhereItsWallsWereCut) {
  // The front wall with all its openings is one piece, from corner to corner.
  namespace Lot = Game::Visuals::Town::TenementLot;
  const auto& catalog = building_archetype_catalog();
  const auto entry = std::find_if(catalog.begin(), catalog.end(), [](const auto& e) {
    return e.name == "roman_tenement_variant_0";
  });
  ASSERT_NE(entry, catalog.end());
  const auto desc = entry->build(BuildingState::Normal);
  const auto whole =
      std::count_if(desc.parts().begin(), desc.parts().end(), [](const auto& part) {
        return part.kind == BuildingPartKind::Extrusion && part.axis == 2 &&
               part.point_b.x() > Lot::k_half_width * 0.95F &&
               part.point_b.y() > 0.5F &&
               std::abs(part.point_a.z() + part.point_b.z() - Lot::k_front) < 0.02F;
      });
  EXPECT_EQ(whole, 1);
}

TEST(BuildingBlocks, SenateAndPalacePavingMeetsTheWalkingSurface) {
  namespace Walk = Game::Units::LandmarkWalk;
  for (const auto hall : {Walk::Hall::Senate, Walk::Hall::Palace}) {
    const bool senate = hall == Walk::Hall::Senate;
    const auto build = senate ? build_curia_julia_desc : build_byrsa_palace_desc;
    const auto desc = build(BuildingState::Normal);
    SCOPED_TRACE(desc.name());
    auto floor = stand(desc);
    // Look down in world metres. Discard the roof and lintels above the
    // rider, leaving the actual treads, thresholds and inlaid pieces.
    for (auto& face : floor) {
      for (auto& p : face) {
        p = {p.x() * Walk::k_scale.horizontal,
             p.z() * Walk::k_scale.horizontal,
             p.y() * Walk::k_scale.vertical};
      }
    }
    std::erase_if(floor, [](const Triangle& face) {
      return std::ranges::all_of(face, [](const auto& p) { return p.z() > 4.F; });
    });
    const auto check = [&](float x, float z) {
      const auto opening = Walk::passage_at(hall, x, z);
      ASSERT_GT(opening.ceiling - opening.floor, 3.5F);
      EXPECT_NEAR(front_at(floor, x, z), opening.floor, 0.025F) << x << ", " << z;
    };
    const float end = senate ? Walk::Senate::k_edge : Walk::Palace::k_front;
    const float landing = senate ? Walk::Senate::k_landing : Walk::Palace::k_landing;
    const int steps = senate ? Walk::Senate::k_steps : Walk::Palace::k_steps;
    for (int i = 0; i < steps; ++i) {
      const float z = end - (i + 0.5F) * (end - landing) / steps;
      check(0.F, z);
      if (senate) {
        check(0.F, -z);
      }
    }
    const float rear = senate ? -landing : Walk::Palace::k_dais_front;
    for (float z = rear + 0.12F; z < landing; z += 0.43F) {
      for (const float x : {-1.85F, 0.23F, 1.38F}) {
        check(x, z);
      }
    }
  }
}
