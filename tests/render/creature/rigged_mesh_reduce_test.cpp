#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <set>
#include <utility>
#include <vector>

#include "render/creature/gpu/rigged_mesh_reduce.h"
#include "render/creature/pipeline/creature_submission_context.h"
#include "render/geom/rigged_mesh.h"

namespace {

using Render::GL::RiggedMesh;
using Render::GL::RiggedVertex;

constexpr int k_grid = 40;

auto rigid_vertex(float x,
                  float y,
                  std::uint8_t bone,
                  std::uint8_t role) -> RiggedVertex {
  RiggedVertex vertex;

  vertex.position_bone_local = {x, y, 0.05F * std::sin(x * 3.0F)};
  vertex.normal_bone_local = {0.0F, 0.0F, 1.0F};
  vertex.tex_coord = {x, y};
  vertex.bone_indices = {bone, 0, 0, 0};
  vertex.bone_weights = {1.0F, 0.0F, 0.0F, 0.0F};
  vertex.color_role = role;
  return vertex;
}

auto two_part_sheet() -> std::shared_ptr<RiggedMesh> {
  std::vector<RiggedVertex> vertices;
  for (int y = 0; y <= k_grid; ++y) {
    for (int x = 0; x <= k_grid; ++x) {
      const bool left = x <= k_grid / 2;
      vertices.push_back(rigid_vertex(static_cast<float>(x) / k_grid,
                                      static_cast<float>(y) / k_grid,
                                      left ? 1U : 2U,
                                      left ? 1U : 2U));
    }
  }
  std::vector<std::uint32_t> indices;
  const auto at = [](int x, int y) {
    return static_cast<std::uint32_t>((y * (k_grid + 1)) + x);
  };
  for (int y = 0; y < k_grid; ++y) {
    for (int x = 0; x < k_grid; ++x) {
      indices.insert(indices.end(), {at(x, y), at(x + 1, y), at(x, y + 1)});
      indices.insert(indices.end(), {at(x + 1, y), at(x + 1, y + 1), at(x, y + 1)});
    }
  }
  return std::make_shared<RiggedMesh>(std::move(vertices), std::move(indices));
}

// A ball next to the sheet. The seam has its own vertices, as on a real creature.
auto ball_and_sheet(bool inside_out) -> std::shared_ptr<RiggedMesh> {
  constexpr int k_rows = 24;
  constexpr float k_pi = 3.14159265F;
  const auto sheet = two_part_sheet();
  auto vertices = sheet->get_vertices();
  auto indices = sheet->get_indices();
  const auto base = static_cast<std::uint32_t>(vertices.size());
  for (int row = 0; row <= k_rows; ++row) {
    for (int column = 0; column <= k_rows; ++column) {
      const float tilt = k_pi * static_cast<float>(row) / k_rows;
      const float turn = 2.0F * k_pi * static_cast<float>(column % k_rows) /
                         static_cast<float>(k_rows);
      auto vertex = rigid_vertex(0.0F, 0.0F, 3U, 3U);
      const float across = row % k_rows == 0 ? 0.0F : std::sin(tilt);
      vertex.normal_bone_local = {
          across * std::cos(turn), std::cos(tilt), across * std::sin(turn)};
      vertex.position_bone_local = {3.0F + 0.5F * vertex.normal_bone_local[0],
                                    0.5F * vertex.normal_bone_local[1],
                                    0.5F * vertex.normal_bone_local[2]};
      vertices.push_back(vertex);
    }
  }
  for (std::uint32_t row = 0; row < k_rows; ++row) {
    for (std::uint32_t column = 0; column < k_rows; ++column) {
      const auto a = base + row * (k_rows + 1U) + column;
      const auto below = a + k_rows + 1U;
      std::vector<std::uint32_t> quad{a, a + 1U, below, a + 1U, below + 1U, below};
      if (inside_out) {
        std::reverse(quad.begin(), quad.end());
      }
      indices.insert(indices.end(), quad.begin(), quad.end());
    }
  }
  return std::make_shared<RiggedMesh>(std::move(vertices), std::move(indices));
}

auto closed_index_count(const RiggedMesh& mesh) -> std::size_t {
  std::size_t count = 0U;
  for (const auto& range : mesh.index_ranges()) {
    count += range.closed ? range.count : 0U;
  }
  return count;
}

} // namespace

