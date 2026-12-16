#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "render/entity/registry.h"
#include "render/equipment/equipment_submit.h"
#include "render/equipment/horse/armor/champion_renderer.h"
#include "render/equipment/horse/armor/crupper_renderer.h"
#include "render/equipment/horse/armor/leather_barding_renderer.h"
#include "render/equipment/horse/armor/scale_barding_renderer.h"
#include "render/equipment/horse/decorations/saddle_bag_renderer.h"
#include "render/equipment/horse/i_horse_equipment_renderer.h"
#include "render/equipment/horse/tack/blanket_renderer.h"
#include "render/equipment/horse/tack/bridle_renderer.h"
#include "render/equipment/horse/tack/reins_renderer.h"
#include "render/geom/mesh.h"

using namespace Render::GL;

namespace {

using MockSubmitter = EquipmentBatch;
using CapturingSubmitter = EquipmentBatch;

inline int mesh_count_of(const EquipmentBatch& b) {
  return static_cast<int>(b.meshes.size());
}
inline int cylinder_count_of(const EquipmentBatch& b) {
  return static_cast<int>(b.cylinders.size());
}
inline int archetype_count_of(const EquipmentBatch& b) {
  return static_cast<int>(b.archetypes.size());
}

} // namespace

class HorseEquipmentRenderersTest : public ::testing::Test {
protected:
  void SetUp() override {
    ctx.model.setToIdentity();
    ctx.entity = nullptr;

    frames.back_center.origin = QVector3D(0.0F, 1.0F, 0.0F);
    frames.back_center.right = QVector3D(1.0F, 0.0F, 0.0F);
    frames.back_center.up = QVector3D(0.0F, 1.0F, 0.0F);
    frames.back_center.forward = QVector3D(0.0F, 0.0F, 1.0F);

    frames.head.origin = QVector3D(0.0F, 1.5F, 1.0F);
    frames.head.right = QVector3D(1.0F, 0.0F, 0.0F);
    frames.head.up = QVector3D(0.0F, 1.0F, 0.0F);
    frames.head.forward = QVector3D(0.0F, 0.0F, 1.0F);

    frames.muzzle.origin = QVector3D(0.0F, 1.4F, 1.2F);
    frames.muzzle.right = QVector3D(1.0F, 0.0F, 0.0F);
    frames.muzzle.up = QVector3D(0.0F, 1.0F, 0.0F);
    frames.muzzle.forward = QVector3D(0.0F, 0.0F, 1.0F);

    frames.chest.origin = QVector3D(0.0F, 0.9F, 0.5F);
    frames.chest.right = QVector3D(1.0F, 0.0F, 0.0F);
    frames.chest.up = QVector3D(0.0F, 1.0F, 0.0F);
    frames.chest.forward = QVector3D(0.0F, 0.0F, 1.0F);

    frames.barrel.origin = QVector3D(0.0F, 0.8F, 0.0F);
    frames.barrel.right = QVector3D(1.0F, 0.0F, 0.0F);
    frames.barrel.up = QVector3D(0.0F, 1.0F, 0.0F);
    frames.barrel.forward = QVector3D(0.0F, 0.0F, 1.0F);

    frames.rump.origin = QVector3D(0.0F, 0.9F, -0.5F);
    frames.rump.right = QVector3D(1.0F, 0.0F, 0.0F);
    frames.rump.up = QVector3D(0.0F, 1.0F, 0.0F);
    frames.rump.forward = QVector3D(0.0F, 0.0F, 1.0F);

    frames.tail_base.origin = QVector3D(0.0F, 1.0F, -0.8F);
    frames.tail_base.right = QVector3D(1.0F, 0.0F, 0.0F);
    frames.tail_base.up = QVector3D(0.0F, 1.0F, 0.0F);
    frames.tail_base.forward = QVector3D(0.0F, 0.0F, 1.0F);

    variant.saddle_color = QVector3D(0.6F, 0.4F, 0.2F);
    variant.blanket_color = QVector3D(0.8F, 0.1F, 0.1F);
    variant.tack_color = QVector3D(0.3F, 0.2F, 0.1F);

    anim.time = 0.0F;
    anim.phase = 0.0F;
    anim.bob = 0.0F;
    anim.movement_state = Render::Creature::MovementAnimationState::Idle;
    anim.rider_intensity = 0.0F;
  }

