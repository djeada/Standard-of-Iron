#include <QVector3D>

#include <array>
#include <gtest/gtest.h>
#include <vector>

#include "render/frame/camera_visibility.h"
#include "render/frame/seen_effects.h"
#include "scene/camera.h"

namespace {

using Render::LocalLight;
using Render::MistVolume;
using Render::GL::CameraVisibility;

// Looks along +z from ten metres up.
class SeenEffects : public ::testing::Test {
protected:
  void SetUp() override {
    camera.set_perspective(45.0F, 1.0F, 0.1F, 400.0F);
    camera.look_at({0.0F, 10.0F, 0.0F}, {0.0F, 0.0F, 40.0F}, {0.0F, 1.0F, 0.0F});
  }

  [[nodiscard]] auto shows(const MistVolume& bank) const -> bool {
    return !Render::GL::mist_in_view({bank}, CameraVisibility(&camera)).empty();
  }

  Render::GL::Camera camera;
};

} // namespace

TEST_F(SeenEffects, OnlyBanksThatReachIntoThePictureAreWorkedOut) {
  EXPECT_TRUE(shows({.start = {-3.0F, 0.0F, 40.0F}, .end = {3.0F, 0.0F, 40.0F}}));
  EXPECT_FALSE(shows({.start = {-3.0F, 0.0F, -80.0F}, .end = {3.0F, 0.0F, -80.0F}}));
  EXPECT_FALSE(shows({.start = {200.0F, 0.0F, 0.0F}, .end = {200.0F, 0.0F, 40.0F}}));
}

TEST_F(SeenEffects, ARiverThatCrossesThePictureIsSeenEvenIfItsEndsAreNot) {
  EXPECT_TRUE(shows({.start = {-300.0F, 0.0F, 60.0F}, .end = {300.0F, 0.0F, 60.0F}}));
  EXPECT_TRUE(shows({.start = {0.0F, 0.0F, -300.0F}, .end = {0.0F, 0.0F, 300.0F}}));
}

TEST_F(SeenEffects, ABankCountsAsFarAsItsRaggedEdgeReaches) {
  // The edge of the picture is about 25 m to the side here.
  const QVector3D beside(48.0F, 0.0F, 60.0F);
  MistVolume cloud{.start = beside, .end = beside, .radius = 2.0F};
  EXPECT_FALSE(shows(cloud));
  cloud.kind = MistVolume::Kind::Miasma;
  cloud.radius = 14.0F;
  EXPECT_TRUE(shows(cloud));
}

TEST_F(SeenEffects, ALightGoesOutOnlyWhenNothingItReachesIsInView) {
  std::array<LocalLight, 3> lights{};
  lights[0].position = {0.0F, 1.0F, 30.0F};
  lights[1].position = {0.0F, 1.0F, -60.0F};
  // Outside the picture, but it still shines into it.
  lights[2].position = {17.0F, 1.0F, 30.0F};
  Render::GL::put_out_unseen(lights, CameraVisibility(&camera));
  EXPECT_FLOAT_EQ(lights[0].intensity, 1.0F);
  EXPECT_FLOAT_EQ(lights[1].intensity, 0.0F);
  EXPECT_FLOAT_EQ(lights[2].intensity, 1.0F);
}
