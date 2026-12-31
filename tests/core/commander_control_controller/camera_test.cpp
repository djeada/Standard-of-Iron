#include <algorithm>
#include <cmath>
#include <vector>

#include "app/commander/commander_mode_coordinator.h"
#include "game/commander/commander_motor.h"
#include "game/map/map_definition.h"
#include "game/session/session_context.h"
#include "game/systems/movement/movement_pipeline.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/terrain_alignment_system.h"
#include "scene/camera.h"
#include "tests/core/commander_control_controller/fixture.h"

namespace TestSupport::Commander {

TEST_F(CommanderControlControllerTest, CloseCameraModeShortensCommanderViewDistance) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));
  const float chase_distance = camera.get_distance();

  controller.toggle_close_camera_mode(world, commander->get_id(), 1);
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  EXPECT_LT(camera.get_distance(), chase_distance);
}

TEST_F(CommanderControlControllerTest, CommanderCameraUsesCloseNearPlane) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  CommanderControlController controller;
  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  EXPECT_NEAR(camera.get_near(), 0.05F, 0.0001F);
}

TEST_F(CommanderControlControllerTest,
       CommanderCameraOcclusionPullsViewCloserToTheCommander) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  Game::Systems::BuildingCollisionRegistry::instance().register_building(
      321U, "barracks", 0.0F, -1.0F, 2);

  CommanderControlController controller;
  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.016F));

  EXPECT_GT(camera.get_position().z(), -1.6F);
}

TEST_F(CommanderControlControllerTest, ChaseLensStaysLevelWhileWalkingOverTerrain) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 64;
  map_def.grid.height = 64;
  map_def.grid.tile_size = 1.0F;
  Game::Map::TerrainService::instance().initialize(map_def);

  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, -12.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  controller.input().forward = true;

  Game::Systems::TerrainAlignmentSystem terrain_alignment;
  Render::GL::Camera camera;
  std::vector<float> eye_y;
  std::vector<float> ground_y;
  constexpr int k_frames = 240;
  constexpr float k_dt = 1.0F / 60.0F;
  for (int frame = 0; frame < k_frames; ++frame) {
    terrain_alignment.update(&world, k_dt);
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    eye_y.push_back(camera.get_position().y());
    ground_y.push_back(transform->position.y);
  }

  ASSERT_GT(transform->position.z, -11.0F) << "commander never walked";

  constexpr std::size_t k_settle = 30U;
  float max_eye_step = 0.0F;
  for (std::size_t i = k_settle; i < eye_y.size(); ++i) {
    max_eye_step = std::max(max_eye_step, std::abs(eye_y[i] - eye_y[i - 1]));
  }
  EXPECT_LT(max_eye_step, 0.006F);

  auto const eye_span = *std::max_element(eye_y.begin() + k_settle, eye_y.end()) -
                        *std::min_element(eye_y.begin() + k_settle, eye_y.end());
  auto const ground_span =
      *std::max_element(ground_y.begin() + k_settle, ground_y.end()) -
      *std::min_element(ground_y.begin() + k_settle, ground_y.end());

  EXPECT_LT(eye_span - ground_span, 0.05F);
}

TEST_F(CommanderControlControllerTest, ChaseLensFiltersGroundReliefButNotJumps) {
  auto const lay_level_ground = [](float height) {
    constexpr int k_side = 32;
    Game::Map::TerrainService::instance().restore_from_serialized(
        k_side,
        k_side,
        1.0F,
        std::vector<float>(static_cast<std::size_t>(k_side) * k_side, height),
        std::vector<Game::Map::TerrainType>(static_cast<std::size_t>(k_side) * k_side,
                                            Game::Map::TerrainType::Flat),
        {},
        {},
        {},
        {});
  };
  lay_level_ground(0.0F);
  Game::Systems::NavGrid::initialize(32, 32);

  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  constexpr float k_dt = 1.0F / 60.0F;
  constexpr float k_rise = 0.5F;
  constexpr float k_jump_peak_height = 0.34F;

  CommanderControlController controller;
  controller.set_view_yaw(0.0F);
  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  const float resting_eye_y = camera.get_position().y();

  lay_level_ground(k_rise);
  transform->position.y += k_rise;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  const float ground_first_frame = camera.get_position().y() - resting_eye_y;
  EXPECT_LT(ground_first_frame, k_rise * 0.25F);

  for (int frame = 0; frame < 120; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  EXPECT_NEAR(camera.get_position().y() - resting_eye_y, k_rise, 0.02F);
  const float raised_eye_y = camera.get_position().y();

  controller.request_jump();
  float peak_jump_eye_y = raised_eye_y;
  for (int frame = 0; frame < 24; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    peak_jump_eye_y = std::max(peak_jump_eye_y, camera.get_position().y());
  }
  EXPECT_GT(peak_jump_eye_y - raised_eye_y, k_jump_peak_height * 0.5F);
}

TEST_F(CommanderControlControllerTest, ARallyHandoffDoesNotCutTheCamera) {

  QVector3D eyes[2];
  for (int run = 0; run < 2; ++run) {
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, 0.0F);
    ASSERT_NE(commander, nullptr);
    commander->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
    CommanderControlController controller;
    controller.set_view_yaw(30.0F);
    Render::GL::Camera camera;
    controller.input().forward = true;
    controller.input().run = true;
    for (int tick = 0; tick < 40; ++tick) {
      ASSERT_TRUE(
          controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
    }
    if (run == 0) {
      controller.release_all_input();
    } else {
      controller.release_for_rally();
    }
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
    eyes[run] = camera.get_position();
  }
  EXPECT_LT((eyes[1] - eyes[0]).length(), 1.0e-3F)
      << "starting or ending a rally re-framed the camera";
}

} // namespace TestSupport::Commander
