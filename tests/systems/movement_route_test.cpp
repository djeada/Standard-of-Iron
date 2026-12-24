#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <random>
#include <utility>
#include <vector>

#include "game/core/component_structures.h"
#include "game/core/movement_trace.h"
#include "game/core/movement_trace_analysis.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/default_content.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/movement/movement_route.h"
#include "game/systems/movement/movement_system_motor.h"
#include "game/systems/movement/movement_system_mover.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/route_corridor_planner.h"
#include "game/systems/owner_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"
#include "tests/support/movement_test_access.h"

namespace {

using Engine::Core::EntityID;
using Engine::Core::MovementFactsComponent;
using Engine::Core::MovementOrderState;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Game::Session::SessionContext;
using Game::Systems::CommandService;
using Game::Systems::MovementRoute;
using Game::Systems::NavGrid;
using Game::Systems::Point;
using Game::Systems::RouteCorridorPlanner;

auto corner_route() -> MovementRoute {
  MovementRoute route;
  const std::vector<std::pair<float, float>> waypoints{{5.0F, 0.0F}, {5.0F, 5.0F}};
  EXPECT_TRUE(route.build(1U, 0U, 0.0F, 0.0F, waypoints, 0U, 0.0F, 0.0F));
  return route;
}

} // namespace

TEST(MovementRouteTest, ArclengthIsTheSumOfTheSegments) {
  const auto route = corner_route();
  EXPECT_EQ(route.point_count(), 3U);
  EXPECT_FLOAT_EQ(route.length(), 10.0F);
  EXPECT_FLOAT_EQ(route.remaining(), 10.0F);
}

TEST(MovementRouteTest, ProgressNeverRunsBackwards) {
  auto route = corner_route();

  route.advance_to(route.project(4.0F, 0.0F, 6.0F).s);
  const float advanced = route.travelled();
  EXPECT_NEAR(advanced, 4.0F, 1.0e-3F);

  route.advance_to(route.project(1.0F, 0.0F, 6.0F).s);
  EXPECT_GE(route.travelled(), advanced);
}

TEST(MovementRouteTest, ProjectionOnlySearchesForwardWithinItsWindow) {
  auto route = corner_route();
  route.advance_to(route.project(5.0F, 4.0F, 12.0F).s);
  EXPECT_NEAR(route.travelled(), 9.0F, 1.0e-3F);

  const auto projection = route.project(1.0F, 0.0F, 1.0F);
  EXPECT_GE(projection.s, 9.0F);
}

TEST(MovementRouteTest, LateralErrorIsTheDistanceOffTheLine) {
  auto route = corner_route();
  const auto projection = route.project(2.0F, 1.5F, 6.0F);
  EXPECT_NEAR(projection.s, 2.0F, 1.0e-3F);
  EXPECT_NEAR(projection.lateral, 1.5F, 1.0e-3F);
}

TEST(MovementRouteTest, SteeringNeverAimsPastTheCorner) {
  const auto route = corner_route();

  EXPECT_NEAR(route.next_vertex_s(2.0F), 5.0F, 1.0e-3F);
  EXPECT_NEAR(route.next_vertex_s(5.0F), 10.0F, 1.0e-3F);

  const auto tangent = route.tangent_at(2.0F);
  EXPECT_NEAR(tangent.first, 1.0F, 1.0e-3F);
  EXPECT_NEAR(tangent.second, 0.0F, 1.0e-3F);
}

