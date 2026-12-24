#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <utility>
#include <vector>

#include "app/commander/commander_control_controller.h"
#include "game/commander/commander_presentation_trace.h"
#include "game/commander/commander_trace_json.h"
#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/session/world_digest.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/combat_actions/commander_defense_timeline.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "scene/camera.h"
#include "tools/arena/arena_presentation_clock.h"

namespace {

class CommanderPresentationTraceTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NavGrid::initialize(32, 32);
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  static auto create_commander(Engine::Core::World& world,
                               float x,
                               float z) -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    if (entity == nullptr) {
      return nullptr;
    }
    auto* transform =
        entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    auto* movement = entity->add_component<Engine::Core::MovementComponent>();
    auto* commander = entity->add_component<Engine::Core::CommanderComponent>();
    if (transform == nullptr || unit == nullptr || movement == nullptr ||
        commander == nullptr) {
      return nullptr;
    }
    unit->health = 100;
    unit->max_health = 100;
    unit->owner_id = 1;
    unit->speed = 3.0F;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    return entity;
  }
};

TEST_F(CommanderPresentationTraceTest, TraceStaysEmptyUntilItIsEnabled) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  Render::GL::Camera camera;
  controller.input().forward = true;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));

  EXPECT_FALSE(controller.presentation_trace_enabled());
  EXPECT_FALSE(controller.presentation_trace().valid);
  EXPECT_EQ(controller.presentation_trace().sequence, 0U);
}

TEST_F(CommanderPresentationTraceTest, WalkingRecordsMotorPoseVelocityAndSource) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;

  constexpr float k_dt = 1.0F / 60.0F;
  for (int frame = 0; frame < 30; ++frame) {
    controller.input().forward = true;
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }

  auto const& trace = controller.presentation_trace();
  ASSERT_TRUE(trace.valid);
  EXPECT_EQ(trace.sequence, 30U);
  EXPECT_EQ(trace.motor.displacement_source,
            Game::Commander::CommanderDisplacementSource::Walk);
  EXPECT_GT(trace.motor.requested_speed, 0.0F);
  EXPECT_GT(trace.motor.actual_velocity.length(), 0.0F);
  EXPECT_NEAR(trace.motor.dt, k_dt, 1.0e-6F);

  QVector3D const stepped = trace.motor.position - trace.motor.previous_position;
  EXPECT_NEAR(stepped.length(), trace.motor.actual_velocity.length() * k_dt, 1.0e-4F);
}

TEST_F(CommanderPresentationTraceTest, BlockedGroundIsRecordedAsBlockedNotAsMotion) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  for (int offset = -2; offset <= 2; ++offset) {
    auto const blocked =
        Game::Systems::NavGrid::world_to_grid(static_cast<float>(offset), 1.0F);
    pathfinder->set_obstacle(blocked.x, blocked.y, true);
  }

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;

  constexpr float k_dt = 1.0F / 60.0F;
  bool saw_blocked = false;
  for (int frame = 0; frame < 120; ++frame) {
    controller.input().forward = true;
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    saw_blocked = saw_blocked || controller.presentation_trace().motor.blocked;
  }

  EXPECT_TRUE(saw_blocked)
      << "a wall the commander walks into must appear in the motor trace";
}

TEST_F(CommanderPresentationTraceTest,
       OnePressAdvancesThePressAndConsumedSequenceOnce) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;

  EXPECT_EQ(controller.input_edges().primary_press_sequence, 0U);
  controller.primary_action_down();
  EXPECT_EQ(controller.input_edges().primary_press_sequence, 1U);

  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
  EXPECT_EQ(controller.input_edges().primary_consumed_sequence, 1U);
  EXPECT_EQ(controller.input_edges().primary_dropped_sequence, 0U);

  controller.primary_action_up();
  EXPECT_EQ(controller.input_edges().primary_release_sequence, 1U);
}

TEST_F(CommanderPresentationTraceTest, PressAndReleaseBetweenTicksIsRecordedAsDropped) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;

  controller.primary_action_down();
  controller.primary_action_up();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));

  auto const& edges = controller.input_edges();
  EXPECT_EQ(edges.primary_press_sequence, 1U);
  EXPECT_EQ(edges.primary_release_sequence, 1U);
  EXPECT_EQ(edges.primary_consumed_sequence + edges.primary_dropped_sequence, 1U)
      << "an edge is either consumed or dropped; it may not vanish unaccounted for";
}

