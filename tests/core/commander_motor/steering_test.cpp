#include "game/commander/commander_locomotion.h"
#include "game/commander/commander_motor.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/camera_obstruction.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/terrain_alignment_system.h"
#include "game/systems/render_effects_frame.h"
#include "game/systems/rigid_bodies.h"
#include "tests/core/commander_motor/fixture.h"

namespace TestSupport::Commander {

TEST_F(CommanderMotorTest, LookingAroundWhileIdleDoesNotSpinTheBody) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  CommanderControlController controller;
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.set_view_yaw(0.0F);
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  float const resting_yaw = transform->rotation.y;

  for (int frame = 0; frame < 10; ++frame) {
    controller.mouse_move(10.0, 0.0);
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  EXPECT_NEAR(transform->rotation.y, resting_yaw, 0.01F)
      << "a glance of " << controller.view_yaw()
      << " degrees moved the body; the commander should stand still and look";

  for (int frame = 0; frame < 20; ++frame) {
    controller.mouse_move(20.0, 0.0);
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }

  EXPECT_GT(std::abs(controller.view_yaw() - resting_yaw), 80.0F);
  EXPECT_NEAR(transform->rotation.y, resting_yaw, 0.01F)
      << "free camera orbit must not rotate the idle body, even after a wide sweep";

  for (int frame = 0; frame < 60; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  EXPECT_NEAR(transform->rotation.y, resting_yaw, 0.01F)
      << "idle facing must remain planted after the camera stops";
}

TEST_F(CommanderMotorTest, AnAttackFacesTheViewImmediately) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  CommanderControlController controller;
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.set_view_yaw(0.0F);
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));

  controller.set_view_yaw(85.0F);
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  ASSERT_NEAR(transform->rotation.y, 0.0F, 0.01F)
      << "the idle body keeps its facing until the attack begins";

  controller.primary_action_down();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  EXPECT_NEAR(transform->rotation.y, 85.0F, 0.01F)
      << "a swing has to land where the player is looking, not where the body "
         "happened to be resting";
}

TEST_F(CommanderMotorTest, TurningAwayFromAWallStartsAtTheAccelerationLimit) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  for (int offset = -12; offset <= 12; ++offset) {
    auto const blocked =
        Game::Systems::NavGrid::world_to_grid(static_cast<float>(offset), 3.0F);
    pathfinder->set_obstacle(blocked.x, blocked.y, true);
  }

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.input().forward = true;
  int contact_frames = 0;
  for (int frame = 0; frame < 240 && contact_frames < 3; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    if (controller.presentation_trace().motor.blocked) {
      ++contact_frames;
    }
  }
  ASSERT_EQ(contact_frames, 3) << "the commander never reached the wall";
  float const pinned_z = transform->position.z;

  controller.input().forward = false;
  controller.input().right = true;
  float const before_x = transform->position.x;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  float const first_step = std::abs(transform->position.x - before_x) / k_dt;

  ASSERT_NEAR(transform->position.z, pinned_z, 0.05F)
      << "the commander should still be against the wall when he turns away";

  Engine::Core::World open_world;
  auto* open_commander = create_commander(open_world, 0.0F, -20.0F);
  ASSERT_NE(open_commander, nullptr);
  auto* open_transform =
      open_commander->get_component<Engine::Core::TransformComponent>();
  CommanderControlController open_controller;
  Render::GL::Camera open_camera;
  open_controller.input().right = true;
  float const open_before = open_transform->position.x;
  ASSERT_TRUE(open_controller.update(
      open_world, open_commander->get_id(), 1, open_camera, k_dt));
  float const standing_start =
      std::abs(open_transform->position.x - open_before) / k_dt;

  EXPECT_NEAR(first_step, standing_start, 0.02F)
      << "turning away from a wall must start at the same acceleration limit as "
         "a standing start: "
      << first_step << " m/s against " << standing_start << " m/s";
  EXPECT_NEAR(standing_start, k_commander_ground_acceleration_mps2 / 60.0F, 0.02F)
      << "a standing start must spend exactly one tick of the documented "
         "acceleration budget";
}