TEST(MovementRouteTest, TheAimLooksPastCloseCornersOnlyWhereTheWayIsClear) {

  MovementRoute route;
  std::vector<std::pair<float, float>> zigzag;
  for (int step = 1; step <= 12; ++step) {
    zigzag.emplace_back(static_cast<float>(step), (step % 2 == 1) ? 0.4F : 0.0F);
  }
  ASSERT_TRUE(route.build(1U, 0U, 0.0F, 0.0F, zigzag, 0U, 12.0F, 0.0F));
  route.advance_to(route.project(0.8F, 0.3F, 2.0F).s);

  auto const always_clear = [](float, float, float, float) {
    return true;
  };
  auto const heading_from = [&](float x, float z, const auto& clear) {
    float const aim_s = route.steering_aim_s(x, z, 1.6F, 1.2F, clear);
    auto const aim = route.point_at(aim_s);
    return std::atan2(aim.first - x, aim.second - z) * 180.0F / 3.14159265F;
  };
  float const left = heading_from(0.8F, 0.38F, always_clear);
  float const right = heading_from(0.8F, 0.22F, always_clear);
  EXPECT_LT(std::fabs(left - right), 15.0F)
      << "a 16 cm sideways nudge swung the aim by " << std::fabs(left - right)
      << " degrees";
  float const aim_s = route.steering_aim_s(0.8F, 0.3F, 1.6F, 1.2F, always_clear);
  EXPECT_GT(aim_s, route.next_vertex_s(route.travelled()))
      << "with the way clear the aim still stopped at the nearest corner";

  auto const never_clear = [](float, float, float, float) {
    return false;
  };
  float const blocked_s = route.steering_aim_s(0.8F, 0.3F, 1.6F, 1.2F, never_clear);
  EXPECT_LE(blocked_s, route.next_vertex_s(route.travelled()) + 1.0e-4F)
      << "the aim went past a corner the body cannot see round";
}

TEST(MovementRouteTest, ANonFiniteLookaheadStillAimsDownTheRoute) {

  const auto route = corner_route();
  float const nan = std::numeric_limits<float>::quiet_NaN();
  float const aim_s = route.steering_aim_s(
      0.0F, 0.0F, nan, nan, [](float, float, float, float) { return true; });
  EXPECT_GT(aim_s, route.travelled() + 0.1F)
      << "a non-finite look-ahead put the aim point on the body";
}

TEST(MovementRouteTest, ADirectTargetIsAOneSegmentRoute) {
  MovementRoute route;
  ASSERT_TRUE(route.build(1U, 0U, 0.0F, 0.0F, {}, 0U, 3.0F, 4.0F));
  EXPECT_EQ(route.point_count(), 2U);
  EXPECT_FLOAT_EQ(route.length(), 5.0F);
}

TEST(MovementRouteTest, ADegenerateBuildStillRecordsItsRevision) {
  MovementRoute route;
  EXPECT_FALSE(route.build(7U, 0U, 1.0F, 1.0F, {}, 0U, 1.0F, 1.0F));
  EXPECT_FALSE(route.valid());

  EXPECT_EQ(route.route_revision(), 7U);
}

TEST(MovementRouteTest, AMovingGoalKeepsTheArclengthAlreadyTravelled) {
  auto route = corner_route();
  route.advance_to(route.project(5.0F, 2.0F, 8.0F).s);
  const float travelled = route.travelled();

  route.update_final_point(5.0F, 6.0F);
  EXPECT_FLOAT_EQ(route.length(), 11.0F);
  EXPECT_FLOAT_EQ(route.travelled(), travelled);
}

TEST(RouteCorridorPlannerTest, TheOnlyWayOutMayLeadAwayFromTheGoal) {
  NavGrid::initialize(64, 64);
  auto* pathfinder = NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  // The squad starts inside a three-sided enclosure open to the west.
  for (int i = 20; i <= 36; ++i) {
    pathfinder->set_obstacle(i, 20, true);
    pathfinder->set_obstacle(i, 36, true);
    pathfinder->set_obstacle(36, i, true);
  }
  auto const start = NavGrid::grid_to_world({28, 28});
  auto const goal = NavGrid::grid_to_world({47, 28});
  constexpr auto pass = Game::Systems::Pathfinding::Passability::Light;
  auto const path =
      RouteCorridorPlanner::plan(*pathfinder, start, goal, {.passability = pass});
  ASSERT_TRUE(path.reachable());
  EXPECT_EQ(path.centerline.back(), goal);
  for (std::size_t i = 1; i < path.centerline.size(); ++i) {
    EXPECT_TRUE(pathfinder->is_world_segment_walkable(
        path.centerline[i - 1], path.centerline[i], pass, 0.0F))
        << i;
  }
}