TEST_F(CommanderPresentationTraceTest, DodgeAndJumpRequestsAreCountedAndResolved) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;

  controller.request_dodge();
  controller.request_jump();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));

  auto const& edges = controller.input_edges();
  EXPECT_EQ(edges.dodge_request_sequence, 1U);
  EXPECT_EQ(edges.dodge_consumed_sequence + edges.dodge_refused_sequence, 1U);
  EXPECT_EQ(edges.jump_request_sequence, 1U);
  EXPECT_EQ(edges.jump_consumed_sequence + edges.jump_refused_sequence, 1U);
}

TEST_F(CommanderPresentationTraceTest, CrossingNorthReportsOnlyThePlayersShortTurn) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;
  controller.set_view_yaw(359.0F);
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
  controller.set_view_yaw(1.0F);
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
  EXPECT_NEAR(controller.presentation_trace().input.look_delta_yaw, 2.0F, 0.01F);
}

TEST_F(CommanderPresentationTraceTest, ExhaustionReportsTheRequestedMovementOnce) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  auto* stamina = commander->add_component<Engine::Core::StaminaComponent>();
  stamina->stamina = 0.0F;
  CommanderControlController controller;
  Render::GL::Camera camera;
  controller.request_dodge();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
  EXPECT_STREQ(controller.last_refusal().action, "commander.dodge");
  EXPECT_EQ(controller.last_refusal().sequence, 1U);
  EXPECT_EQ(controller.input_edges().dodge_refused_sequence, 1U);
  controller.request_jump();
  for (int tick = 0; tick < 10; ++tick) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
  }
  EXPECT_STREQ(controller.last_refusal().action, "commander.jump");
  EXPECT_EQ(controller.last_refusal().sequence, 2U);
  EXPECT_EQ(controller.input_edges().jump_refused_sequence, 1U);
  EXPECT_FLOAT_EQ(stamina->stamina, 0.0F);
}

TEST_F(CommanderPresentationTraceTest, AJumpFromRestTakesThePressedDirection) {
  for (int fps : {30, 60, 120}) {
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, 0.0F);
    CommanderControlController controller;
    controller.set_presentation_trace_enabled(true);
    Render::GL::Camera camera;
    controller.set_view_yaw(0.0F);
    controller.input().forward = true;
    controller.request_jump();
    float const dt = 1.0F / static_cast<float>(fps);
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, dt));
    ASSERT_FALSE(controller.presentation_trace().motor.grounded);
    controller.input().forward = false;
    for (int tick = 1; tick < fps / 2; ++tick) {
      ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, dt));
    }
    auto const& pos =
        commander->get_component<Engine::Core::TransformComponent>()->position;
    EXPECT_NEAR(pos.z, 1.0F, 0.08F) << fps;
    EXPECT_NEAR(pos.x, 0.0F, 0.01F);
  }
}

TEST_F(CommanderPresentationTraceTest, CameraTraceCarriesBothTheDesiredAndResolvedEye) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;

  for (int frame = 0; frame < 10; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
  }

  auto const& shot = controller.presentation_trace().camera;
  ASSERT_TRUE(shot.valid);
  EXPECT_GT(shot.boom_unconstrained, 0.0F);
  EXPECT_GT(shot.boom_resolved, 0.0F);
  EXPECT_LE(shot.boom_resolved, shot.boom_unconstrained + 1.0e-3F)
      << "collision may only retract the boom, never extend it";
  EXPECT_NEAR(shot.boom_clear_fraction, 1.0F, 1.0e-3F)
      << "no building was registered, so nothing may report as blocking";
  EXPECT_NE(shot.eye_resolved, shot.target_resolved);
}

TEST_F(CommanderPresentationTraceTest, DisablingTheTraceClearsIt) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
  ASSERT_TRUE(controller.presentation_trace().valid);

  controller.set_presentation_trace_enabled(false);
  EXPECT_FALSE(controller.presentation_trace().valid);
  EXPECT_EQ(controller.presentation_trace().sequence, 0U);
}

