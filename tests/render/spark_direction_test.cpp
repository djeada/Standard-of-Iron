#include <QVector3D>

#include <cmath>
#include <gtest/gtest.h>

#include "render/backend/spark_orientation.h"
#include "render/frame/draw_queue.h"
#include "render/frame/effects_submitter.h"

namespace {

using Render::GL::DrawQueue;
using Render::GL::EffectBatchCmd;
using Render::GL::EffectBatchCmdIndex;
using Render::GL::EffectsSubmitter;
using Render::GL::BackendPipelines::facing_matrix;
using Render::GL::BackendPipelines::k_spark_across_squash;
using Render::GL::BackendPipelines::k_spark_along_stretch;
using Render::GL::BackendPipelines::spark_model_matrix;

auto only_effect(DrawQueue& queue) -> EffectBatchCmd {
  EXPECT_EQ(queue.size(), 1U);
  queue.sort_for_batching();
  return std::get<EffectBatchCmdIndex>(queue.get_sorted(0));
}

} // namespace

TEST(SparkDirection, DelayedSparksStartAtContactAndNeverBefore) {
  DrawQueue queue;
  EffectsSubmitter submitter;
  submitter.metal_spark(&queue, {}, {1.0F, 0.8F, 0.5F}, 0.2F, 0.9F, -0.02F);
  EXPECT_EQ(queue.size(), 0U);
  submitter.metal_spark(&queue, {}, {1.0F, 0.8F, 0.5F}, 0.2F, 0.9F, 0.0F);
  EXPECT_FLOAT_EQ(only_effect(queue).time, 0.0F);
}

TEST(SparkDirection, ASparkWithNothingBehindItStaysIsotropic) {
  DrawQueue queue;
  EffectsSubmitter submitter;
  submitter.metal_spark(&queue,
                        QVector3D(1.0F, 2.0F, 3.0F),
                        QVector3D(1.0F, 1.0F, 1.0F),
                        0.2F,
                        2.0F,
                        0.05F);

  EXPECT_EQ(only_effect(queue).direction, QVector3D(0.0F, 0.0F, 0.0F));

  QMatrix4x4 const model =
      spark_model_matrix(QVector3D(1.0F, 2.0F, 3.0F), 0.2F, QVector3D());

  EXPECT_NEAR(
      model.map(QVector3D(1.0F, 0.0F, 0.0F)).distanceToPoint(model.map(QVector3D())),
      0.2F,
      1.0e-5F);
  EXPECT_NEAR(
      model.map(QVector3D(0.0F, 1.0F, 0.0F)).distanceToPoint(model.map(QVector3D())),
      0.2F,
      1.0e-5F);
}

// combat_dust.vert works out where chips fall in metres of the world and takes that
// back through these axes, which it may only do while they are square to each other.
TEST(SparkDirection, WhatFliesLooseIsLaidAlongItsWayAndNotSquashed) {
  for (auto const& way : {QVector3D(0.85F, 0.22F, 0.55F).normalized(),
                          QVector3D(0.0F, 1.0F, 0.0F),
                          QVector3D(-1.0F, 0.0F, 0.0F)}) {
    auto const model = facing_matrix({1.0F, 2.0F, 3.0F}, way);
    EXPECT_LT(model.mapVector({1.0F, 0.0F, 0.0F}).distanceToPoint(way), 1.0e-5F);
    for (int axis = 0; axis < 3; ++axis) {
      auto const one = model.column(axis).toVector3D();
      auto const next = model.column((axis + 1) % 3).toVector3D();
      EXPECT_NEAR(one.length(), 1.0F, 1.0e-5F);
      EXPECT_NEAR(QVector3D::dotProduct(one, next), 0.0F, 1.0e-5F);
    }
  }
}

TEST(SparkDirection, TheBurstIsCarriedOntoTheCommand) {
  DrawQueue queue;
  EffectsSubmitter submitter;
  QVector3D const travel(0.0F, 0.0F, -1.0F);
  submitter.metal_spark(
      &queue, QVector3D(), QVector3D(1.0F, 0.8F, 0.4F), 0.1F, 2.0F, 0.0F, travel);

  EXPECT_EQ(only_effect(queue).direction, travel);
}

TEST(SparkDirection, TheFanIsLaidAlongTheBlowAndSqueezedAcrossIt) {
  float const radius = 0.5F;
  QVector3D const travel(3.0F, 0.0F, 4.0F);
  QMatrix4x4 const model =
      spark_model_matrix(QVector3D(2.0F, 1.0F, 0.0F), radius, travel);

  QVector3D const origin = model.map(QVector3D());
  EXPECT_NEAR(origin.distanceToPoint(QVector3D(2.0F, 1.0F, 0.0F)), 0.0F, 1.0e-5F);

  QVector3D const along = model.map(QVector3D(1.0F, 0.0F, 0.0F)) - origin;
  EXPECT_NEAR(along.length(), radius * k_spark_along_stretch, 1.0e-5F);
  EXPECT_NEAR(
      QVector3D::dotProduct(along.normalized(), travel.normalized()), 1.0F, 1.0e-5F);

  QVector3D const across = model.map(QVector3D(0.0F, 0.0F, 1.0F)) - origin;
  EXPECT_NEAR(across.length(), radius * k_spark_across_squash, 1.0e-5F);
  EXPECT_LT(across.length(), along.length());
}

TEST(SparkDirection, AStraightUpBlowStillProducesAFiniteBasis) {
  QMatrix4x4 const model =
      spark_model_matrix(QVector3D(), 0.3F, QVector3D(0.0F, 1.0F, 0.0F));

  QVector3D const origin = model.map(QVector3D());
  QVector3D const along = model.map(QVector3D(1.0F, 0.0F, 0.0F)) - origin;
  QVector3D const across = model.map(QVector3D(0.0F, 0.0F, 1.0F)) - origin;

  ASSERT_TRUE(std::isfinite(along.x()) && std::isfinite(along.y()) &&
              std::isfinite(along.z()));
  ASSERT_TRUE(std::isfinite(across.x()) && std::isfinite(across.y()) &&
              std::isfinite(across.z()));
  EXPECT_NEAR(along.normalized().y(), 1.0F, 1.0e-5F);
  EXPECT_NEAR(
      QVector3D::dotProduct(along.normalized(), across.normalized()), 0.0F, 1.0e-5F);
}