TEST(RouteCorridorPlannerTest, OpenGroundIsWalkableWhereverItIsProbed) {
  NavGrid::initialize(64, 64);
  auto* pathfinder = NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  std::mt19937 random(7U);
  std::uniform_int_distribution<int> cell(0, 63);
  for (int i = 0; i < 40; ++i) {
    pathfinder->set_obstacle(cell(random), cell(random), true);
  }

  std::uniform_real_distribution<float> share(-1.0F, 1.0F);
  int open = 0;
  for (int i = 0; i < 2000; ++i) {
    const float reach = 1.0F + (3.0F * std::abs(share(random)));
    const QVector3D middle =
        NavGrid::grid_to_world({cell(random), cell(random)}) +
        QVector3D(0.49F * share(random), 0.0F, 0.49F * share(random));
    if (!pathfinder->is_open_ground_around(middle, reach)) {
      continue;
    }
    ++open;
    for (int probe = 0; probe < 50; ++probe) {
      EXPECT_TRUE(pathfinder->is_world_position_walkable(
          middle + QVector3D(reach * share(random), 0.0F, reach * share(random))));
    }
  }
  EXPECT_GT(open, 200);

  const QVector3D wall = NavGrid::grid_to_world({32, 32});
  pathfinder->set_obstacle(32, 32, true);
  EXPECT_FALSE(
      pathfinder->is_open_ground_around(wall + QVector3D(3.0F, 0.0F, 0.0F), 4.0F));
}

TEST(RouteCorridorPlannerTest, MembersReceiveDistinctLanesWithValidConnectors) {
  NavGrid::initialize(64, 64);
  auto* pathfinder = NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  QVector3D const center_start = NavGrid::grid_to_world({12, 32});
  QVector3D const center_destination = NavGrid::grid_to_world({52, 32});
  auto const corridor = RouteCorridorPlanner::plan(
      *pathfinder, center_start, center_destination, {.clearance = 0.25F});
  ASSERT_TRUE(corridor.reachable());

  QVector3D const left_start = center_start + QVector3D(-2.0F, 0.0F, -3.0F);
  QVector3D const right_start = center_start + QVector3D(-2.0F, 0.0F, 3.0F);
  QVector3D const left_destination = center_destination + QVector3D(2.0F, 0.0F, -3.0F);
  QVector3D const right_destination = center_destination + QVector3D(2.0F, 0.0F, 3.0F);

  auto const left = RouteCorridorPlanner::fit_lane(
      *pathfinder, corridor, left_start, left_destination, 3.0F, {.clearance = 0.25F});
  auto const right = RouteCorridorPlanner::fit_lane(*pathfinder,
                                                    corridor,
                                                    right_start,
                                                    right_destination,
                                                    -3.0F,
                                                    {.clearance = 0.25F});
  ASSERT_TRUE(left.valid());
  ASSERT_TRUE(right.valid());

  EXPECT_EQ(left.waypoints.front(), left_start);
  EXPECT_EQ(right.waypoints.front(), right_start);
  EXPECT_EQ(left.waypoints.back(), left_destination);
  EXPECT_EQ(right.waypoints.back(), right_destination);
  ASSERT_GT(left.waypoints.size(), 3U);
  ASSERT_GT(right.waypoints.size(), 3U);
  EXPECT_LT(left.waypoints[left.waypoints.size() / 2U].z(),
            right.waypoints[right.waypoints.size() / 2U].z());

  auto expect_route_clear = [&](auto const& lane) {
    for (std::size_t index = 1; index < lane.waypoints.size(); ++index) {
      EXPECT_TRUE(pathfinder->is_world_segment_walkable(
          lane.waypoints[index - 1U],
          lane.waypoints[index],
          Game::Systems::Pathfinding::Passability::Light,
          0.25F));
    }
  };
  expect_route_clear(left);
  expect_route_clear(right);
}