TEST_F(CommanderPresentationTraceTest, EveryPressEdgeIsAccountedForDuringFlagRally) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto* commander_data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(commander_data, nullptr);
  commander_data->flag_rally_in_progress = true;
  commander_data->fpv_controlled = false;

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;

  controller.primary_action_down();
  controller.request_dodge();
  controller.request_jump();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));

  auto const& edges = controller.input_edges();
  EXPECT_EQ(edges.dodge_consumed_sequence + edges.dodge_refused_sequence, 1U)
      << "a dodge discarded while placing a rally flag must still be accounted for";
  EXPECT_EQ(edges.jump_consumed_sequence + edges.jump_refused_sequence, 1U)
      << "a jump discarded while placing a rally flag must still be accounted for";
  EXPECT_EQ(edges.primary_consumed_sequence + edges.primary_dropped_sequence, 1U)
      << "an attack discarded while placing a rally flag must still be accounted for";
}

TEST_F(CommanderPresentationTraceTest, AHeldPressSurvivesTicksTheBodyCannotAct) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.request_dodge();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  ASSERT_TRUE(controller.is_dodge_rolling())
      << "the press has to arrive while the body is refusing input";

  controller.primary_action_down();
  for (int frame = 0; frame < 3; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    ASSERT_TRUE(controller.is_dodge_rolling());
    EXPECT_EQ(controller.input_edges().primary_consumed_sequence, 0U);
    EXPECT_EQ(controller.input_edges().primary_dropped_sequence, 0U);
  }

  for (int frame = 0; frame < 60 && controller.is_dodge_rolling(); ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  ASSERT_FALSE(controller.is_dodge_rolling());
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));

  auto const& edges = controller.input_edges();
  EXPECT_EQ(edges.primary_press_sequence, 1U);
  EXPECT_EQ(edges.primary_consumed_sequence, 1U)
      << "a press held across a refusing tick is consumed once the body frees up";
  EXPECT_EQ(edges.primary_dropped_sequence, 0U);
}

TEST_F(CommanderPresentationTraceTest, AJumpPressedJustBeforeLandingIsHeldThenTaken) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(commander->add_component<Engine::Core::StaminaComponent>(), nullptr);
  auto const* data = commander->get_component<Engine::Core::CommanderComponent>();
  ASSERT_NE(data, nullptr);

  CommanderControlController controller;
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.request_jump();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  ASSERT_TRUE(data->jump_active);
  ASSERT_EQ(controller.input_edges().jump_consumed_sequence, 1U);

  controller.request_jump();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  EXPECT_EQ(controller.input_edges().jump_refused_sequence, 1U)
      << "a press early in the jump is outside the buffer and is refused at once";

  // Falling again, with a few frames left to the ground.
  auto const nearly_down = [&] {
    return data->airborne_velocity < 0.0F && data->air_clearance < 0.25F;
  };
  for (int tick = 0; tick < 200 && data->jump_active && !nearly_down(); ++tick) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  ASSERT_TRUE(data->jump_active);

  controller.request_jump();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  EXPECT_EQ(controller.input_edges().jump_consumed_sequence, 1U);
  EXPECT_EQ(controller.input_edges().jump_refused_sequence, 1U)
      << "a press just before landing is held, neither consumed nor refused yet";

  bool landed = false;
  for (int tick = 0; tick < 30 && controller.input_edges().jump_consumed_sequence < 2U;
       ++tick) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    landed = landed || !data->jump_active;
  }
  EXPECT_TRUE(landed) << "the held press must not restart the jump in the air";
  EXPECT_EQ(controller.input_edges().jump_consumed_sequence, 2U);
  EXPECT_EQ(controller.input_edges().jump_refused_sequence, 1U);
  EXPECT_EQ(controller.input_edges().jump_request_sequence, 3U);
  EXPECT_TRUE(data->jump_active);
}