TEST(RiggedMeshReduce, OnlyClosedSurfacesHideTheirBackFaces) {
  const auto small =
      Render::GL::reduce_small_rigged_mesh(*ball_and_sheet(false), 0.01F);
  ASSERT_NE(small, nullptr);
  std::size_t drawn = 0U;
  for (const auto& range : small->index_ranges()) {
    EXPECT_EQ(range.first, drawn);
    drawn += range.count;
    for (std::size_t i = range.first; i < range.first + range.count; ++i) {
      const bool on_ball =
          small->get_vertices().at(small->get_indices()[i]).color_role == 3U;
      EXPECT_EQ(range.closed, on_ball);
    }
  }
  EXPECT_EQ(drawn, small->index_count());
  EXPECT_GT(closed_index_count(*small), 0U);
  EXPECT_LT(closed_index_count(*small), small->index_count());
}

TEST(RiggedMeshReduce, SurfacesWoundInwardsKeepBothFaces) {
  const auto small = Render::GL::reduce_small_rigged_mesh(*ball_and_sheet(true), 0.01F);
  ASSERT_NE(small, nullptr);
  EXPECT_EQ(closed_index_count(*small), 0U);
}

TEST(RiggedMeshReduce, KeepsTheVerticesAndDropsTriangles) {
  const auto full = two_part_sheet();
  const auto reduced =
      Render::GL::reduce_rigged_mesh(*full, Render::GL::reduced_mesh_error(0U));
  ASSERT_NE(reduced, nullptr);
  EXPECT_LT(reduced->index_count(), full->index_count() / 2U);
  EXPECT_EQ(reduced->index_count() % 3U, 0U);

  ASSERT_EQ(reduced->vertex_count(), full->vertex_count());
  for (const auto index : reduced->get_indices()) {
    EXPECT_LT(index, full->vertex_count());
  }
}

TEST(RiggedMeshReduce, NeverMergesAcrossBonesOrColourRoles) {
  const auto full = two_part_sheet();
  const auto reduced =
      Render::GL::reduce_rigged_mesh(*full, Render::GL::reduced_mesh_error(0U));
  ASSERT_NE(reduced, nullptr);
  const auto& vertices = reduced->get_vertices();
  const auto& indices = reduced->get_indices();

  std::set<std::vector<std::uint32_t>> full_triangles;
  const auto& full_indices = full->get_indices();
  for (std::size_t i = 0; i < full_indices.size(); i += 3U) {
    full_triangles.insert(
        {full_indices[i], full_indices[i + 1U], full_indices[i + 2U]});
  }
  for (std::size_t i = 0; i < indices.size(); i += 3U) {
    const auto& a = vertices[indices[i]];
    const auto& b = vertices[indices[i + 1U]];
    const auto& c = vertices[indices[i + 2U]];
    const bool mixed = a.color_role != b.color_role || a.color_role != c.color_role ||
                       a.bone_indices[0] != b.bone_indices[0] ||
                       a.bone_indices[0] != c.bone_indices[0];
    if (mixed) {
      EXPECT_TRUE(
          full_triangles.contains({indices[i], indices[i + 1U], indices[i + 2U]}))
          << "triangle " << i / 3U << " crosses the seam but was invented";
    }
  }
}

TEST(RiggedMeshReduce, LeavesMeshesThatCannotShrinkAlone) {
  std::vector<RiggedVertex> vertices{rigid_vertex(0.0F, 0.0F, 1U, 1U),
                                     rigid_vertex(1.0F, 0.0F, 1U, 1U),
                                     rigid_vertex(0.0F, 1.0F, 1U, 1U)};
  const RiggedMesh single(std::move(vertices), {0U, 1U, 2U});
  EXPECT_EQ(Render::GL::reduce_rigged_mesh(single, 0.006F), nullptr);
}