TEST(RouteCorridorPlannerTest, NarrowPortalDeclaresControlledLaneCompression) {
  NavGrid::initialize(64, 64);
  auto* pathfinder = NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  for (int x = 29; x <= 35; ++x) {
    for (int z = 0; z < 64; ++z) {
      if (z >= 29 && z <= 35) {
        continue;
      }
      pathfinder->set_obstacle(x, z, true);
    }
  }

  QVector3D const start = NavGrid::grid_to_world({12, 32});
  QVector3D const destination = NavGrid::grid_to_world({52, 32});
  EXPECT_FALSE(pathfinder->is_world_position_walkable(
      NavGrid::grid_to_world({32, 38}),
      Game::Systems::Pathfinding::Passability::Light,
      0.25F));
  EXPECT_FALSE(pathfinder->is_world_segment_walkable(
      start + QVector3D(0.0F, 0.0F, 12.0F),
      destination + QVector3D(0.0F, 0.0F, 12.0F),
      Game::Systems::Pathfinding::Passability::Light,
      0.25F));
  Game::Systems::RouteCorridorPlan corridor;
  corridor.id = 1U;
  corridor.centerline = {start, destination};
  ASSERT_TRUE(corridor.reachable());

  auto const lane =
      RouteCorridorPlanner::fit_lane(*pathfinder,
                                     corridor,
                                     start + QVector3D(0.0F, 0.0F, 12.0F),
                                     destination + QVector3D(0.0F, 0.0F, 12.0F),
                                     -12.0F,
                                     {.clearance = 0.25F});
  ASSERT_TRUE(lane.valid());
  EXPECT_TRUE(lane.requires_controlled_break());
  EXPECT_LT(lane.minimum_lateral_scale, 1.0F);
  EXPECT_TRUE(lane.opening_point.has_value());
  EXPECT_TRUE(lane.reform_point.has_value());
}

TEST(RouteCorridorPlannerTest, LaneScaleReformsAfterTheExitWaypoint) {
  Engine::Core::MovementComponent movement;
  MovementTestAccess::set_path(
      movement, {{0.0F, 0.0F}, {1.0F, 0.0F}, {2.0F, 0.0F}, {3.0F, 0.0F}});
  MovementTestAccess::set_route_lane_state(movement, 0.25F, 1U, 3U);

  MovementTestAccess::set_path_index(movement, 0U);
  EXPECT_FLOAT_EQ(movement.get_route_lane_scale(), 1.0F);
  MovementTestAccess::set_path_index(movement, 1U);
  EXPECT_FLOAT_EQ(movement.get_route_lane_scale(), 0.25F);
  MovementTestAccess::set_path_index(movement, 2U);
  EXPECT_FLOAT_EQ(movement.get_route_lane_scale(), 0.25F);
  MovementTestAccess::set_path_index(movement, 3U);
  EXPECT_FLOAT_EQ(movement.get_route_lane_scale(), 1.0F);
}

namespace {

class MovementMotorTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::initialize_default_content(
        Game::Systems::NationRegistry::instance());
    NavGrid::initialize(k_map, k_map);
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);

    Game::Map::MapDefinition map;
    map.grid.width = k_map;
    map.grid.height = k_map;
    map.grid.tile_size = 1.0F;
    map.biome.procedural_boulders_enabled = false;
    map.biome.procedural_iron_ore_enabled = false;
    map.biome.procedural_trees_enabled = false;

    m_session = std::make_unique<SessionContext>();
    m_session->world().set_presentation_enabled(false);
    m_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
    m_session->owners().register_owner_with_id(
        k_owner, Game::Systems::OwnerType::Player, "carthage");
    m_session->owners().set_owner_team(k_owner, 1);
    Game::Systems::initialize_default_content(m_session->nations());
    Game::Systems::register_runtime_systems(m_session->world());
    m_session->terrain().initialize(map);
    NavGrid::initialize(k_map, k_map);
  }

  void TearDown() override {
    m_scope.reset();
    m_session.reset();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
  }

  void reset_session() {
    m_scope.reset();
    m_session.reset();
    SetUp();
  }

  static auto world_of(int grid_x, int grid_z) -> QVector3D {
    return NavGrid::grid_to_world(Point(grid_x, grid_z));
  }

  auto spawn(Game::Units::SpawnType type, const QVector3D& position) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = position;
    params.player_id = k_owner;
    params.spawn_type = type;
    params.nation_id = Game::Systems::NationID::Carthage;
    auto unit = m_factory->create(type, m_session->world(), params);
    return unit ? unit->id() : 0;
  }

  void block_cell(int grid_x, int grid_z) {
    const auto position = world_of(grid_x, grid_z);
    auto* entity = m_session->world().create_entity();
    entity->add_component<TransformComponent>(position.x(), 0.0F, position.z());
    auto* unit = entity->add_component<UnitComponent>(400, 400, 0.0F, 0.0F);
    unit->owner_id = k_owner;
    unit->spawn_type = Game::Units::SpawnType::WallSegment;
    entity->add_component<Engine::Core::BuildingComponent>();
    Game::Systems::BuildingCollisionRegistry::instance().register_building(
        entity->get_id(),
        "wall_segment",
        position.x(),
        position.z(),
        k_owner,
        {.width = 1.0F, .depth = 1.0F});
  }

  void seal_column(int grid_x) {
    for (int grid_z = 0; grid_z < k_map; ++grid_z) {
      block_cell(grid_x, grid_z);
    }
    auto* pathfinder = NavGrid::get_pathfinder();
    pathfinder->mark_navigation_grid_dirty();
    pathfinder->update_navigation_grid();
  }

  void run_for(double seconds) {
    const double step = m_session->clock().tick_seconds();
    for (double elapsed = 0.0; elapsed < seconds; elapsed += step) {
      m_session->clock().advance(step);
      while (m_session->clock().consume_tick()) {
        m_session->world().update(static_cast<float>(step));
      }
    }
  }

  auto position_of(EntityID id) -> QVector3D {
    auto* entity = m_session->world().get_entity(id);
    const auto* transform =
        entity == nullptr ? nullptr : entity->get_component<TransformComponent>();
    return transform == nullptr
               ? QVector3D()
               : QVector3D(transform->position.x, 0.0F, transform->position.z);
  }

  auto facts_of(EntityID id) -> const MovementFactsComponent* {
    auto* entity = m_session->world().get_entity(id);
    return entity == nullptr ? nullptr
                             : entity->get_component<MovementFactsComponent>();
  }

  static constexpr int k_map = 48;
  static constexpr int k_owner = 1;

  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
  std::unique_ptr<SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
};

} // namespace

