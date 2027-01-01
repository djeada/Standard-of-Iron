#include <QMatrix4x4>
#include <QVector3D>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <random>
#include <string>
#include <vector>

#include "render/cache/building_occlusion.h"
#include "render/cache/static_building_batch.h"
#include "render/entity/building_archetype_catalog.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_state.h"
#include "render/frame/render_archetype.h"

namespace {

using Render::GL::BoundingBox;
using Render::GL::box_corners;
using Render::GL::BoxCorners;
using Render::GL::BuildingOcclusion;
using Render::GL::BuildingState;
using Render::GL::MergedBuildingMesh;
using Render::GL::OcclusionEye;
using Render::GL::RenderArchetype;
using Render::GL::RenderArchetypeBuilder;
using Render::GL::RenderArchetypeCover;
using Render::GL::RenderArchetypeLod;
using Render::GL::RenderArchetypeSolid;
using Render::GL::RenderInstance;
using Render::GL::solids_within;
using Render::GL::StaticBatchDraw;
using Render::GL::StaticBuildingBatch;

auto box(float x0, float x1, float y0, float y1, float z0, float z1) -> BoundingBox {
  return {.min = {x0, y0, z0}, .max = {x1, y1, z1}};
}

auto walker_eye(float x = 0.0F, float z = 0.0F) -> OcclusionEye {
  return {.position = {x, 1.5F, z}, .forward = {0.0F, 0.0F, 1.0F}, .near_plane = 0.5F};
}

// A wall across the view, four metres wide and three high, ten metres ahead.
auto wall_ahead() -> BoundingBox {
  return box(-2.0F, 2.0F, 0.0F, 3.0F, 10.0F, 11.0F);
}

auto occlusion_with(const OcclusionEye& eye,
                    const BoundingBox& solid) -> BuildingOcclusion {
  BuildingOcclusion occlusion;
  occlusion.begin(eye);
  occlusion.add_solid(box_corners(solid), box_corners(solid), 0U);
  occlusion.seal();
  return occlusion;
}

TEST(BuildingSolids, AHouseOfCoreAndPartyWallsIsOneBlock) {
  const std::vector<BoundingBox> boxes{
      box(-1.0F, 1.0F, 0.0F, 1.0F, -1.0F, 1.0F),
      box(-1.0F, 1.0F, 1.0F, 2.5F, -1.0F, 1.0F),
      box(-1.1F, -1.0F, 0.0F, 2.5F, -1.1F, 1.1F),
      box(1.0F, 1.1F, 0.0F, 2.5F, -1.1F, 1.1F),
  };

  const auto solids = solids_within(boxes);

  ASSERT_FALSE(solids.empty());
  const BoundingBox& filled = solids.front().filled;
  const float inset = Render::GL::k_solid_box_inset;
  EXPECT_FLOAT_EQ(filled.min.x(), -1.1F + inset);
  EXPECT_FLOAT_EQ(filled.max.x(), 1.1F - inset);
  EXPECT_FLOAT_EQ(filled.min.y(), inset);
  EXPECT_FLOAT_EQ(filled.max.y(), 2.5F - inset);
  EXPECT_FLOAT_EQ(filled.min.z(), -1.0F + inset);
  EXPECT_FLOAT_EQ(filled.max.z(), 1.0F - inset);
  EXPECT_FLOAT_EQ(solids.front().shell.max.z(), 1.1F)
      << "the shell has to reach as far as the walls that made the block";
}

TEST(BuildingSolids, AGapOrAnOpeningStopsTheBlock) {
  const std::vector<BoundingBox> apart{
      box(-1.0F, 1.0F, 0.0F, 1.0F, -1.0F, 1.0F),
      box(-1.0F, 1.0F, 1.01F, 2.0F, -1.0F, 1.0F),
  };
  for (const RenderArchetypeSolid& solid : solids_within(apart)) {
    EXPECT_LT(solid.filled.max.y() - solid.filled.min.y(), 1.0F)
        << "two boxes with daylight between them were joined";
  }

  const std::vector<BoundingBox> doorway{
      box(-1.0F, 1.0F, 1.0F, 2.0F, -1.0F, 1.0F),
      box(-1.0F, -0.3F, 0.0F, 1.0F, -1.0F, 1.0F),
      box(0.3F, 1.0F, 0.0F, 1.0F, -1.0F, 1.0F),
  };
  for (const RenderArchetypeSolid& solid : solids_within(doorway)) {
    const bool over_the_passage =
        solid.filled.min.x() < -0.3F && solid.filled.max.x() > 0.3F;
    if (over_the_passage) {
      EXPECT_GT(solid.filled.min.y(), 1.0F) << "a block was grown across a passage";
    }
  }
}

TEST(BuildingOcclusion, AHouseBehindAWallIsHidden) {
  const BuildingOcclusion occlusion = occlusion_with(walker_eye(), wall_ahead());

  const BoxCorners behind = box_corners(box(-1.5F, 1.5F, 0.0F, 3.0F, 30.0F, 33.0F));
  EXPECT_NE(occlusion.hidden_by(behind, 1U), BuildingOcclusion::k_none);
}

TEST(BuildingOcclusion, AnythingThatShowsPastTheWallIsDrawn) {
  const BuildingOcclusion occlusion = occlusion_with(walker_eye(), wall_ahead());

  const BoxCorners taller = box_corners(box(-1.5F, 1.5F, 0.0F, 9.0F, 30.0F, 33.0F));
  const BoxCorners beside = box_corners(box(4.0F, 8.0F, 0.0F, 3.0F, 30.0F, 33.0F));
  const BoxCorners in_front = box_corners(box(-0.5F, 0.5F, 0.0F, 1.0F, 5.0F, 6.0F));
  const BoxCorners in_a_hollow =
      box_corners(box(-1.0F, 1.0F, -6.0F, -3.0F, 12.0F, 14.0F));
  EXPECT_EQ(occlusion.hidden_by(taller, 1U), BuildingOcclusion::k_none);
  EXPECT_EQ(occlusion.hidden_by(beside, 1U), BuildingOcclusion::k_none);
  EXPECT_EQ(occlusion.hidden_by(in_front, 1U), BuildingOcclusion::k_none);
  EXPECT_EQ(occlusion.hidden_by(in_a_hollow, 1U), BuildingOcclusion::k_none);
}

TEST(BuildingOcclusion, ABuildingDoesNotHideItself) {
  const BuildingOcclusion occlusion = occlusion_with(walker_eye(), wall_ahead());

  const BoxCorners behind = box_corners(box(-1.5F, 1.5F, 0.0F, 3.0F, 30.0F, 33.0F));
  EXPECT_EQ(occlusion.hidden_by(behind, 0U), BuildingOcclusion::k_none);
}

TEST(BuildingOcclusion, AWallTheLensCutsIntoHidesNothing) {
  OcclusionEye eye = walker_eye();
  eye.near_plane = 10.5F;
  const BuildingOcclusion occlusion = occlusion_with(eye, wall_ahead());

  EXPECT_TRUE(occlusion.empty())
      << "a wall clipped by the near plane can be seen through";
}

TEST(BuildingOcclusion, FromAboveTheRoofsNothingIsHidden) {
  OcclusionEye eye = walker_eye();
  eye.position.setY(40.0F);
  eye.forward = QVector3D(0.0F, -0.8F, 0.6F);
  const BuildingOcclusion occlusion = occlusion_with(eye, wall_ahead());

  EXPECT_TRUE(occlusion.empty());
}

TEST(BuildingOcclusion, ATurnedWallHidesWhatItsOwnFacesCover) {
  QMatrix4x4 turn;
  turn.translate(0.0F, 0.0F, 10.0F);
  turn.rotate(35.0F, 0.0F, 1.0F, 0.0F);
  BoxCorners wall = box_corners(box(-2.0F, 2.0F, 0.0F, 3.0F, -0.5F, 0.5F));
  for (QVector3D& corner : wall) {
    corner = turn.map(corner);
  }
  BuildingOcclusion occlusion;
  occlusion.begin(walker_eye());
  occlusion.add_solid(wall, wall, 0U);
  occlusion.seal();
  ASSERT_FALSE(occlusion.empty());

  const BoxCorners behind = box_corners(box(-1.0F, 1.0F, 0.0F, 2.5F, 40.0F, 42.0F));
  const BoxCorners wide = box_corners(box(-9.0F, 9.0F, 0.0F, 2.5F, 40.0F, 42.0F));
  EXPECT_NE(occlusion.hidden_by(behind, 1U), BuildingOcclusion::k_none);
  EXPECT_EQ(occlusion.hidden_by(wide, 1U), BuildingOcclusion::k_none);
}

auto block_archetype(const QVector3D& half) -> RenderArchetype {
  RenderArchetypeBuilder builder("occlusion_test_block");
  builder.add_box(QVector3D(0.0F, half.y(), 0.0F), half, {0.6F, 0.5F, 0.4F});
  RenderArchetype archetype = std::move(builder).build();
  auto merged =
      std::make_shared<MergedBuildingMesh>(Render::GL::build_merged_building_mesh(
          archetype.lods[static_cast<std::size_t>(RenderArchetypeLod::Full)]));
  const BoundingBox whole =
      box(-half.x(), half.x(), 0.0F, 2.0F * half.y(), -half.z(), half.z());
  archetype.cover.bounds = whole;
  archetype.cover.solids = {{.filled = whole, .shell = whole}};
  archetype.merged_full = std::move(merged);
  return archetype;
}

auto placed_at(const RenderArchetype& archetype, float x, float z) -> RenderInstance {
  RenderInstance instance;
  instance.archetype = &archetype;
  instance.world.translate(x, 0.0F, z);
  return instance;
}

TEST(StaticBuildingBatchOcclusion, HiddenHousesAreSortedPastWhatIsSeen) {
  const RenderArchetype house = block_archetype({2.0F, 1.5F, 0.5F});
  StaticBuildingBatch batch;
  batch.begin_frame();
  ASSERT_TRUE(batch.place(placed_at(house, 0.0F, 30.0F)));
  ASSERT_TRUE(batch.place(placed_at(house, 0.0F, 10.0F)));
  ASSERT_TRUE(batch.place(placed_at(house, 20.0F, 30.0F)));
  const OcclusionEye eye = walker_eye();

  batch.finish_frame({}, &eye);

  ASSERT_EQ(batch.draws().size(), 1U);
  const StaticBatchDraw& draw = batch.draws().front();
  EXPECT_EQ(draw.count, 3U);
  EXPECT_EQ(draw.seen, 2U);
  EXPECT_EQ(batch.hidden_count(), 1U);
  EXPECT_FLOAT_EQ(batch.instances()[2].model_col2[3], 30.0F);
  EXPECT_FLOAT_EQ(batch.instances()[2].model_col0[3], 0.0F);
}

TEST(StaticBuildingBatchOcclusion, WithoutAnEyeEveryHouseIsSeen) {
  const RenderArchetype house = block_archetype({2.0F, 1.5F, 0.5F});
  StaticBuildingBatch batch;
  batch.begin_frame();
  ASSERT_TRUE(batch.place(placed_at(house, 0.0F, 30.0F)));
  ASSERT_TRUE(batch.place(placed_at(house, 0.0F, 10.0F)));

  batch.finish_frame();

  ASSERT_EQ(batch.draws().size(), 1U);
  EXPECT_EQ(batch.draws().front().seen, 2U);
  EXPECT_EQ(batch.hidden_count(), 0U);
}

TEST(StaticBuildingBatchOcclusion, AGhostedOrBrokenHouseHidesNothing) {
  const RenderArchetype house = block_archetype({2.0F, 1.5F, 0.5F});
  const OcclusionEye eye = walker_eye();

  StaticBuildingBatch ghosted;
  ghosted.begin_frame();
  ASSERT_TRUE(ghosted.place(placed_at(house, 0.0F, 30.0F)));
  ASSERT_TRUE(ghosted.place(placed_at(house, 0.0F, 10.0F), 0.5F));
  ghosted.finish_frame({}, &eye);
  EXPECT_EQ(ghosted.hidden_count(), 0U);

  StaticBuildingBatch broken;
  broken.begin_frame();
  ASSERT_TRUE(broken.place(placed_at(house, 0.0F, 30.0F)));
  RenderInstance damaged = placed_at(house, 0.0F, 10.0F);
  damaged.damage_material_id = 10;
  ASSERT_TRUE(broken.place(damaged));
  broken.finish_frame({}, &eye);
  EXPECT_EQ(broken.hidden_count(), 0U);
}

TEST(StaticBuildingBatchOcclusion, AShadowThatReachesPastTheWallIsStillCast) {
  const RenderArchetype house = block_archetype({2.0F, 1.5F, 0.5F});
  StaticBuildingBatch batch;
  batch.begin_frame();
  ASSERT_TRUE(batch.place(placed_at(house, 0.0F, 30.0F)));
  ASSERT_TRUE(batch.place(placed_at(house, 0.0F, 10.0F)));
  const OcclusionEye eye = walker_eye();
  batch.finish_frame({}, &eye);
  ASSERT_EQ(batch.hidden_count(), 1U);
  const std::size_t hidden = 1U;

  const QVector3D overhead(0.0F, 1.0F, 0.0F);
  const QVector3D from_the_side = QVector3D(0.9F, 0.3F, 0.0F).normalized();
  const QVector3D at_dusk = QVector3D(0.0F, 0.05F, 1.0F).normalized();
  EXPECT_TRUE(batch.shadow_hidden(hidden, overhead, 0.25F, 0.0F));
  EXPECT_FALSE(batch.shadow_hidden(hidden, from_the_side, 0.25F, 0.0F))
      << "the shadow falls on ground beside the wall, in plain sight";
  EXPECT_FALSE(batch.shadow_hidden(hidden, overhead, 8.0F, 0.0F))
      << "a soft shadow edge wider than the wall shows past it";
  EXPECT_FALSE(batch.shadow_hidden(hidden, at_dusk, 0.25F, 0.0F));
  EXPECT_FALSE(batch.shadow_hidden(0U, overhead, 0.25F, 0.0F))
      << "a house in view always casts";

  const QVector3D slope = QVector3D(0.6F, 1.0F, 0.0F).normalized();
  EXPECT_TRUE(batch.shadow_hidden(hidden, slope, 0.25F, 0.0F));
  EXPECT_FALSE(batch.shadow_hidden(hidden, slope, 0.25F, -8.0F))
      << "the same shadow reaches past the wall on the street downhill";
}

// Möller-Trumbore, both faces.
auto segment_hits_triangle(const QVector3D& from,
                           const QVector3D& to,
                           const QVector3D& a,
                           const QVector3D& b,
                           const QVector3D& c) -> bool {
  const QVector3D direction = to - from;
  const QVector3D edge_ab = b - a;
  const QVector3D edge_ac = c - a;
  const QVector3D p = QVector3D::crossProduct(direction, edge_ac);
  const float det = QVector3D::dotProduct(edge_ab, p);
  if (std::abs(det) < 1.0e-12F) {
    return false;
  }
  const float inv = 1.0F / det;
  const QVector3D s = from - a;
  const float u = QVector3D::dotProduct(s, p) * inv;
  if (u < 0.0F || u > 1.0F) {
    return false;
  }
  const QVector3D q = QVector3D::crossProduct(s, edge_ab);
  const float v = QVector3D::dotProduct(direction, q) * inv;
  if (v < 0.0F || u + v > 1.0F) {
    return false;
  }
  const float t = QVector3D::dotProduct(edge_ac, q) * inv;
  return t >= 0.0F && t <= 1.0F;
}

auto vertex_at(const MergedBuildingMesh& mesh, std::uint32_t index) -> QVector3D {
  const auto& position = mesh.vertices[index].position;
  return {position[0], position[1], position[2]};
}

// The claim the whole scheme rests on, checked against the triangles that are
// really drawn: nobody standing outside a building can see any point inside
// one of its solids.
TEST(BuildingCover, NoSightLineReachesInsideASolidOfAnyBuilding) {
  std::mt19937 rng(20261205U);
  std::uniform_real_distribution<float> unit(0.0F, 1.0F);
  std::size_t buildings_with_solids = 0;
  for (const auto& entry : Render::GL::building_archetype_catalog()) {
    const auto desc = entry.build(BuildingState::Normal);
    const RenderArchetype archetype =
        Render::GL::build_building_archetype(desc, BuildingState::Normal);
    const MergedBuildingMesh mesh = Render::GL::build_merged_building_mesh(
        archetype.lods[static_cast<std::size_t>(RenderArchetypeLod::Full)]);
    const RenderArchetypeCover cover =
        Render::GL::building_cover(desc, BuildingState::Normal, mesh);
    if (cover.solids.empty()) {
      continue;
    }
    ++buildings_with_solids;
    const float far_away = (cover.bounds.max - cover.bounds.min).length() + 1.0F;
    for (const RenderArchetypeSolid& solid : cover.solids) {
      for (int axis = 0; axis < 3; ++axis) {
        EXPECT_GE(solid.filled.min[axis], solid.shell.min[axis]) << entry.name;
        EXPECT_LE(solid.filled.max[axis], solid.shell.max[axis]) << entry.name;
        EXPECT_GE(solid.shell.min[axis], cover.bounds.min[axis] - 1.0e-4F)
            << entry.name;
        EXPECT_LE(solid.shell.max[axis], cover.bounds.max[axis] + 1.0e-4F)
            << entry.name;
      }
      for (int ray = 0; ray < 16; ++ray) {
        const QVector3D size = solid.filled.max - solid.filled.min;
        const QVector3D inside =
            solid.filled.min +
            QVector3D(size.x() * unit(rng), size.y() * unit(rng), size.z() * unit(rng));
        QVector3D direction(unit(rng) - 0.5F, unit(rng) - 0.5F, unit(rng) - 0.5F);
        if (direction.lengthSquared() < 1.0e-4F) {
          direction = QVector3D(1.0F, 0.0F, 0.0F);
        }
        const QVector3D outside = inside + (direction.normalized() * far_away);
        bool blocked = false;
        for (std::size_t i = 0; i + 2 < mesh.indices.size() && !blocked; i += 3) {
          blocked = segment_hits_triangle(outside,
                                          inside,
                                          vertex_at(mesh, mesh.indices[i]),
                                          vertex_at(mesh, mesh.indices[i + 1]),
                                          vertex_at(mesh, mesh.indices[i + 2]));
        }
        ASSERT_TRUE(blocked) << entry.name << ": a point at (" << inside.x() << ", "
                             << inside.y() << ", " << inside.z()
                             << ") inside a solid can be seen from outside";
      }
    }
  }
  EXPECT_GT(buildings_with_solids, 10U)
      << "hardly any building declares a solid, so nothing would ever be hidden";
}

} // namespace
