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

TEST_F(CommandServiceTest, ShortMoveNearObstacleKeepsWalkableOrder) {
  Engine::Core::World world;
  auto* entity = create_unit(world, -4.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);
  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const obstacle =
      Game::Systems::NavGrid::world_to_grid(-1.0F, 1.0F);
  pathfinder->set_obstacle(obstacle.x, obstacle.y, true);

  Game::Systems::CommandService::move_unit(
      world, entity->get_id(), QVector3D(2.0F, 0.0F, 0.0F));

  EXPECT_TRUE(movement->get_has_target());
  auto const goal_grid = Game::Systems::NavGrid::world_to_grid(movement->get_goal_x(),
                                                               movement->get_goal_y());
  EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(goal_grid));

  run_movement_for(world, {entity}, 60);
  EXPECT_GT(transform->position.x, 1.0F);
}

TEST_F(CommandServiceTest, MoveToBlockedDestinationStoresWalkableGoal) {
  Engine::Core::World world;
  auto* entity = create_unit(world, -4.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);
  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  QVector3D const requested_target(2.0F, 0.0F, 0.0F);
  Game::Systems::Point const blocked_goal =
      Game::Systems::NavGrid::world_to_grid(requested_target.x(), requested_target.z());
  pathfinder->set_obstacle(blocked_goal.x, blocked_goal.y, true);

  Game::Systems::CommandService::move_unit(world, entity->get_id(), requested_target);

  auto const stored_goal = Game::Systems::NavGrid::world_to_grid(
      movement->get_goal_x(), movement->get_goal_y());
  EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(stored_goal));
  EXPECT_FALSE(stored_goal == blocked_goal);
  EXPECT_TRUE(movement->get_has_target());
}

TEST_F(CommandServiceTest, IdleMovementDoesNotResurrectStaleGoal) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  MovementTestAccess::walk_to(*entity, 12.0F, 0.0F);
  movement->stop();

  world.add_system(std::make_unique<Game::Systems::MovementPipeline>());
  world.update(0.1F);

  EXPECT_FALSE(movement->get_has_target());
}

TEST_F(CommandServiceTest, InvalidTileRecoveryStartsMovingImmediatelyWithoutAnOrder) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  auto const blocked = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                             transform->position.z);
  pathfinder->set_obstacle(blocked.x, blocked.y, true);

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.1F);

  EXPECT_FALSE(movement->get_has_target());
  EXPECT_NEAR(std::hypot(transform->position.x, transform->position.z), 0.3F, 1.0e-5F);
  movement_system.update(&world, 0.1F);
  auto const recovered = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                               transform->position.z);
  EXPECT_TRUE(pathfinder->is_walkable(recovered.x, recovered.y));
  EXPECT_FALSE(recovered == blocked);
}

TEST_F(CommandServiceTest, InvalidTileRecoveryKeepsActiveOrder) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  MovementTestAccess::walk_to(*entity, 6.0F, 0.0F);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  auto const blocked = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                             transform->position.z);
  pathfinder->set_obstacle(blocked.x, blocked.y, true);

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.1F);

  EXPECT_TRUE(movement->get_has_target());
  auto const recovered_goal = Game::Systems::NavGrid::world_to_grid(
      movement->get_goal_x(), movement->get_goal_y());
  EXPECT_TRUE(pathfinder->is_walkable(recovered_goal.x, recovered_goal.y));
}

TEST_F(CommandServiceTest, RepeatedInvalidTileRecoveryKeepsOrder) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  MovementTestAccess::walk_to(*entity, 6.0F, 0.0F);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  auto const blocked = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                             transform->position.z);
  pathfinder->set_obstacle(blocked.x, blocked.y, true);

  Game::Systems::MovementPipeline movement_system;

  for (int i = 0; i < 10; ++i) {
    transform->position.x = 0.0F;
    transform->position.z = 0.0F;
    movement_system.update(&world, 0.1F);
  }

  EXPECT_TRUE(movement->get_has_target());
}

TEST_F(CommandServiceTest, NewMoveOrderAssignsFreshTarget) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  MovementTestAccess::walk_to(*entity, 1.0F, 0.0F);

  Game::Systems::CommandService::move_unit(
      world, entity->get_id(), QVector3D(4.0F, 0.0F, 0.0F));

  EXPECT_TRUE(movement->get_has_target());
}