TEST_F(CommanderMotorTest, AReversalPassesThroughZeroAtTheAccelerationLimit) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, -20.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.input().forward = true;
  controller.input().run = true;
  for (int frame = 0; frame < 150; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  float const sprint_speed = controller.presentation_trace().motor.actual_velocity.z();
  ASSERT_GT(sprint_speed, 3.0F) << "the commander has to be sprinting first";

  controller.input().forward = false;
  controller.input().backward = true;

  float previous = sprint_speed;
  float worst_step = 0.0F;
  float most_negative = 0.0F;
  bool crossed_zero_continuously = false;
  for (int frame = 0; frame < 90; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    float const now = controller.presentation_trace().motor.actual_velocity.z();
    worst_step = std::max(worst_step, std::abs(now - previous));
    if (previous > 0.0F && now <= 0.0F && std::abs(now - previous) < 1.0F) {
      crossed_zero_continuously = true;
    }
    most_negative = std::min(most_negative, now);
    previous = now;
  }

  EXPECT_TRUE(crossed_zero_continuously)
      << "the reversal has to pass through zero rather than jump across it";
  EXPECT_LT(most_negative, -1.0F) << "the commander must end up backpedalling";

  float const budget = (k_commander_ground_deceleration_mps2 * k_dt) + 0.05F;
  EXPECT_LT(worst_step, budget) << "largest single-tick velocity change " << worst_step
                                << " m/s against a budget of " << budget << " m/s";
}

TEST_F(CommanderMotorTest, TheAccelerationLimitDoesNotDependOnTheTickRate) {
  auto run = [](float tick_seconds, int ticks) {
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, -20.0F);
    EXPECT_NE(commander, nullptr);
    CommanderControlController controller;
    controller.set_presentation_trace_enabled(true);
    Render::GL::Camera camera;
    controller.input().forward = true;
    for (int frame = 0; frame < ticks; ++frame) {
      EXPECT_TRUE(
          controller.update(world, commander->get_id(), 1, camera, tick_seconds));
    }
    return controller.presentation_trace().motor.actual_velocity.length();
  };

  float const at_60 = run(1.0F / 60.0F, 6);
  float const at_120 = run(1.0F / 120.0F, 12);
  float const at_30 = run(1.0F / 30.0F, 3);

  EXPECT_NEAR(at_60, at_120, 0.05F)
      << "the same tenth of a second must build the same speed at 60 and 120 Hz";
  EXPECT_NEAR(at_60, at_30, 0.05F)
      << "the same tenth of a second must build the same speed at 60 and 30 Hz";
}

TEST_F(CommanderMotorTest, CrowdSeparationIsBoundedAndRepeatable) {
  auto run_once = [](std::vector<QVector3D>* path) {
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, 0.0F);
    EXPECT_NE(commander, nullptr);
    if (commander == nullptr) {
      return;
    }
    auto* transform = commander->get_component<Engine::Core::TransformComponent>();

    for (int index = 0; index < 8; ++index) {
      auto* crowd = world.create_entity();
      if (crowd == nullptr) {
        continue;
      }
      float const angle = static_cast<float>(index) * 0.785F;
      crowd->add_component<Engine::Core::TransformComponent>(
          std::cos(angle) * 0.35F, 0.0F, std::sin(angle) * 0.35F);
      auto* unit = crowd->add_component<Engine::Core::UnitComponent>();
      if (unit != nullptr) {
        unit->health = 100;
        unit->max_health = 100;
        unit->owner_id = 1;
        unit->speed = 3.0F;
        unit->spawn_type = Game::Units::SpawnType::Swordsman;
      }
    }

    CommanderControlController controller;
    Render::GL::Camera camera;
    constexpr float k_dt = 1.0F / 60.0F;
    for (int frame = 0; frame < 60; ++frame) {
      EXPECT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
      path->emplace_back(
          transform->position.x, transform->position.y, transform->position.z);
    }
  };

  std::vector<QVector3D> first;
  std::vector<QVector3D> second;
  run_once(&first);
  run_once(&second);

  ASSERT_EQ(first.size(), second.size());
  ASSERT_FALSE(first.empty());
  for (std::size_t index = 0; index < first.size(); ++index) {
    EXPECT_EQ(first[index], second[index])
        << "separation frame " << index
        << " differs between two identical runs; the solve is not deterministic";
  }

  constexpr float k_dt = 1.0F / 60.0F;
  constexpr float k_max_push_per_second = 2.4F;
  float largest = 0.0F;
  for (std::size_t index = 1; index < first.size(); ++index) {
    largest = std::max(largest, (first[index] - first[index - 1]).length());
  }
  EXPECT_LE(largest, (k_max_push_per_second * k_dt) + 1.0e-4F)
      << "a crowd shoved the commander " << largest << " m in one tick against a "
      << (k_max_push_per_second * k_dt) << " m budget";
}

} // namespace TestSupport::Commander
