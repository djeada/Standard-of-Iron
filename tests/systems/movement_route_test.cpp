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
#include "game/core/route.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/default_content.h"
#include "game/systems/movement/command_service.h"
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

namespace {

using Engine::Core::EntityID;
using Engine::Core::MovementFactsComponent;
using Engine::Core::MovementOrderState;
using Engine::Core::PlanarPoint;
using Engine::Core::Route;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Game::Session::SessionContext;
using Game::Systems::CommandService;
using Game::Systems::NavGrid;
using Game::Systems::Point;
using Game::Systems::RouteCorridorPlanner;

auto corner_route() -> Route {
  Route route;
  route.lay({0.0F, 0.0F}, {5.0F, 0.0F});
  route.go_on_to({5.0F, 5.0F});
  return route;
}

constexpr auto k_always_clear = [](PlanarPoint, PlanarPoint) {
  return true;
};
constexpr auto k_never_clear = [](PlanarPoint, PlanarPoint) {
  return false;
};

} // namespace

TEST(RouteTest, ItsLengthIsTheSumOfItsLegs) {
  const auto route = corner_route();
  EXPECT_EQ(route.corners().size(), 3U);
  EXPECT_FLOAT_EQ(route.length(), 10.0F);
  EXPECT_FLOAT_EQ(route.remaining(), 10.0F);
}

TEST(RouteTest, NobodyWalksBackAlongIt) {
  auto route = corner_route();

  route.advance_to(route.project({4.0F, 0.0F}, 6.0F).along);
  const float advanced = route.travelled();
  EXPECT_NEAR(advanced, 4.0F, 1.0e-3F);

  route.advance_to(route.project({1.0F, 0.0F}, 6.0F).along);
  EXPECT_GE(route.travelled(), advanced);
}

TEST(RouteTest, TheNearestPlaceIsLookedForAheadAndWithinTheWindow) {
  auto route = corner_route();
  route.advance_to(route.project({5.0F, 4.0F}, 12.0F).along);
  EXPECT_NEAR(route.travelled(), 9.0F, 1.0e-3F);

  EXPECT_GE(route.project({1.0F, 0.0F}, 1.0F).along, 9.0F);
}

TEST(RouteTest, WhoeverIsBesideItIsThatFarAside) {
  const auto projection = corner_route().project({2.0F, 1.5F}, 6.0F);
  EXPECT_NEAR(projection.along, 2.0F, 1.0e-3F);
  EXPECT_NEAR(projection.aside, 1.5F, 1.0e-3F);
}

TEST(RouteTest, TheCornersAheadGetFewerOnTheWay) {
  auto route = corner_route();
  EXPECT_EQ(route.corners_ahead().size(), 2U);
  EXPECT_EQ(route.next_corner(), (PlanarPoint{5.0F, 0.0F}));
  EXPECT_FALSE(route.on_last_leg());

  route.advance_to(6.0F);
  EXPECT_EQ(route.next_corner(), (PlanarPoint{5.0F, 5.0F}));
  EXPECT_TRUE(route.on_last_leg());

  route.advance_to(10.0F);
  EXPECT_EQ(route.next_corner(), route.end()) << "at the end there is still the end";
}

TEST(RouteTest, SteeringNeverAimsPastTheCorner) {
  const auto route = corner_route();

  EXPECT_NEAR(route.next_corner_after(2.0F), 5.0F, 1.0e-3F);
  EXPECT_NEAR(route.next_corner_after(5.0F), 10.0F, 1.0e-3F);

  const auto tangent = route.tangent_at(2.0F);
  EXPECT_NEAR(tangent.x, 1.0F, 1.0e-3F);
  EXPECT_NEAR(tangent.z, 0.0F, 1.0e-3F);
}