  DrawContext ctx;
  HorseBodyFrames frames;
  HorseVariant variant;
  HorseAnimationContext anim;
};

TEST_F(HorseEquipmentRenderersTest, BridleRendererUsesArchetypePath) {
  BridleRenderer const renderer;
  EquipmentBatch batch;

  renderer.render(ctx, frames, variant, anim, batch);

  EXPECT_EQ(cylinder_count_of(batch), 0);
  EXPECT_EQ(mesh_count_of(batch), 0);
  ASSERT_EQ(archetype_count_of(batch), 1);

  MockSubmitter submitter;
  BatchSubmitterAdapter adapter(submitter);
  submit_equipment_batch(batch, adapter);

  EXPECT_EQ(cylinder_count_of(submitter), 0);
  EXPECT_EQ(mesh_count_of(submitter), 5);
}

TEST_F(HorseEquipmentRenderersTest, BlanketCurvesAcrossTheBackAndFallsBelowBothFlanks) {
  BlanketRenderer const renderer;
  EquipmentBatch batch;

  renderer.render(ctx, frames, variant, anim, batch);

  EXPECT_EQ(mesh_count_of(batch), 0);
  ASSERT_EQ(archetype_count_of(batch), 1);

  MockSubmitter submitter;
  BatchSubmitterAdapter adapter(submitter);
  submit_equipment_batch(batch, adapter);

  ASSERT_EQ(mesh_count_of(submitter), 1);
  auto const& cloth = submitter.meshes.front();
  ASSERT_NE(cloth.mesh, nullptr);
  bool left_hem = false;
  bool right_hem = false;
  bool spine = false;
  for (auto const& v : cloth.mesh->get_vertices()) {
    auto const& p = v.position;
    auto const local =
        cloth.model.map(QVector3D(p[0], p[1], p[2])) - frames.back_center.origin;
    EXPECT_LT(std::abs(local.x()), 0.36F);
    EXPECT_LT(std::abs(local.z()), 0.43F);
    left_hem |= local.x() < -0.25F && local.y() < -0.40F;
    right_hem |= local.x() > 0.25F && local.y() < -0.40F;
    spine |= std::abs(local.x()) < 0.02F && std::abs(local.y()) < 0.04F;
  }
  EXPECT_TRUE(left_hem);
  EXPECT_TRUE(right_hem);
  EXPECT_TRUE(spine);
}

TEST_F(HorseEquipmentRenderersTest, ReinsRendererUsesArchetypePath) {
  ReinsRenderer const renderer;
  EquipmentBatch batch;

  renderer.render(ctx, frames, variant, anim, batch);

  EXPECT_EQ(cylinder_count_of(batch), 0);
  EXPECT_EQ(mesh_count_of(batch), 0);
  ASSERT_EQ(archetype_count_of(batch), 1);

  MockSubmitter submitter;
  BatchSubmitterAdapter adapter(submitter);
  submit_equipment_batch(batch, adapter);

  EXPECT_EQ(cylinder_count_of(submitter), 0);
  EXPECT_EQ(mesh_count_of(submitter), 2);
}

TEST_F(HorseEquipmentRenderersTest, ReinsRendererRespectsModelTransform) {
  EquipmentBatch batch;

  ctx.model.translate(2.0F, 1.0F, -3.0F);

  ReinsRenderer const renderer;
  renderer.render(ctx, frames, variant, anim, batch);

  ASSERT_FALSE(batch.archetypes.empty());

  QVector3D const expected_world = ctx.model.map(frames.back_center.origin);

  QVector3D const actual = batch.archetypes.front().world.column(3).toVector3D();
  EXPECT_NEAR(actual.x(), expected_world.x(), 1e-4F);
  EXPECT_NEAR(actual.y(), expected_world.y(), 1e-4F);
  EXPECT_NEAR(actual.z(), expected_world.z(), 1e-4F);
}

