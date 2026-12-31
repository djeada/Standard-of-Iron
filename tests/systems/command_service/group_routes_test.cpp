#include <algorithm>
#include <cmath>
#include <limits>

#include "game/formation/army_formation_service.h"
#include "game/map/map_definition.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/movement/local_avoidance_system.h"
#include "game/systems/movement/route_follow_system.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/units/troop_config.h"
#include "tests/support/movement_test_access.h"
#include "tests/systems/command_service/fixture.h"

namespace TestSupport::Movement {

TEST_F(CommandServiceTest, MultiUnitMoveRoutesEveryMemberThroughSingleCellGap) {
  Engine::Core::World world;

  auto* left = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto* center_movement = center->get_component<Engine::Core::MovementComponent>();
  auto* right_movement = right->get_component<Engine::Core::MovementComponent>();
  auto* left_transform = left->get_component<Engine::Core::TransformComponent>();
  auto* center_transform = center->get_component<Engine::Core::TransformComponent>();
  auto* right_transform = right->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(center_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  for (int world_z = -15; world_z <= 15; ++world_z) {
    if (world_z == 0) {
      continue;
    }
    Game::Systems::Point const wall_cell =
        Game::Systems::NavGrid::world_to_grid(0.0F, static_cast<float>(world_z));
    pathfinder->set_obstacle(wall_cell.x, wall_cell.y, true);
  }

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {left->get_id(), center->get_id(), right->get_id()},
      {QVector3D(10.0F, 0.0F, -2.0F),
       QVector3D(10.0F, 0.0F, 0.0F),
       QVector3D(10.0F, 0.0F, 2.0F)},
      options);

  EXPECT_TRUE(left_movement->get_has_target());
  EXPECT_TRUE(center_movement->get_has_target());
  EXPECT_TRUE(right_movement->get_has_target());

  run_movement_for(world, {left, center, right}, 360);
  EXPECT_GT(left_transform->position.x, 8.0F);
  EXPECT_GT(center_transform->position.x, 8.0F);
  EXPECT_GT(right_transform->position.x, 8.0F);
}

TEST_F(CommandServiceTest, MultiUnitMoveFailureNearBoundaryDoesNotTeleportUnits) {
  Game::Systems::NavGrid::initialize(16, 16);
  Engine::Core::World world;

  auto* left = create_unit(world, -7.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -7.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -7.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* left_transform = left->get_component<Engine::Core::TransformComponent>();
  auto* center_transform = center->get_component<Engine::Core::TransformComponent>();
  auto* right_transform = right->get_component<Engine::Core::TransformComponent>();
  auto* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto* center_movement = center->get_component<Engine::Core::MovementComponent>();
  auto* right_movement = right->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(center_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  for (int world_z = -7; world_z <= 7; ++world_z) {
    Game::Systems::Point const wall_cell =
        Game::Systems::NavGrid::world_to_grid(0.0F, static_cast<float>(world_z));
    pathfinder->set_obstacle(wall_cell.x, wall_cell.y, true);
  }

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {left->get_id(), center->get_id(), right->get_id()},
      {QVector3D(7.0F, 0.0F, -2.0F),
       QVector3D(7.0F, 0.0F, 0.0F),
       QVector3D(7.0F, 0.0F, 2.0F)},
      options);

  EXPECT_FLOAT_EQ(left_transform->position.x, -7.0F);
  EXPECT_FLOAT_EQ(left_transform->position.z, -2.0F);
  EXPECT_FLOAT_EQ(center_transform->position.x, -7.0F);
  EXPECT_FLOAT_EQ(center_transform->position.z, 0.0F);
  EXPECT_FLOAT_EQ(right_transform->position.x, -7.0F);
  EXPECT_FLOAT_EQ(right_transform->position.z, 2.0F);
}

TEST_F(CommandServiceTest, MultiUnitMoveCanRouteMembersIndividuallyThroughGap) {
  Engine::Core::World world;

  auto* left = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto* center_movement = center->get_component<Engine::Core::MovementComponent>();
  auto* right_movement = right->get_component<Engine::Core::MovementComponent>();
  auto* left_transform = left->get_component<Engine::Core::TransformComponent>();
  auto* center_transform = center->get_component<Engine::Core::TransformComponent>();
  auto* right_transform = right->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(center_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  for (int world_z = -15; world_z <= 15; ++world_z) {
    if (world_z >= -2 && world_z <= 2) {
      continue;
    }
    Game::Systems::Point const wall_cell =
        Game::Systems::NavGrid::world_to_grid(0.0F, static_cast<float>(world_z));
    pathfinder->set_obstacle(wall_cell.x, wall_cell.y, true);
  }

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {left->get_id(), center->get_id(), right->get_id()},
      {QVector3D(10.0F, 0.0F, -2.0F),
       QVector3D(10.0F, 0.0F, 0.0F),
       QVector3D(10.0F, 0.0F, 2.0F)},
      options);

  EXPECT_TRUE(left_movement->get_has_target());
  EXPECT_TRUE(center_movement->get_has_target());
  EXPECT_TRUE(right_movement->get_has_target());

  run_movement_for(world, {left, center, right}, 360);
  EXPECT_GT(left_transform->position.x, 8.0F);
  EXPECT_GT(center_transform->position.x, 8.0F);
  EXPECT_GT(right_transform->position.x, 8.0F);
}

TEST_F(CommandServiceTest, GroupMoveOwnsOneCorridorWithStableMemberLaneOffsets) {
  Engine::Core::World world;
  auto* left = create_unit(world, -10.0F, -3.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 3.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  for (int world_z = -4; world_z <= 4; ++world_z) {
    Game::Systems::Point const wall_cell =
        Game::Systems::NavGrid::world_to_grid(0.0F, static_cast<float>(world_z));
    pathfinder->set_obstacle(wall_cell.x, wall_cell.y, true);
  }

  Game::Systems::CommandService::move_units(
      world,
      std::vector<Game::Systems::CommandService::MoveIntent>{
          {.unit_id = right->get_id(), .target = QVector3D(10.0F, 0.0F, 3.0F)},
          {.unit_id = center->get_id(), .target = QVector3D(10.0F, 0.0F, 0.0F)},
          {.unit_id = left->get_id(), .target = QVector3D(10.0F, 0.0F, -3.0F)}});

  auto const* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto const* center_movement =
      center->get_component<Engine::Core::MovementComponent>();
  auto const* right_movement = right->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);

  auto const left_road = left_movement->get_route();
  auto const center_road = center_movement->get_route();
  auto const right_road = right_movement->get_route();
  EXPECT_LT(left_road.end().z, center_road.end().z);
  EXPECT_LT(center_road.end().z, right_road.end().z);
  // All three pass the wall round the same end of it, each in a lane of his own.
  auto const passes_the_wall_at = [](const Engine::Core::Route& road) {
    Engine::Core::PlanarPoint nearest = road.point_at(0.0F);
    for (float along = 0.0F; along < road.length(); along += 0.1F) {
      auto const here = road.point_at(along);
      nearest = std::abs(here.x) < std::abs(nearest.x) ? here : nearest;
    }
    return nearest.z;
  };
  float const left_lane = passes_the_wall_at(left_road);
  float const center_lane = passes_the_wall_at(center_road);
  float const right_lane = passes_the_wall_at(right_road);
  EXPECT_GT(std::abs(center_lane), 4.0F);
  EXPECT_GT(left_lane * center_lane, 0.0F);
  EXPECT_GT(right_lane * center_lane, 0.0F);
  EXPECT_LT(left_lane, center_lane);
  EXPECT_LT(center_lane, right_lane);

  Game::Systems::CommandService::move_units(
      world,
      std::vector<Game::Systems::CommandService::MoveIntent>{
          {.unit_id = left->get_id(), .target = QVector3D(10.0F, 0.0F, -3.0F)},
          {.unit_id = center->get_id(), .target = QVector3D(10.0F, 0.0F, 0.0F)},
          {.unit_id = right->get_id(), .target = QVector3D(10.0F, 0.0F, 3.0F)}});
  EXPECT_EQ(left_movement->get_route(), left_road);
  EXPECT_EQ(center_movement->get_route(), center_road);
  EXPECT_EQ(right_movement->get_route(), right_road);
}

TEST_F(CommandServiceTest, MixedSpeedGroupPublishesAndUsesOneDeclaredPace) {
  Engine::Core::World world;
  auto* slow = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* fast = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(slow, nullptr);
  ASSERT_NE(fast, nullptr);
  slow->get_component<Engine::Core::UnitComponent>()->speed = 2.0F;
  fast->get_component<Engine::Core::UnitComponent>()->speed = 4.0F;

  Game::Systems::CommandService::move_units(
      world,
      std::vector<Game::Systems::CommandService::MoveIntent>{
          {.unit_id = slow->get_id(), .target = QVector3D(10.0F, 0.0F, -2.0F)},
          {.unit_id = fast->get_id(), .target = QVector3D(10.0F, 0.0F, 2.0F)}});
  Game::Systems::RouteFollowSystem route_follower;
  route_follower.update(&world, 0.1F);

  for (auto* member : {slow, fast}) {
    const auto* movement = member->get_component<Engine::Core::MovementComponent>();
    const auto* facts = member->get_component<Engine::Core::MovementFactsComponent>();
    ASSERT_NE(movement, nullptr);
    ASSERT_NE(facts, nullptr);
    EXPECT_FLOAT_EQ(movement->get_declared_group_pace(), 2.0F);
    EXPECT_NEAR(facts->desired.speed_limit, 2.0F, 0.001F);
  }
}

TEST_F(CommandServiceTest,
       MultiUnitMoveKeepsOrdersWhenTargetsOnlyHaveDiagonalObstacles) {
  Engine::Core::World world;

  auto* left = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto* center_movement = center->get_component<Engine::Core::MovementComponent>();
  auto* right_movement = right->get_component<Engine::Core::MovementComponent>();
  auto* left_transform = left->get_component<Engine::Core::TransformComponent>();
  auto* center_transform = center->get_component<Engine::Core::TransformComponent>();
  auto* right_transform = right->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(center_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const diagonal_block =
      Game::Systems::NavGrid::world_to_grid(11.0F, 1.0F);
  pathfinder->set_obstacle(diagonal_block.x, diagonal_block.y, true);

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {left->get_id(), center->get_id(), right->get_id()},
      {QVector3D(10.0F, 0.0F, -2.0F),
       QVector3D(10.0F, 0.0F, 0.0F),
       QVector3D(10.0F, 0.0F, 2.0F)},
      options);

  EXPECT_TRUE(left_movement->get_has_target());
  EXPECT_TRUE(center_movement->get_has_target());
  EXPECT_TRUE(right_movement->get_has_target());
}

} // namespace TestSupport::Movement
