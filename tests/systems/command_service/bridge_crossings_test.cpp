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

TEST_F(CommandServiceTest, MultiUnitBridgeCrossingUsesWalkableBridgeCells) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 21;
  map_def.grid.height = 21;
  map_def.grid.tile_size = 1.0F;
  map_def.rivers.push_back(
      {QVector3D(0.0F, 0.0F, -10.0F), QVector3D(0.0F, 0.0F, 10.0F), 2.0F});
  map_def.bridges.push_back(
      {QVector3D(-2.0F, 0.0F, 0.0F), QVector3D(2.0F, 0.0F, 0.0F), 2.0F, 0.6F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->mark_navigation_grid_dirty();
  pathfinder->update_navigation_grid();

  Engine::Core::World world;
  auto* left = create_unit(world, -8.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -8.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -8.0F, 2.0F, Game::Units::SpawnType::Archer);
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

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {left->get_id(), center->get_id(), right->get_id()},
      {QVector3D(8.0F, 0.0F, -2.0F),
       QVector3D(8.0F, 0.0F, 0.0F),
       QVector3D(8.0F, 0.0F, 2.0F)},
      options);

  std::vector<Engine::Core::Entity*> const units = {left, center, right};
  std::vector<bool> crossed_bridge(units.size(), false);
  Game::Systems::MovementPipeline movement_system;
  auto const* height_map = Game::Map::TerrainService::instance().get_height_map();
  ASSERT_NE(height_map, nullptr);

  for (int step = 0; step < 220; ++step) {
    movement_system.update(&world, 0.1F);
    for (std::size_t idx = 0; idx < units.size(); ++idx) {
      auto* transform = units[idx]->get_component<Engine::Core::TransformComponent>();
      ASSERT_NE(transform, nullptr);
      auto const current_grid = Game::Systems::NavGrid::world_to_grid(
          transform->position.x, transform->position.z);
      EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(current_grid))
          << "unit=" << units[idx]->get_id() << " world=(" << transform->position.x
          << ", " << transform->position.z << ") grid=(" << current_grid.x << ", "
          << current_grid.y << ")";
      crossed_bridge[idx] = crossed_bridge[idx] ||
                            height_map->isBridgeCell(current_grid.x, current_grid.y);
    }
  }

  EXPECT_GT(left_transform->position.x, 6.0F);
  EXPECT_GT(center_transform->position.x, 6.0F);
  EXPECT_GT(right_transform->position.x, 6.0F);
  EXPECT_TRUE(crossed_bridge[0]);
  EXPECT_TRUE(crossed_bridge[1]);
  EXPECT_TRUE(crossed_bridge[2]);
}

TEST_F(CommandServiceTest, MultiUnitMoveKeepsAllUnitsOrderedWhenOnePlannedSlotIsBad) {
  Engine::Core::World world;
  auto* first = create_unit(world, -4.0F, -1.0F, Game::Units::SpawnType::Archer);
  auto* second = create_unit(world, -4.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* third = create_unit(world, -4.0F, 1.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  ASSERT_NE(third, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const blocked =
      Game::Systems::NavGrid::world_to_grid(4.0F, 0.0F);
  for (int dz = -1; dz <= 1; ++dz) {
    pathfinder->set_obstacle(blocked.x, blocked.y + dz, true);
  }

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {first->get_id(), second->get_id(), third->get_id()},
      {QVector3D(4.0F, 0.0F, -1.0F),
       QVector3D(4.0F, 0.0F, 0.0F),
       QVector3D(4.0F, 0.0F, 1.0F)},
      options);

  auto* first_movement = first->get_component<Engine::Core::MovementComponent>();
  auto* second_movement = second->get_component<Engine::Core::MovementComponent>();
  auto* third_movement = third->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(first_movement, nullptr);
  ASSERT_NE(second_movement, nullptr);
  ASSERT_NE(third_movement, nullptr);

  EXPECT_TRUE(first_movement->get_has_target());
  EXPECT_TRUE(second_movement->get_has_target());
  EXPECT_TRUE(third_movement->get_has_target());
}

TEST_F(CommandServiceTest, RuntimeLocalAvoidanceKeepsBridgeEntrantsOnWalkableCells) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 21;
  map_def.grid.height = 21;
  map_def.grid.tile_size = 1.0F;
  map_def.rivers.push_back(
      {QVector3D(0.0F, 0.0F, -10.0F), QVector3D(0.0F, 0.0F, 10.0F), 2.0F});
  map_def.bridges.push_back(
      {QVector3D(-2.0F, 0.0F, 0.0F), QVector3D(2.0F, 0.0F, 0.0F), 2.0F, 0.6F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);

  Engine::Core::World world;
  std::vector<Engine::Core::Entity*> units;
  for (int i = 0; i < 4; ++i) {
    auto* unit = create_unit(
        world, -3.0F, static_cast<float>(i) * 0.15F, Game::Units::SpawnType::Archer);
    ASSERT_NE(unit, nullptr);
    auto* movement = unit->get_component<Engine::Core::MovementComponent>();
    ASSERT_NE(movement, nullptr);
    MovementTestAccess::walk_round(*unit, {{1.5F, 0.0F}, {4.0F, 0.0F}});
    units.push_back(unit);
  }

  Game::Systems::MovementPipeline movement_system;
  Game::Systems::LocalAvoidanceSystem avoidance_system;
  for (int frame = 0; frame < 20; ++frame) {
    movement_system.update(&world, 0.1F);
    avoidance_system.update(&world, 0.1F);
  }

  for (auto* unit : units) {
    auto* transform = unit->get_component<Engine::Core::TransformComponent>();
    auto* movement = unit->get_component<Engine::Core::MovementComponent>();
    ASSERT_NE(transform, nullptr);
    ASSERT_NE(movement, nullptr);
    auto const grid = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                            transform->position.z);
    EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(grid));
  }
}

TEST_F(CommandServiceTest, UnitApproachingBridgeMovesOnWalkableCells) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 21;
  map_def.grid.height = 21;
  map_def.grid.tile_size = 1.0F;
  map_def.rivers.push_back(
      {QVector3D(0.0F, 0.0F, -10.0F), QVector3D(0.0F, 0.0F, 10.0F), 2.0F});
  map_def.bridges.push_back(
      {QVector3D(-2.0F, 0.0F, 0.0F), QVector3D(2.0F, 0.0F, 0.0F), 2.0F, 0.6F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->mark_navigation_grid_dirty();
  pathfinder->update_navigation_grid();

  Engine::Core::World world;
  auto* unit = create_unit(world, -4.0F, 1.25F, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  auto* transform = unit->get_component<Engine::Core::TransformComponent>();
  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(movement, nullptr);

  MovementTestAccess::walk_round(*unit, {{-1.5F, 0.0F}, {6.0F, 0.0F}});

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.1F);

  EXPECT_LT(transform->position.x, -3.0F);
  EXPECT_GT(transform->position.x, -4.1F);
  auto const grid = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                          transform->position.z);
  EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(grid));
}

} // namespace TestSupport::Movement