TEST(RouteTest, TheAimLooksPastCloseCornersOnlyWhereTheWayIsClear) {
  Route route;
  route.lay({0.0F, 0.0F}, {1.0F, 0.4F});
  for (int step = 2; step <= 12; ++step) {
    route.go_on_to({static_cast<float>(step), (step % 2 == 1) ? 0.4F : 0.0F});
  }
  route.advance_to(route.project({0.8F, 0.3F}, 2.0F).along);

  auto const heading_from = [&](PlanarPoint here) {
    auto const aim =
        route.point_at(route.steering_aim(here, 1.6F, 1.2F, k_always_clear));
    return std::atan2(aim.x - here.x, aim.z - here.z) * 180.0F / 3.14159265F;
  };
  float const left = heading_from({0.8F, 0.38F});
  float const right = heading_from({0.8F, 0.22F});
  EXPECT_LT(std::fabs(left - right), 15.0F)
      << "a 16 cm sideways nudge swung the aim by " << std::fabs(left - right)
      << " degrees";
  EXPECT_GT(route.steering_aim({0.8F, 0.3F}, 1.6F, 1.2F, k_always_clear),
            route.next_corner_after(route.travelled()))
      << "with the way clear the aim still stopped at the nearest corner";
  EXPECT_LE(route.steering_aim({0.8F, 0.3F}, 1.6F, 1.2F, k_never_clear),
            route.next_corner_after(route.travelled()) + 1.0e-4F)
      << "the aim went past a corner the body cannot see round";
}

TEST(RouteTest, ANonFiniteLookaheadStillAimsDownTheRoute) {
  const auto route = corner_route();
  float const nan = std::numeric_limits<float>::quiet_NaN();
  EXPECT_GT(route.steering_aim({0.0F, 0.0F}, nan, nan, k_always_clear),
            route.travelled() + 0.1F)
      << "a non-finite look-ahead put the aim point on the body";
}

TEST(RouteTest, WhoeverStandsAtItsEndHasNothingLeftToWalk) {
  Route route;
  EXPECT_FALSE(route.is_laid());
  route.lay({1.0F, 1.0F}, {1.0F, 1.0F});
  EXPECT_TRUE(route.is_laid());
  EXPECT_FLOAT_EQ(route.remaining(), 0.0F);
  EXPECT_EQ(route.tangent_at(0.0F), PlanarPoint{});
}

TEST(RouteTest, ABreakoutIsOverOnceTheFirstLegIsBehind) {
  Route route;
  route.lay({0.0F, 0.0F}, {3.0F, 0.0F}, Route::FirstLeg::BreaksOut);
  route.go_on_to({9.0F, 0.0F});
  EXPECT_TRUE(route.is_breaking_out());
  route.advance_to(3.0F);
  EXPECT_FALSE(route.is_breaking_out());

  route.lay({3.0F, 0.0F}, {9.0F, 0.0F});
  EXPECT_FALSE(route.is_breaking_out());
}

namespace {

using Game::Systems::Pathfinding;
constexpr float k_company = 2.4F;
constexpr float k_one_man = 0.3F;

auto bare_ground() -> Pathfinding& {
  NavGrid::initialize(64, 64);
  auto& ground = *NavGrid::get_pathfinder();
  ground.update_navigation_grid();
  return ground;
}

// Everything from one column to another but the rows between.
void wall_with_a_gap(Pathfinding& ground, int from_x, int to_x, int from_z, int to_z) {
  for (int x = from_x; x <= to_x; ++x) {
    for (int z = 0; z < 64; ++z) {
      ground.set_obstacle(x, z, z < from_z || z > to_z);
    }
  }
}

// Every ten centimetres of the walk from the start round these corners.
auto walked(QVector3D here,
            const std::vector<QVector3D>& corners) -> std::vector<QVector3D> {
  std::vector<QVector3D> places;
  for (const auto& corner : corners) {
    int const steps = 1 + static_cast<int>((corner - here).length() / 0.1F);
    for (int step = 1; step <= steps; ++step) {
      places.push_back(here + ((corner - here) *
                               (static_cast<float>(step) / static_cast<float>(steps))));
    }
    here = corner;
  }
  return places;
}

// The rows, lowest and highest, on which a walk passes between two columns.
auto rows_between(const std::vector<QVector3D>& places,
                  int from_x,
                  int to_x) -> std::pair<float, float> {
  std::pair rows{64.0F, 0.0F};
  auto const corner = NavGrid::grid_to_world({0, 0});
  for (const auto& place : places) {
    if (place.x() - corner.x() >= static_cast<float>(from_x) &&
        place.x() - corner.x() <= static_cast<float>(to_x)) {
      rows.first = std::min(rows.first, place.z() - corner.z());
      rows.second = std::max(rows.second, place.z() - corner.z());
    }
  }
  return rows;
}

void expect_open_for_one_man(const Pathfinding& ground,
                             QVector3D here,
                             const std::vector<QVector3D>& corners) {
  for (const auto& corner : corners) {
    EXPECT_TRUE(ground.is_world_segment_walkable(
        here, corner, Pathfinding::Passability::Light, k_one_man))
        << here.x() << "," << here.z() << " to " << corner.x() << "," << corner.z();
    here = corner;
  }
}

} // namespace