TEST_F(HorseEquipmentRenderersTest, ReinsRunFromTheRiderToBothSidesOfTheMuzzle) {
  EquipmentBatch batch;
  ReinsRenderer const renderer;

  renderer.render(ctx, frames, variant, anim, batch);
  ASSERT_EQ(archetype_count_of(batch), 1);

  const auto& draws =
      batch.archetypes.front()
          .archetype->lods[static_cast<std::size_t>(RenderArchetypeLod::Full)]
          .draws;
  ASSERT_EQ(draws.size(), 2U);
  bool left = false;
  bool right = false;
  for (auto const& draw : draws) {
    ASSERT_NE(draw.mesh, nullptr);
    bool reaches_hand = false;
    bool reaches_muzzle = false;
    for (auto const& vertex : draw.mesh->get_vertices()) {
      auto const& p = vertex.position;
      auto const local = draw.local_model.map(QVector3D(p[0], p[1], p[2]));
      if (vertex.tex_coord[1] == 0.0F) {
        reaches_hand |= local.y() > 0.15F && local.z() < 0.40F;
      }
      if (vertex.tex_coord[1] == 1.0F) {
        reaches_muzzle |= local.z() > 1.25F;
        left |= local.x() < -0.07F;
        right |= local.x() > 0.07F;
      }
    }
    EXPECT_TRUE(reaches_hand);
    EXPECT_TRUE(reaches_muzzle);
  }
  EXPECT_TRUE(left);
  EXPECT_TRUE(right);
}

TEST_F(HorseEquipmentRenderersTest, ScaleBardingRendererProducesMeshes) {
  ScaleBardingRenderer const renderer;
  EquipmentBatch batch;

  renderer.render(ctx, frames, variant, anim, batch);

  EXPECT_EQ(mesh_count_of(batch), 0);
  EXPECT_EQ(archetype_count_of(batch), 3);
}

TEST_F(HorseEquipmentRenderersTest, LeatherBardingRendererProducesMeshes) {
  LeatherBardingRenderer const renderer;
  EquipmentBatch batch;

  renderer.render(ctx, frames, variant, anim, batch);

  EXPECT_EQ(mesh_count_of(batch), 0);
  EXPECT_EQ(archetype_count_of(batch), 2);
}

TEST_F(HorseEquipmentRenderersTest, ChampionRendererProducesMeshes) {
  ChampionRenderer const renderer;
  EquipmentBatch batch;

  renderer.render(ctx, frames, variant, anim, batch);

  EXPECT_EQ(mesh_count_of(batch), 0);
  EXPECT_EQ(archetype_count_of(batch), 1);
}

TEST_F(HorseEquipmentRenderersTest, CrupperRendererProducesMeshes) {
  CrupperRenderer const renderer;
  EquipmentBatch batch;

  renderer.render(ctx, frames, variant, anim, batch);

  EXPECT_EQ(mesh_count_of(batch), 0);
  EXPECT_EQ(archetype_count_of(batch), 1);
}

TEST_F(HorseEquipmentRenderersTest, SaddleBagRendererUsesArchetypePath) {
  SaddleBagRenderer const renderer;
  EquipmentBatch batch;

  renderer.render(ctx, frames, variant, anim, batch);

  EXPECT_EQ(cylinder_count_of(batch), 0);
  EXPECT_EQ(mesh_count_of(batch), 0);
  ASSERT_EQ(archetype_count_of(batch), 1);

  MockSubmitter submitter;
  BatchSubmitterAdapter adapter(submitter);
  submit_equipment_batch(batch, adapter);

  EXPECT_EQ(cylinder_count_of(submitter), 0);
  EXPECT_EQ(mesh_count_of(submitter), 4);
}