TEST_F(CommanderPresentationTraceTest, ADodgePressedDuringRecoveryChainsOneRoll) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(commander->add_component<Engine::Core::StaminaComponent>(), nullptr);

  CommanderControlController controller;
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.request_dodge();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  ASSERT_EQ(controller.input_edges().dodge_consumed_sequence, 1U);

  controller.request_dodge();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  EXPECT_EQ(controller.input_edges().dodge_refused_sequence, 1U)
      << "a press at the start of the roll is outside the buffer";

  // Run on to just before the leap and its recovery are over, where a press is
  // near enough to the end to be held for it.
  const auto& timeline = Game::Systems::CombatActions::k_commander_dodge_timeline;
  const int until_nearly_free =
      static_cast<int>(std::lround(
          (timeline.roll_seconds + timeline.recovery_seconds - 0.09F) / k_dt)) -
      2;
  for (int tick = 0; tick < until_nearly_free; ++tick) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  controller.request_dodge();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  EXPECT_EQ(controller.input_edges().dodge_consumed_sequence, 1U)
      << "the press is held, not taken early";
  EXPECT_EQ(controller.input_edges().dodge_refused_sequence, 1U);

  controller.request_dodge();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  EXPECT_EQ(controller.input_edges().dodge_refused_sequence, 2U)
      << "a second press landing on the held one merges and is refused";

  for (int tick = 0; tick < 30; ++tick) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  EXPECT_EQ(controller.input_edges().dodge_consumed_sequence, 2U)
      << "a held press starts exactly one roll";
  EXPECT_EQ(controller.input_edges().dodge_request_sequence,
            controller.input_edges().dodge_consumed_sequence +
                controller.input_edges().dodge_refused_sequence);

  controller.request_dodge();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  controller.release_all_input();
  EXPECT_EQ(controller.input_edges().dodge_request_sequence,
            controller.input_edges().dodge_consumed_sequence +
                controller.input_edges().dodge_refused_sequence)
      << "a held press abandoned by releasing control is refused, not lost";
}

TEST_F(CommanderPresentationTraceTest, ATickConsumesEachEdgeAtMostOnce) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.request_dodge();
  controller.request_jump();
  for (int frame = 0; frame < 20; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }

  auto const& edges = controller.input_edges();
  EXPECT_EQ(edges.dodge_request_sequence, 1U);
  EXPECT_EQ(edges.dodge_consumed_sequence + edges.dodge_refused_sequence, 1U)
      << "the snapshot moves an edge out of the producer, so only one tick sees it";
  EXPECT_EQ(edges.jump_request_sequence, 1U);
  EXPECT_EQ(edges.jump_consumed_sequence + edges.jump_refused_sequence, 1U);
}

TEST(CommanderDisplacementSourceTest, EverySourceHasAStableName) {
  using Game::Commander::CommanderDisplacementSource;
  EXPECT_STREQ(displacement_source_name(CommanderDisplacementSource::None), "none");
  EXPECT_STREQ(displacement_source_name(CommanderDisplacementSource::Walk), "walk");
  EXPECT_STREQ(displacement_source_name(CommanderDisplacementSource::DodgeRoll),
               "dodge_roll");
  EXPECT_STREQ(displacement_source_name(CommanderDisplacementSource::DodgeRecover),
               "dodge_recover");
  EXPECT_STREQ(displacement_source_name(CommanderDisplacementSource::StrikeLunge),
               "strike_lunge");
  EXPECT_STREQ(displacement_source_name(CommanderDisplacementSource::VanguardRush),
               "vanguard_rush");
  EXPECT_STREQ(displacement_source_name(CommanderDisplacementSource::BodySeparation),
               "body_separation");
  EXPECT_STREQ(displacement_source_name(CommanderDisplacementSource::JumpRecovery),
               "jump_recovery");
  EXPECT_STREQ(displacement_source_name(CommanderDisplacementSource::Airborne),
               "airborne");
  EXPECT_STREQ(displacement_source_name(CommanderDisplacementSource::Ride), "ride");
}