TEST_F(CommandServiceTest, ReverseMoveTravelsWhileItComesAbout) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(entity, nullptr);
  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  transform->rotation.y = 0.0F;

  Game::Systems::CommandService::move_unit(
      world, entity->get_id(), QVector3D(0.0F, 0.0F, -6.0F));
  Game::Systems::MovementPipeline movement_system;
  for (int frame = 0; frame < 3; ++frame) {
    movement_system.update(&world, 0.10F);
  }
  EXPECT_LT(transform->position.z, -0.05F)
      << "the unit waited to come about before setting off";

  for (int frame = 3; frame < 20; ++frame) {
    movement_system.update(&world, 0.10F);
  }
  EXPECT_LT(transform->position.z, -5.0F) << "the unit never walked its reversal";
  EXPECT_GT(std::abs(transform->rotation.y), 90.0F)
      << "the unit never came about onto its route";
}

TEST_F(CommandServiceTest, BlockedSegmentKeepsDirectOrderForRecovery) {
  Engine::Core::World world;
  auto* entity = create_unit(world, -4.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const obstacle =
      Game::Systems::NavGrid::world_to_grid(0.0F, 0.0F);
  pathfinder->set_obstacle(obstacle.x, obstacle.y, true);

  MovementTestAccess::walk_to(*entity, 4.0F, 0.0F);
  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.1F);

  EXPECT_TRUE(movement->get_has_target());
  EXPECT_TRUE(movement->get_route().on_last_leg());
}

TEST_F(CommandServiceTest, BlockedSegmentMoveKeepsOrderAndRoutesAroundObstacle) {
  Engine::Core::World world;
  auto* entity = create_unit(world, -4.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const obstacle =
      Game::Systems::NavGrid::world_to_grid(0.0F, 0.0F);
  pathfinder->set_obstacle(obstacle.x, obstacle.y, true);

  Game::Systems::CommandService::move_unit(
      world, entity->get_id(), QVector3D(4.0F, 0.0F, 0.0F));

  EXPECT_TRUE(movement->get_has_target());
  auto const goal_grid = Game::Systems::NavGrid::world_to_grid(movement->get_goal_x(),
                                                               movement->get_goal_y());
  EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(goal_grid));

  run_movement_for(world, {entity}, 90);
  EXPECT_GT(transform->position.x, 2.0F);
}

TEST_F(CommandServiceTest, FpvCommanderMoveIgnoresStaleRtsMeleeLockState) {
  Engine::Core::World world;
  auto* commander =
      create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::RomanFieldCommander);
  ASSERT_NE(commander, nullptr);
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  auto* commander_data = commander->add_component<Engine::Core::CommanderComponent>();
  auto* rpg = commander->add_component<Engine::Core::RpgHealthComponent>();
  auto* movement = commander->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(commander_data, nullptr);
  ASSERT_NE(rpg, nullptr);
  ASSERT_NE(movement, nullptr);

  commander_data->fpv_controlled = true;
  rpg->active = true;
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = 77;

  Game::Systems::CommandService::move_unit(
      world, commander->get_id(), QVector3D(0.4F, 0.0F, 0.4F));

  EXPECT_TRUE(movement->get_has_target());
  EXPECT_FLOAT_EQ(movement->get_target_x(), 0.4F);
  EXPECT_FLOAT_EQ(movement->get_target_y(), 0.4F);
}

TEST_F(CommandServiceTest, IdleRecoveryAtMapEdgeIgnoresAStaleGoal) {
  Game::Systems::NavGrid::initialize(16, 16);
  Engine::Core::World world;

  auto* unit = create_unit(world, -7.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  auto* transform = unit->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  MovementTestAccess::walk_to(*unit, 5.0F, 0.0F);
  movement->stop();

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  auto const current_grid = Game::Systems::NavGrid::world_to_grid(
      transform->position.x, transform->position.z);
  pathfinder->set_obstacle(current_grid.x, current_grid.y, true);

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.3F);

  EXPECT_FALSE(movement->get_has_target());
  EXPECT_LE(std::hypot(transform->position.x + 7.0F, transform->position.z), 0.91F);
  auto const recovered = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                               transform->position.z);
  EXPECT_TRUE(pathfinder->is_walkable(recovered.x, recovered.y));
}