TEST_F(MovementMotorTest, AnUnreachableGoalEndsInADeclaredOutcome) {
  seal_column(30);
  const EntityID id = spawn(Game::Units::SpawnType::Spearman, world_of(20, 24));
  ASSERT_NE(id, 0U);

  CommandService::move_unit(m_session->world(), id, world_of(40, 24));
  run_for(20.0);

  const auto* facts = facts_of(id);
  ASSERT_NE(facts, nullptr);
  EXPECT_FALSE(Engine::Core::is_active_movement_state(facts->progress.state))
      << "the order is still "
      << Engine::Core::movement_state_name(facts->progress.state)
      << " twenty seconds after the goal proved unreachable";

  auto* entity = m_session->world().get_entity(id);
  ASSERT_NE(entity, nullptr);
  const auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  EXPECT_FALSE(movement->get_has_target());
}

TEST_F(MovementMotorTest, AnElephantWindsUpInsteadOfLeapingToSpeed) {
  const EntityID id = spawn(Game::Units::SpawnType::Elephant, world_of(10, 24));
  ASSERT_NE(id, 0U);

  CommandService::move_unit(m_session->world(), id, world_of(50, 24));
  const double step = m_session->clock().tick_seconds();
  QVector3D last = position_of(id);
  float last_speed = 0.0F;
  float peak_gain_per_second = 0.0F;
  float peak_speed = 0.0F;
  for (int tick = 0; tick < 240; ++tick) {
    run_for(step);
    const QVector3D now = position_of(id);
    const float speed =
        std::hypot(now.x() - last.x(), now.z() - last.z()) / static_cast<float>(step);
    peak_gain_per_second =
        std::max(peak_gain_per_second, (speed - last_speed) / static_cast<float>(step));
    peak_speed = std::max(peak_speed, speed);
    last_speed = speed;
    last = now;
  }
  EXPECT_LE(peak_gain_per_second,
            Game::Units::body_acceleration(Game::Units::SpawnType::Elephant) + 0.3F)
      << "the elephant leapt to speed instead of winding up";
  EXPECT_GT(peak_speed, 1.4F) << "the ramp never let the elephant reach travel speed";
}