TEST(RouteCorridorPlannerTest, TheOnlyWayOutMayLeadAwayFromTheGoal) {
  auto& ground = bare_ground();
  // The squad starts inside a three-sided enclosure open to the west.
  for (int i = 20; i <= 36; ++i) {
    ground.set_obstacle(i, 20, true);
    ground.set_obstacle(i, 36, true);
    ground.set_obstacle(36, i, true);
  }
  auto const start = NavGrid::grid_to_world({28, 28});
  auto const goal = NavGrid::grid_to_world({47, 28});
  for (float const clearance : {k_one_man, k_company}) {
    auto const corners =
        RouteCorridorPlanner::plan(ground, start, goal, {.clearance = clearance});
    ASSERT_FALSE(corners.empty());
    EXPECT_EQ(corners.back(), goal);
    EXPECT_LE(corners.size(), 8U);
    expect_open_for_one_man(ground, start, corners);
  }
}

TEST(RouteCorridorPlannerTest, ARoadIsStraightWhereNothingStands) {
  auto& ground = bare_ground();
  wall_with_a_gap(ground, 60, 62, 1, 0);
  auto const goal = NavGrid::grid_to_world({50, 41});
  auto const corners = RouteCorridorPlanner::plan(
      ground, NavGrid::grid_to_world({8, 20}), goal, {.clearance = k_company});
  EXPECT_EQ(corners, std::vector{goal});
}

TEST(RouteCorridorPlannerTest, ARoadGoesDownTheMiddleOfAPass) {
  auto& ground = bare_ground();
  wall_with_a_gap(ground, 28, 36, 30, 34);
  auto const start = NavGrid::grid_to_world({12, 20});
  auto const corners = RouteCorridorPlanner::plan(
      ground, start, NavGrid::grid_to_world({52, 44}), {.clearance = k_company});
  ASSERT_FALSE(corners.empty());
  EXPECT_LE(corners.size(), 4U);
  auto const [lowest, highest] = rows_between(walked(start, corners), 28, 36);
  EXPECT_GE(lowest, 31.4F);
  EXPECT_LE(highest, 32.6F);
  expect_open_for_one_man(ground, start, corners);
}

TEST(RouteCorridorPlannerTest, EvenAStraightWayThroughAPassKeepsOffItsSides) {
  auto& ground = bare_ground();
  wall_with_a_gap(ground, 28, 36, 28, 36);
  auto const start = NavGrid::grid_to_world({12, 29});
  auto const goal = NavGrid::grid_to_world({52, 29});
  ASSERT_TRUE(ground.is_world_segment_walkable(
      start, goal, Pathfinding::Passability::Light, k_one_man));

  auto const corners =
      RouteCorridorPlanner::plan(ground, start, goal, {.clearance = k_company});
  auto const [lowest, highest] = rows_between(walked(start, corners), 28, 36);
  EXPECT_GE(lowest, 27.5F + k_company);
  EXPECT_LE(highest, 36.5F - k_company);
  EXPECT_EQ(corners.back(), goal);
}

TEST(RouteCorridorPlannerTest, ARoadLeavesACompanyItsWidthBesideAHouse) {
  auto& ground = bare_ground();
  for (int x = 20; x <= 44; ++x) {
    for (int z = 30; z <= 34; ++z) {
      ground.set_obstacle(x, z, true);
    }
  }
  auto const start = NavGrid::grid_to_world({8, 28});
  auto const goal = NavGrid::grid_to_world({56, 28});
  auto const corners =
      RouteCorridorPlanner::plan(ground, start, goal, {.clearance = k_company});
  auto const nearest = rows_between(walked(start, corners), 20, 44).second;
  EXPECT_LE(nearest, 29.5F - k_company);
  EXPECT_LE(corners.size(), 4U);

  EXPECT_EQ(RouteCorridorPlanner::plan(ground, start, goal, {.clearance = k_one_man}),
            std::vector{goal})
      << "a man alone needs no more room than there is";
}