TEST_F(CommandServiceTest, InvalidPositionRecoversWithoutDiscardingTheGoal) {
  Game::Systems::NavGrid::initialize(16, 16);
  Engine::Core::World world;

  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  auto* transform = unit->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  MovementTestAccess::walk_to(*unit, 6.0F, 0.0F);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  for (int world_x = 0; world_x <= 3; ++world_x) {
    Game::Systems::Point const blocked =
        Game::Systems::NavGrid::world_to_grid(static_cast<float>(world_x), 0.0F);
    pathfinder->set_obstacle(blocked.x, blocked.y, true);
  }

  world.add_system(std::make_unique<Game::Systems::MovementPipeline>());

  for (int i = 0; i < 8; ++i) {
    world.update(0.1F);
  }

  Game::Systems::Point const current_grid = Game::Systems::NavGrid::world_to_grid(
      transform->position.x, transform->position.z);
  EXPECT_TRUE(pathfinder->is_walkable(current_grid.x, current_grid.y));
  auto const goal_grid = Game::Systems::NavGrid::world_to_grid(movement->get_goal_x(),
                                                               movement->get_goal_y());
  EXPECT_TRUE(pathfinder->is_walkable(goal_grid.x, goal_grid.y));
}

TEST_F(CommandServiceTest, RoutedPathIsPulledTautInsteadOfFollowedCellByCell) {
  Engine::Core::World world;
  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(unit, nullptr);
  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  QVector3D const goal(10.0F, 0.0F, 5.0F);
  Game::Systems::Point const blocker =
      Game::Systems::NavGrid::world_to_grid(4.0F, 2.0F);
  pathfinder->set_obstacle(blocker.x, blocker.y, true);
  pathfinder->update_navigation_grid();
  ASSERT_FALSE(pathfinder->is_world_segment_walkable(
      QVector3D(0.0F, 0.0F, 0.0F),
      goal,
      Game::Systems::Pathfinding::Passability::Heavy));

  Game::Systems::CommandService::move_unit(world, unit->get_id(), goal, {});

  ASSERT_TRUE(movement->get_has_target());
  auto const ahead = movement->get_route().corners_ahead();
  ASSERT_GE(ahead.size(), 2U);
  EXPECT_LE(ahead.size(), 4U);

  QVector3D previous(0.0F, 0.0F, 0.0F);
  for (auto const& corner : ahead) {
    QVector3D const waypoint(corner.at.x, 0.0F, corner.at.z);
    EXPECT_TRUE(pathfinder->is_world_segment_walkable(
        previous, waypoint, Game::Systems::Pathfinding::Passability::Heavy));
    previous = waypoint;
  }
  EXPECT_NEAR(movement->get_goal_x(), goal.x(), 0.6F);
  EXPECT_NEAR(movement->get_goal_y(), goal.z(), 0.6F);
}

TEST_F(CommandServiceTest, LocalRecoveryDoesNotSpliceBlockedGoalBackIntoPath) {
  Game::Systems::NavGrid::initialize(16, 16);
  Engine::Core::World world;

  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  auto* transform = unit->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const current_grid = Game::Systems::NavGrid::world_to_grid(
      transform->position.x, transform->position.z);
  QVector3D const requested_goal(6.0F, 0.0F, 0.0F);
  Game::Systems::Point const blocked_goal =
      Game::Systems::NavGrid::world_to_grid(requested_goal.x(), requested_goal.z());
  pathfinder->set_obstacle(current_grid.x, current_grid.y, true);
  pathfinder->set_obstacle(blocked_goal.x, blocked_goal.y, true);
  MovementTestAccess::walk_to(*unit, requested_goal.x(), requested_goal.z());
  movement->send_to({.x = requested_goal.x(), .z = requested_goal.z()});

  Game::Systems::MovementPipeline movement_system;
  for (int tick = 0; tick < 12; ++tick) {
    movement_system.update(&world, 0.1F);
  }
  ASSERT_TRUE(movement->get_has_target());

  auto const stored_goal = Game::Systems::NavGrid::world_to_grid(
      movement->get_goal_x(), movement->get_goal_y());
  EXPECT_TRUE(pathfinder->is_walkable(stored_goal.x, stored_goal.y));
  EXPECT_FALSE(stored_goal == blocked_goal);
  for (auto const& corner : movement->get_route().corners()) {
    auto const waypoint_grid =
        Game::Systems::NavGrid::world_to_grid(corner.at.x, corner.at.z);
    EXPECT_TRUE(pathfinder->is_walkable(waypoint_grid.x, waypoint_grid.y));
  }
}

} // namespace TestSupport::Movement