TEST_F(MovementMotorTest, AnElephantTurnsItsBodyInsteadOfDriftingSideways) {
  const EntityID id = spawn(Game::Units::SpawnType::Elephant, world_of(8, 12));
  ASSERT_NE(id, 0U);

  CommandService::move_unit(m_session->world(), id, world_of(40, 12));
  run_for(5.0);
  CommandService::move_unit(m_session->world(), id, world_of(20, 44));

  const double step = m_session->clock().tick_seconds();
  QVector3D last = position_of(id);
  float worst_slip_degrees = 0.0F;
  float turned_distance = 0.0F;
  for (int tick = 0; tick < 360; ++tick) {
    run_for(step);
    const QVector3D now = position_of(id);
    const float dx = now.x() - last.x();
    const float dz = now.z() - last.z();
    const float travelled = std::hypot(dx, dz);
    last = now;
    if (travelled / static_cast<float>(step) < 0.3F) {
      continue;
    }
    turned_distance += travelled;
    const auto* transform =
        m_session->world().get_entity(id)->get_component<TransformComponent>();
    const float travel_yaw = std::atan2(dx, dz) * 180.0F / 3.14159265F;
    const float slip =
        std::abs(std::remainder(travel_yaw - transform->rotation.y, 360.0F));
    worst_slip_degrees = std::max(worst_slip_degrees, slip);
  }
  EXPECT_GT(turned_distance, 3.0F) << "the elephant never set off on the new heading";
  EXPECT_LT(worst_slip_degrees, 12.0F)
      << "the elephant slid sideways relative to where its body faced";
}

TEST_F(MovementMotorTest, AnElephantOrderedAwayFromItsFacingStillSetsOff) {
  const EntityID id = spawn(Game::Units::SpawnType::Elephant, world_of(36, 24));
  ASSERT_NE(id, 0U);
  auto* transform =
      m_session->world().get_entity(id)->get_component<TransformComponent>();
  transform->rotation.y = 90.0F;
  transform->desired_yaw = 90.0F;
  transform->has_desired_yaw = true;

  CommandService::move_unit(m_session->world(), id, world_of(8, 24));
  const QVector3D start = position_of(id);
  const double step = m_session->clock().tick_seconds();
  for (int tick = 0; tick < 300; ++tick) {
    transform->desired_yaw = 90.0F;
    transform->has_desired_yaw = true;
    run_for(step);
  }
  EXPECT_LT(position_of(id).x(), start.x() - 4.0F)
      << "an elephant whose resting facing points away from its route turned back to "
         "that facing every tick and never left the spot (Zama, 21 Oct 2026)";
}

TEST_F(MovementMotorTest, AnElephantKeepsTheHeadingOfItsAvoidanceStep) {
  const EntityID elephant = spawn(Game::Units::SpawnType::Elephant, world_of(24, 24));
  ASSERT_NE(elephant, 0U);
  auto& world = m_session->world();
  CommandService::move_unit(world, elephant, world_of(40, 24));
  auto* entity = world.get_entity(elephant);
  auto* transform = entity->get_component<TransformComponent>();
  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* unit = entity->get_component<UnitComponent>();
  auto* facts = Engine::Core::get_or_add_component<MovementFactsComponent>(entity);
  transform->rotation.y = 45.0F;
  movement->set_manual_velocity(1.0F, 1.0F);
  facts->last_accepted_speed = std::sqrt(2.0F);
  facts->desired.valid = true;
  facts->desired.heading_x = 1.0F;
  facts->desired.heading_z = 0.0F;
  facts->desired.velocity_x = unit->speed;
  facts->steering.valid = true;
  facts->steering.velocity_x = unit->speed / std::sqrt(2.0F);
  facts->steering.velocity_z = unit->speed / std::sqrt(2.0F);

  const QVector3D before = position_of(elephant);
  Game::Systems::Mover mover{world,
                             *entity,
                             *transform,
                             *movement,
                             *unit,
                             *facts,
                             1.0F / 60.0F,
                             before.x(),
                             before.z()};
  Game::Systems::MovementSystem::Motor::drive(mover);
  const QVector3D step = position_of(elephant) - before;
  ASSERT_GT(step.length(), 0.0F);
  const float travel_yaw = std::atan2(step.x(), step.z()) * 180.0F / 3.14159265F;
  EXPECT_NEAR(std::remainder(transform->rotation.y - travel_yaw, 360.0F), 0.0F, 0.05F)
      << "the facing pass turned the elephant away from the avoidance step its motor "
         "took";
}