TEST(RouteCorridorPlannerTest, ATreeInAPassDoesNotBendTheRoadOfTheOthers) {
  auto& ground = bare_ground();
  wall_with_a_gap(ground, 20, 44, 28, 36);
  auto const start = NavGrid::grid_to_world({8, 32});
  auto const goal = NavGrid::grid_to_world({56, 32});
  EXPECT_EQ(RouteCorridorPlanner::plan(ground, start, goal, {.clearance = k_company}),
            std::vector{goal});

  ground.set_obstacle(32, 32, true);
  auto const corners =
      RouteCorridorPlanner::plan(ground, start, goal, {.clearance = k_company});
  expect_open_for_one_man(ground, start, corners);
  EXPECT_EQ(corners.back(), goal);
  auto const before = rows_between(walked(start, corners), 20, 26);
  EXPECT_GE(before.first, 31.0F) << "the whole pass gave way to one thing in it";
  EXPECT_LE(before.second, 33.0F) << "the whole pass gave way to one thing in it";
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

TEST(RouteCorridorPlannerTest, ThoseWhoGoTogetherPassAWideGapSideBySide) {
  auto& ground = bare_ground();
  wall_with_a_gap(ground, 29, 35, 25, 39);
  auto const start = NavGrid::grid_to_world({12, 32});
  auto const goal = NavGrid::grid_to_world({52, 32});
  auto const common =
      RouteCorridorPlanner::lay(ground, start, goal, {.clearance = k_company});
  ASSERT_GE(common.size(), 2U);

  float previous = 0.0F;
  for (float const row : {-4.0F, 0.0F, 4.0F}) {
    QVector3D const beside(0.0F, 0.0F, row);
    auto const corners = RouteCorridorPlanner::plan_beside(
        ground, common, start + beside, goal + beside, -row, {.clearance = k_company});
    ASSERT_FALSE(corners.empty());
    EXPECT_EQ(corners.back(), goal + beside);
    expect_open_for_one_man(ground, start + beside, corners);
    auto const [lowest, highest] =
        rows_between(walked(start + beside, corners), 29, 35);
    EXPECT_GE(lowest, previous + 2.0F) << "on top of the one before";
    EXPECT_GE(lowest, 24.5F + k_company);
    EXPECT_LE(highest, 39.5F - k_company);
    previous = highest;
  }
}

TEST(RouteCorridorPlannerTest, ALaneClosesUpWhereItDoesNotFit) {
  auto& ground = bare_ground();
  wall_with_a_gap(ground, 29, 35, 29, 35);
  auto const start = NavGrid::grid_to_world({12, 32});
  auto const goal = NavGrid::grid_to_world({52, 32});
  QVector3D const beside(0.0F, 0.0F, 12.0F);
  auto const common =
      RouteCorridorPlanner::lay(ground, start, goal, {.clearance = k_one_man});

  auto const corners = RouteCorridorPlanner::plan_beside(
      ground, common, start + beside, goal + beside, -12.0F, {.clearance = k_one_man});
  ASSERT_FALSE(corners.empty());
  EXPECT_EQ(corners.back(), goal + beside);
  expect_open_for_one_man(ground, start + beside, corners);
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
    Game::Systems::BuildingCollisionRegistry::instance().register_footprint(
        {position.x(), position.z(), 1.0F, 1.0F, k_owner, entity->get_id(), 0.0F});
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
  using Game::Units::SpawnType;
  struct Meeting {
    SpawnType type;
    float room;
  };
  // The men of a company make way one by one. An elephant has to go round the other.
  for (auto const& meeting :
       {Meeting{SpawnType::Spearman, 0.0F}, Meeting{SpawnType::Elephant, 0.5F}}) {
    reset_session();
    const EntityID west = spawn(meeting.type, world_of(16, 24));
    const EntityID east = spawn(meeting.type, world_of(32, 24));
    ASSERT_NE(west, 0U);
    ASSERT_NE(east, 0U);

    CommandService::move_unit(m_session->world(), west, world_of(34, 24));
    CommandService::move_unit(m_session->world(), east, world_of(14, 24));

    float closest_approach = std::numeric_limits<float>::max();
    const double step = m_session->clock().tick_seconds();
    for (double elapsed = 0.0; elapsed < 20.0; elapsed += step) {
      m_session->clock().advance(step);
      while (m_session->clock().consume_tick()) {
        m_session->world().update(static_cast<float>(step));
      }
      const QVector3D separation = position_of(west) - position_of(east);
      closest_approach =
          std::min(closest_approach, std::hypot(separation.x(), separation.z()));
    }

    EXPECT_GT(position_of(west).x(), world_of(30, 24).x())
        << "the one bound east never got past the other";
    EXPECT_LT(position_of(east).x(), world_of(18, 24).x())
        << "the one bound west never got past the other";
    EXPECT_GE(closest_approach, meeting.room)
        << "the two bodies passed through the same ground";
  }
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
