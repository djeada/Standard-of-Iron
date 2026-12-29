#include <QVector3D>

#include <array>
#include <cstddef>
#include <gtest/gtest.h>

#include "render/backend/water_wakes.h"
#include "render/frame/draw_queue.h"
#include "render/frame/submitter.h"
#include "render/frame/vessel_wake.h"

namespace {

using Render::GL::VesselWake;
using Render::GL::BackendPipelines::WaterWakes;

TEST(VesselWash, ACoastingHullStirsWaterButRestingBladesDoNot) {
  EXPECT_FLOAT_EQ(VesselWake::strength(0.0F), 0.0F);
  EXPECT_LT(VesselWake::strength(0.5F), VesselWake::strength(2.0F));
  EXPECT_FLOAT_EQ(VesselWake::strength(7.0F), 1.0F);
  VesselWake wake;
  wake.dip(0, {2.0F, -0.3F, 4.0F}, -0.4F, 1.0F);
  wake.dip(1, {2.0F, -0.5F, 4.0F}, -0.4F, 0.0F);
  wake.dip(2, {2.0F, -0.43F, 4.0F}, -0.4F, 1.0F);
  wake.dip(3, {2.0F, -0.5F, 4.0F}, -0.4F, 1.0F);
  EXPECT_FLOAT_EQ(wake.blades[0].z(), 0.0F);
  EXPECT_FLOAT_EQ(wake.blades[1].z(), 0.0F);
  EXPECT_NEAR(wake.blades[2].z(), 0.4F, 0.0001F);
  EXPECT_FLOAT_EQ(wake.blades[3].z(), 1.0F);
}

TEST(VesselWash, RipplesStayAtTheLastWetPositionAsTheBoatTurns) {
  WaterWakes water;
  std::array<VesselWake, 1> boats{};
  auto& boat = boats.front();
  boat.owner = 17;
  boat.hull = {0.0F, 2.0F, 0.0F, 1.0F};
  boat.dip(0, {2.0F, -0.55F, 4.0F}, -0.4F, 1.0F);
  auto data = water.update(boats, 3.0F);
  ASSERT_EQ(data.size(), 6U);
  EXPECT_FLOAT_EQ(data[2].z(), 1.0F);
  EXPECT_FLOAT_EQ(data[2].w(), 0.0F);
  boat.hull = {1.0F, 2.0F, 1.0F, 0.0F};
  boat.dip(0, {3.0F, -0.1F, 2.0F}, -0.4F, 1.0F);
  data = water.update(boats, 3.3F);
  EXPECT_EQ(data[0], boat.hull);
  EXPECT_FLOAT_EQ(data[2].x(), 2.0F);
  EXPECT_FLOAT_EQ(data[2].y(), 4.0F);
  EXPECT_GT(data[2].w(), 0.0F);
  EXPECT_LT(data[2].w(), 1.0F);
  EXPECT_FLOAT_EQ(water.update(boats, 3.7F)[2].z(), 0.0F);
}

TEST(VesselWash, ClearsBetweenBoatsAndFramesAndBoundsTheUniformUpload) {
  Render::GL::DrawQueue queue;
  Render::GL::QueueSubmitter out(&queue);
  WaterWakes water;
  VesselWake boat;
  boat.owner = 12;
  boat.dip(0, {-1.0F, -0.3F, 1.0F}, 0.0F, 1.0F);
  for (std::size_t i = 0; i < VesselWake::k_limit + 1U; ++i) {
    out.vessel_wake(boat);
  }
  EXPECT_EQ(water.update(queue.wakes(), 0.0F).size(), 24U);
  queue.clear();
  ASSERT_TRUE(queue.wakes().empty());
  boat.owner = 13;
  boat.blades = {};
  out.vessel_wake(boat);
  EXPECT_FLOAT_EQ(water.update(queue.wakes(), 0.1F)[2].z(), 0.0F);
}

} // namespace