TEST_F(MovementMotorTest, AUnitBoxedInByBuildingsWalksOutWhenOrdered) {
  for (int offset = 21; offset <= 27; ++offset) {
    block_cell(offset, 21);
    block_cell(offset, 27);
    block_cell(21, offset);
    block_cell(27, offset);
  }
  auto* pathfinder = NavGrid::get_pathfinder();
  pathfinder->mark_navigation_grid_dirty();
  pathfinder->update_navigation_grid();

  const EntityID id = spawn(Game::Units::SpawnType::Spearman, world_of(24, 24));
  ASSERT_NE(id, 0U);
  CommandService::move_unit(m_session->world(), id, world_of(40, 24));
  run_for(20.0);

  EXPECT_GT(position_of(id).x(), world_of(32, 24).x())
      << "the unit stayed sealed inside the buildings raised around it";
}

TEST_F(MovementMotorTest, AFootSoldierStillStepsOffAtOnce) {
  const EntityID id = spawn(Game::Units::SpawnType::Spearman, world_of(10, 24));
  ASSERT_NE(id, 0U);

  CommandService::move_unit(m_session->world(), id, world_of(50, 24));
  run_for(0.6);
  const QVector3D start = position_of(id);
  run_for(0.25);
  const QVector3D now = position_of(id);
  const float speed = std::hypot(now.x() - start.x(), now.z() - start.z()) / 0.25F;
  EXPECT_GT(speed, 1.0F) << "an unramped body type should be at travel speed "
                            "once it has turned to face its goal";
}

TEST_F(MovementMotorTest, AWallDoesNotStopTravelAlongIt) {
  seal_column(30);
  const EntityID id = spawn(Game::Units::SpawnType::Spearman, world_of(28, 10));
  ASSERT_NE(id, 0U);

  CommandService::move_unit(m_session->world(), id, world_of(29, 40));
  run_for(12.0);

  EXPECT_GT(position_of(id).z(), world_of(28, 24).z())
      << "the body stopped at the wall instead of travelling along it";
}

TEST_F(MovementMotorTest, AnOpenGroundOrderProducesNoFindings) {
  const EntityID id = spawn(Game::Units::SpawnType::Spearman, world_of(10, 24));
  ASSERT_NE(id, 0U);

  Engine::Core::MovementTraceManifest manifest;
  manifest.scenario = "open_ground_single_troop";
  manifest.fixed_step_seconds = static_cast<float>(m_session->clock().tick_seconds());
  const Engine::Core::ScopedMovementTrace trace(manifest);

  CommandService::move_unit(m_session->world(), id, world_of(38, 24));
  run_for(30.0);

  Engine::Core::MovementGateThresholds thresholds;
  thresholds.fixed_step_seconds = manifest.fixed_step_seconds;
  const auto analysis = Engine::Core::analyze_active_movement_trace(thresholds);
  EXPECT_TRUE(analysis.passed()) << Engine::Core::format_movement_findings(analysis)
                                 << Engine::Core::format_movement_summary(analysis);

  EXPECT_GT(position_of(id).x(), world_of(36, 24).x());
}

TEST_F(MovementMotorTest, CrossingStreamsBothClearWithoutFindings) {
  Engine::Core::MovementTraceManifest manifest;
  manifest.scenario = "crossing_streams";
  manifest.fixed_step_seconds = static_cast<float>(m_session->clock().tick_seconds());
  const Engine::Core::ScopedMovementTrace trace(manifest);

  std::vector<EntityID> eastbound;
  std::vector<EntityID> northbound;
  for (int index = 0; index < 4; ++index) {
    eastbound.push_back(
        spawn(Game::Units::SpawnType::Spearman, world_of(10, 18 + index * 5)));
    northbound.push_back(
        spawn(Game::Units::SpawnType::Spearman, world_of(18 + index * 5, 10)));
  }

  std::vector<QVector3D> east_targets;
  std::vector<QVector3D> north_targets;
  for (int index = 0; index < 4; ++index) {
    east_targets.push_back(world_of(38, 18 + index * 5));
    north_targets.push_back(world_of(18 + index * 5, 38));
  }
  CommandService::move_units(m_session->world(), eastbound, east_targets);
  CommandService::move_units(m_session->world(), northbound, north_targets);

  run_for(45.0);

  Engine::Core::MovementGateThresholds thresholds;
  thresholds.fixed_step_seconds = manifest.fixed_step_seconds;
  const auto analysis = Engine::Core::analyze_active_movement_trace(thresholds);
  EXPECT_TRUE(analysis.passed()) << Engine::Core::format_movement_findings(analysis)
                                 << Engine::Core::format_movement_summary(analysis);

  for (const auto id : eastbound) {
    EXPECT_GT(position_of(id).x(), world_of(34, 24).x())
        << "an eastbound member never crossed";
  }
  for (const auto id : northbound) {
    EXPECT_GT(position_of(id).z(), world_of(24, 34).z())
        << "a northbound member never crossed";
  }
}

