#include <gtest/gtest.h>

#include "app/commander/commander_finishing_blow.h"
#include "game/accessibility/motion_settings.h"
#include "game/core/component_commander.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "scene/camera.h"

using App::Core::CommanderFinishingBlow;

namespace {

constexpr float k_frame = 1.0F / 60.0F;

class CommanderFinishingBlowTest : public ::testing::Test {
protected:
  void SetUp() override {
    commander = world.create_entity();
    ASSERT_NE(commander, nullptr);
    commander->add_component<Engine::Core::TransformComponent>();
    hits = commander->add_component<Engine::Core::RpgCommanderTargetComponent>();
    ASSERT_NE(hits, nullptr);
    foe = world.create_entity();
    ASSERT_NE(foe, nullptr);
    foe->add_component<Engine::Core::UnitComponent>();
    foe->add_component<Engine::Core::CommanderComponent>();
    body = foe->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 1.5F);
    ASSERT_NE(body, nullptr);
    camera.look_at({0.0F, 1.0F, -2.0F}, {0.0F, 1.0F, 0.0F}, {0.0F, 1.0F, 0.0F});
  }

  void follow(float dt = k_frame) {
    blow.follow(world, commander->get_id(), camera, dt);
  }

  void kill(Engine::Core::Entity* target) {
    hits->confirm_contact(target->get_id(), hits->k_no_soldier_slot, true, false);
    follow();
  }

  Game::Session::SessionContext session;
  Game::Session::ScopedSession scope{session};
  Engine::Core::World& world{session.world()};
  Engine::Core::Entity* commander{};
  Engine::Core::Entity* foe{};
  Engine::Core::TransformComponent* body{};
  Engine::Core::RpgCommanderTargetComponent* hits{};
  Render::GL::Camera camera;
  CommanderFinishingBlow blow;
};

} // namespace

TEST_F(CommanderFinishingBlowTest, AnOrdinaryKillLeavesTimeAlone) {
  follow();
  auto* soldier = world.create_entity();
  ASSERT_NE(soldier, nullptr);
  soldier->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 1.0F);
  kill(soldier);
  EXPECT_FALSE(blow.active());
  EXPECT_FLOAT_EQ(blow.time_scale(), 1.0F);
  EXPECT_FLOAT_EQ(blow.shot().presence, 0.0F);
}

TEST_F(CommanderFinishingBlowTest, AHitRecordFromBeforeHeTookTheReinsIsOldNews) {
  kill(foe);
  EXPECT_FALSE(blow.active());
}

TEST_F(CommanderFinishingBlowTest, DistantAndOffscreenKillsCannotPlayLater) {
  follow();
  body->position.z = 14.0F;
  kill(foe);
  EXPECT_FLOAT_EQ(blow.time_scale(), 1.0F);
  body->position.z = -3.0F;
  kill(foe);
  EXPECT_FALSE(blow.active());
  body->position.z = 1.5F;
  follow();
  EXPECT_FALSE(blow.active());
  kill(foe);
  EXPECT_TRUE(blow.active());
}

TEST_F(CommanderFinishingBlowTest, LookingAwayReleasesTheFieldImmediately) {
  follow();
  kill(foe);
  follow(0.20F);
  ASSERT_TRUE(blow.active());
  camera.look_at({0.0F, 1.0F, -2.0F}, {0.0F, 1.0F, -3.0F}, {0.0F, 1.0F, 0.0F});
  follow();
  EXPECT_FLOAT_EQ(blow.time_scale(), 1.0F);
  EXPECT_FLOAT_EQ(blow.shot().presence, 0.0F);
}

TEST_F(CommanderFinishingBlowTest, TheShotNeverTakesOverTheBowSight) {
  follow();
  auto* aim = commander->add_component<Engine::Core::RpgCommanderAimComponent>();
  ASSERT_NE(aim, nullptr);
  aim->stance = Engine::Core::FpvWeaponStance::Bow;
  kill(foe);
  EXPECT_FALSE(blow.active());
  aim->stance = Engine::Core::FpvWeaponStance::Melee;
  follow();
  EXPECT_FALSE(blow.active());
}

TEST_F(CommanderFinishingBlowTest, NoCameraMotionMeansNoSlowdown) {
  namespace Motion = Game::Accessibility::MotionSettings;
  follow();
  float const before = Motion::camera_motion_scale();
  Motion::set_camera_motion_scale(0.0F);
  kill(foe);
  Motion::set_camera_motion_scale(before);
  EXPECT_FALSE(blow.active());
  follow();
  EXPECT_FALSE(blow.active());
}

TEST_F(CommanderFinishingBlowTest, AFelledChampionSlowsTheFieldAndLetsItGoAgain) {
  follow();
  kill(foe);
  ASSERT_TRUE(blow.active());
  EXPECT_FLOAT_EQ(blow.time_scale(), CommanderFinishingBlow::k_slowest);
  EXPECT_FLOAT_EQ(blow.shot().presence, 0.0F);
  auto const impact = blow.shot().focus;
  EXPECT_FLOAT_EQ(impact.z(), 1.5F);
  body->position.z = 9.0F;
  follow(0.08F);
  EXPECT_GT(blow.shot().presence, 0.0F);
  EXPECT_LT(blow.shot().presence, 1.0F);
  follow(0.10F);
  EXPECT_EQ(blow.shot().focus, impact);
  EXPECT_FLOAT_EQ(blow.shot().presence, 1.0F);

  float previous_scale = blow.time_scale();
  float previous_presence = blow.shot().presence;
  for (float t = 0.0F; t < CommanderFinishingBlow::k_duration_seconds; t += k_frame) {
    follow();
    EXPECT_GE(blow.time_scale(), previous_scale);
    EXPECT_LE(blow.shot().presence, previous_presence);
    EXPECT_LT(blow.time_scale() - previous_scale, 0.06F) << "time must not jump";
    previous_scale = blow.time_scale();
    previous_presence = blow.shot().presence;
  }
  EXPECT_FALSE(blow.active()) << "one kill is one moment";
  EXPECT_FLOAT_EQ(blow.time_scale(), 1.0F);
  EXPECT_FLOAT_EQ(blow.shot().presence, 0.0F);
}

TEST_F(CommanderFinishingBlowTest, LeavingTheFieldEndsIt) {
  follow();
  kill(foe);
  ASSERT_TRUE(blow.active());
  blow.reset();
  EXPECT_FLOAT_EQ(blow.time_scale(), 1.0F);
  follow();
  EXPECT_FALSE(blow.active());
}