TEST(RiggedMeshReduce, HeightIsTheUpExtent) {
  const auto full = two_part_sheet();
  EXPECT_FLOAT_EQ(Render::GL::rigged_mesh_height(*full), 1.0F);
}

TEST(ReducedGeometryRule, StepsToACoarserCopyAtEachOnScreenHeight) {
  using Render::Creature::Pipeline::ReducedGeometryRule;
  constexpr float k_focal_px = 1000.0F;
  constexpr float k_mesh_height = 2.0F;
  constexpr float k_scale = 0.5F;
  const ReducedGeometryRule rule(QVector3D(0.0F, 0.0F, 0.0F), k_focal_px);

  const auto level_at_height = [&](const ReducedGeometryRule& with, float height_px) {
    QMatrix4x4 world;
    world.translate(0.0F, 0.0F, k_focal_px * k_mesh_height * k_scale / height_px);
    world.scale(k_scale);
    return with.level(world, k_mesh_height);
  };
  std::size_t level = 0U;
  for (const float switch_px : Render::GL::k_reduced_max_height_px) {
    EXPECT_EQ(level_at_height(rule, switch_px * 1.05F), level);
    ++level;
    EXPECT_EQ(level_at_height(rule, switch_px * 0.95F), level);
  }
  EXPECT_EQ(level_at_height(ReducedGeometryRule{}, 5.0F), 0U);
  EXPECT_EQ(rule.level(QMatrix4x4{}, 0.0F), 0U);
}

TEST(ReducedMeshes, EveryCopyIsOffByTheSameFractionOfAPixel) {
  using Render::GL::k_reduced_max_height_px;
  for (std::size_t copy = 0; copy < k_reduced_max_height_px.size(); ++copy) {
    EXPECT_FLOAT_EQ(Render::GL::reduced_mesh_error(copy) *
                        k_reduced_max_height_px[copy],
                    Render::GL::k_reduced_max_error_px);
    if (copy > 0U) {
      EXPECT_LT(k_reduced_max_height_px[copy], k_reduced_max_height_px[copy - 1U]);
    }
  }
}

TEST(ReducedMeshes, SmallerCreaturesNeverGetMoreTriangles) {
  using Render::Creature::CreatureLOD;
  const auto full = two_part_sheet();
  for (const auto lod : {CreatureLOD::Full, CreatureLOD::Minimal}) {
    const auto reduced = Render::GL::build_reduced_meshes(*full, lod);
    EXPECT_EQ(reduced.at_level(0U), nullptr) << "level 0 is the full mesh";
    std::size_t previous = full->index_count();
    for (std::size_t level = 1U; level <= reduced.copies.size(); ++level) {
      const auto* mesh = reduced.at_level(level);
      ASSERT_NE(mesh, nullptr);
      EXPECT_LE(mesh->index_count(), previous) << "level " << level;
      previous = mesh->index_count();
    }
  }
}

TEST(ReducedMeshes, AnEmptySlotIsServedByTheFinerCopy) {
  const auto full = two_part_sheet();
  const Render::GL::ReducedMeshes reduced{{full, nullptr, nullptr}};
  EXPECT_EQ(reduced.at_level(0U), nullptr);
  EXPECT_EQ(reduced.at_level(1U), full.get());
  EXPECT_EQ(reduced.at_level(3U), full.get());
}

TEST(RiggedMeshReduce, SmallCopyDropsTheVerticesItNoLongerUses) {
  const auto full = two_part_sheet();
  const auto small =
      Render::GL::reduce_small_rigged_mesh(*full, Render::GL::reduced_mesh_error(1U));
  ASSERT_NE(small, nullptr);
  EXPECT_LT(small->index_count(), full->index_count() / 2U);
  std::set<std::uint32_t> referenced(small->get_indices().begin(),
                                     small->get_indices().end());
  EXPECT_EQ(referenced.size(), small->vertex_count());
  std::set<std::uint8_t> roles;
  for (std::size_t i = 0; i < small->index_count(); ++i) {
    roles.insert(small->get_vertices().at(small->get_indices()[i]).color_role);
  }
  EXPECT_EQ(roles.size(), 2U) << "team colours must survive";
}