TEST_F(MovementMotorTest, OpenGroundTravelIsUnconstrainedBesideACrowd) {
  std::vector<EntityID> crowd;
  for (int index = 0; index < 8; ++index) {
    crowd.push_back(spawn(Game::Units::SpawnType::Spearman, world_of(20 + index, 8)));
  }
  const EntityID lone = spawn(Game::Units::SpawnType::Spearman, world_of(10, 30));
  ASSERT_NE(lone, 0U);

  std::vector<QVector3D> crowd_targets(crowd.size(), world_of(24, 16));
  CommandService::move_units(m_session->world(), crowd, crowd_targets);
  CommandService::move_unit(m_session->world(), lone, world_of(38, 30));

  run_for(6.0);

  const auto* facts = facts_of(lone);
  ASSERT_NE(facts, nullptr);
  EXPECT_EQ(facts->steering.result, Engine::Core::SteeringResult::Unconstrained)
      << "an untroubled body was steered by a crowd it will never meet";
  EXPECT_NEAR(facts->steering.correction_x, 0.0F, 1.0e-4F);
  EXPECT_NEAR(facts->steering.correction_z, 0.0F, 1.0e-4F);
}

TEST_F(MovementMotorTest, HeadOnBodiesPassEachOtherInsteadOfJamming) {
  const EntityID west = spawn(Game::Units::SpawnType::Spearman, world_of(16, 24));
  const EntityID east = spawn(Game::Units::SpawnType::Spearman, world_of(32, 24));
  ASSERT_NE(west, 0U);
  ASSERT_NE(east, 0U);

  CommandService::move_unit(m_session->world(), west, world_of(34, 24));
  CommandService::move_unit(m_session->world(), east, world_of(14, 24));

  float closest_approach = std::numeric_limits<float>::max();
  const double step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 12.0; elapsed += step) {
    m_session->clock().advance(step);
    while (m_session->clock().consume_tick()) {
      m_session->world().update(static_cast<float>(step));
    }
    const QVector3D separation = position_of(west) - position_of(east);
    closest_approach =
        std::min(closest_approach, std::hypot(separation.x(), separation.z()));
  }

  EXPECT_GT(position_of(west).x(), world_of(30, 24).x())
      << "the westward body never got past the one walking at it";
  EXPECT_LT(position_of(east).x(), world_of(18, 24).x())
      << "the eastward body never got past the one walking at it";
  EXPECT_GT(closest_approach, 0.1F) << "the two bodies passed through the same ground";
}

TEST_F(MovementMotorTest, RepeatedRunsAgreeOnTheMovementDigest) {
  auto capture = [this]() {
    reset_session();
    Engine::Core::MovementTraceManifest manifest;
    manifest.scenario = "crowd_digest";
    const Engine::Core::ScopedMovementTrace trace(manifest);

    std::vector<EntityID> crowd;
    for (int index = 0; index < 9; ++index) {
      crowd.push_back(spawn(Game::Units::SpawnType::Spearman,
                            world_of(14 + (index % 3), 22 + (index / 3))));
    }
    std::vector<QVector3D> targets;
    for (std::size_t index = 0; index < crowd.size(); ++index) {
      targets.push_back(
          world_of(34 + static_cast<int>(index % 3), 22 + static_cast<int>(index / 3)));
    }
    CommandService::move_units(m_session->world(), crowd, targets);
    run_for(20.0);

    auto& sink = Engine::Core::MovementTrace::instance();
    const auto digest =
        Engine::Core::movement_digest(sink.troop_samples(), sink.soldier_samples());
    return digest;
  };

  const auto first = capture();
  const auto second = capture();
  EXPECT_EQ(first, second) << "the same command stream produced two behaviours";
}