TEST_F(CommanderPresentationTraceTest, FractionalCameraPreviewsPreserveTickAimAndPose) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  const auto id = commander->get_id();
  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;
  constexpr float dt = 1.0F / 60.0F;
  controller.input().forward = true;
  for (int tick = 0; tick < 30; ++tick) {
    ASSERT_TRUE(controller.update(world, id, 1, camera, dt));
  }
  const auto eye = controller.camera_trace().eye_resolved;
  const auto pose = controller.presentation_pose();
  controller.preview_camera(world, id, camera, 0.25F * dt);
  auto const preview = controller.preview_camera(world, id, camera, 0.5F * dt);
  ASSERT_TRUE(preview.has_value());
  EXPECT_GT(preview->position.z, pose.position.z);
  EXPECT_FLOAT_EQ(preview->position.z,
                  controller.presentation_trace().camera.commander_position.z());
  auto const& trace = controller.presentation_trace();
  EXPECT_EQ(trace.sequence, 30U);
  EXPECT_NEAR(trace.motor.presentation_alpha, 1.5F, 0.0001F);
  EXPECT_TRUE(trace.motor.presentation_extrapolated);
  EXPECT_EQ(controller.camera_trace().eye_resolved, eye);
  EXPECT_FLOAT_EQ(controller.presentation_pose().position.z, pose.position.z);
  ASSERT_TRUE(controller.update(world, id, 1, camera, dt));
  EXPECT_EQ(trace.sequence, 31U);
  EXPECT_NEAR(trace.motor.presentation_alpha, 1.0F, 0.0001F);
}

TEST_F(CommanderPresentationTraceTest, PresentationRatesPreserveEveryControllerTick) {
  // Nine seconds of rpg_locomotion_hitch, with a tap during each gait.
  constexpr std::uint64_t duration = 540;
  constexpr std::array<std::pair<std::uint64_t, float>, 4> hitches{
      {{72, 33.0F}, {180, 50.0F}, {300, 100.0F}, {408, 100.0F}}};
  constexpr float dt = 1.0F / Arena::Batch::k_simulation_hz;
  std::vector<QJsonObject> baseline;
  std::uint64_t digest = 0;
  for (int const fps : {60, 30, 72, 100, 120, 144, 165}) {
    SCOPED_TRACE(fps);
    Engine::Core::World world;
    Game::Systems::NavGrid::initialize(128, 128);
    auto* commander = create_commander(world, 0.0F, -6.0F);
    ASSERT_NE(commander, nullptr);
    auto const id = commander->get_id();
    CommanderControlController controller;
    controller.set_presentation_trace_enabled(true);
    Render::GL::Camera camera;
    Arena::Batch::PresentationClock schedule(fps);
    std::size_t hitch = 0;
    std::uint64_t tick = 0;
    for (int frame = 0; frame < 10 * fps && tick < duration; ++frame) {
      float delay = 0.0F;
      if (hitch < hitches.size() && tick >= hitches[hitch].first) {
        delay = hitches[hitch++].second;
      }
      const auto sample = schedule.advance(delay);
      while (tick < duration && tick < sample.through_tick) {
        ++tick;
        ASSERT_TRUE(controller.update(world, id, 1, camera, dt));
        world.update(dt);
        auto const trace =
            Game::Commander::commander_trace_json(controller.presentation_trace());
        // Compare exactly the payload Arena writes to commander_ticks.jsonl.
        QJsonObject simulation;
        for (auto const& key : {QStringLiteral("input"),
                                QStringLiteral("motor"),
                                QStringLiteral("combat")}) {
          simulation.insert(key, trace.value(key));
        }
        if (fps == 60) {
          baseline.push_back(simulation);
        } else {
          ASSERT_EQ(simulation, baseline.at(tick - 1)) << "tick " << tick;
        }
        auto& move = controller.input();
        move.forward = tick >= 18 && tick < 264;
        move.run = tick >= 132 && tick < 264;
        move.backward = tick >= 264 && tick < 372;
        move.right = tick >= 372 && tick < 480;
        if (tick == 57 || tick == 171 || tick == 303 || tick == 411) {
          controller.primary_action_down();
        }
        if (tick == 60 || tick == 174 || tick == 306 || tick == 414) {
          controller.primary_action_up();
        }
      }
      if (tick > 0 && tick < duration && sample.residual_seconds > 0.0) {
        controller.preview_camera(
            world, id, camera, static_cast<float>(sample.residual_seconds));
        ASSERT_TRUE(controller.presentation_trace().camera.valid);
      }
    }
    ASSERT_EQ(tick, duration);
    EXPECT_EQ(hitch, hitches.size());
    EXPECT_EQ(controller.input_edges().primary_consumed_sequence, 4U);
    if (fps == 60) {
      digest = Game::Session::world_digest(world);
      ASSERT_NE(digest, 0U);
    }
    EXPECT_EQ(Game::Session::world_digest(world), digest);
  }
}

} // namespace