TEST(RiggedMeshReduce, DistantCopyCompactsOriginalSkinnedVerticesAndPreservesSeams) {
  const auto original = two_part_sheet();
  const auto far = Render::GL::reduce_distant_rigged_mesh(*original);
  ASSERT_NE(far, nullptr);
  EXPECT_LT(far->index_count(), original->index_count() / 2U);
  EXPECT_LT(far->vertex_count(), original->vertex_count() / 2U);
  EXPECT_EQ(far->index_count() % 3U, 0U);
  std::set<std::uint32_t> referenced;
  for (const auto i : far->get_indices()) {
    ASSERT_LT(i, far->vertex_count());
    referenced.insert(i);
  }
  EXPECT_EQ(referenced.size(), far->vertex_count());
  std::set<std::uint8_t> roles;
  for (const auto& v : far->get_vertices()) {
    const auto x = static_cast<std::size_t>(std::lround(v.tex_coord[0] * k_grid));
    const auto y = static_cast<std::size_t>(std::lround(v.tex_coord[1] * k_grid));
    const auto& source = original->get_vertices().at(y * (k_grid + 1U) + x);
    EXPECT_EQ(v.position_bone_local, source.position_bone_local);
    EXPECT_EQ(v.bone_indices, source.bone_indices);
    EXPECT_EQ(v.bone_weights, source.bone_weights);
    EXPECT_EQ(v.color_role, source.color_role);
    roles.insert(v.color_role);
  }
  EXPECT_EQ(roles.size(), 2U);
}

TEST(RiggedMeshReduce, SilhouetteKeepsAnimatedPartsAndTeamColorsSeparate) {
  const auto original = two_part_sheet();
  const auto tiny = Render::GL::build_rigged_silhouette(*original);
  ASSERT_NE(tiny, nullptr);
  EXPECT_LE(tiny->vertex_count(), 16U);
  EXPECT_LE(tiny->index_count(), 72U);
  EXPECT_TRUE(tiny->rigid_skinning()) << "one joint per vertex is what makes it cheap";
  std::set<std::uint8_t> roles;
  for (std::size_t i = 0; i < tiny->index_count(); i += 3U) {
    auto const& a = tiny->get_vertices().at(tiny->get_indices()[i]);
    roles.insert(a.color_role);
    for (std::size_t k = 1; k < 3; ++k) {
      auto const& b = tiny->get_vertices().at(tiny->get_indices()[i + k]);
      EXPECT_EQ(a.color_role, b.color_role);
      EXPECT_EQ(a.bone_indices, b.bone_indices);
    }
  }
  EXPECT_EQ(roles.size(), 2U);
}

TEST(RiggedMeshReduce, DistantCopyRejectsBadIndicesAndSmallMeshes) {
  const auto good = two_part_sheet();
  auto indices = good->get_indices();
  indices.back() = static_cast<std::uint32_t>(good->vertex_count());
  const RiggedMesh invalid(good->get_vertices(), std::move(indices));
  EXPECT_EQ(Render::GL::reduce_distant_rigged_mesh(invalid), nullptr);
  EXPECT_EQ(Render::GL::build_rigged_silhouette(invalid), nullptr);
  EXPECT_EQ(Render::GL::reduce_small_rigged_mesh(invalid, 0.01F), nullptr);
  EXPECT_EQ(Render::GL::reduce_rigged_mesh(invalid, 0.01F), nullptr);
  const RiggedMesh tiny(good->get_vertices(), {0U, 1U, 2U});
  EXPECT_EQ(Render::GL::reduce_distant_rigged_mesh(tiny), nullptr);
  EXPECT_EQ(Render::GL::build_rigged_silhouette(tiny), nullptr);
}
