#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "game/core/component_core.h"
#include "game/core/entity.h"
#include "game/core/movement_trace.h"
#include "game/core/system_schedule.h"
#include "game/core/world.h"
#include "game/core/world_motion_presentation.h"
#include "game/session/session_context.h"
#include "game/systems/movement/body_contact_system.h"
#include "game/systems/movement/local_avoidance_system.h"
#include "game/systems/movement/movement_pipeline.h"
#include "game/systems/movement/movement_system.h"
#include "game/systems/movement/route_follow_system.h"
#include "game/systems/movement/unit_traversal_layout_system.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/runtime_system_registry.h"
#include "game/util/planar_math.h"

namespace {

using Engine::Core::MovementComponent;
using Engine::Core::MovementFactsComponent;
using Engine::Core::MovementOrderState;
using Engine::Core::MovementTrace;
using Engine::Core::MovementTraceManifest;
using Engine::Core::ScopedMovementTrace;
using Engine::Core::SystemPhase;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Engine::Core::World;
using Game::Session::ScopedSession;
using Game::Session::SessionContext;

template <typename ComponentType>
auto writes(const Engine::Core::SystemAccess& access) -> bool {
  const auto id = Engine::Core::component_type_id<ComponentType>();
  return std::find(access.writes.begin(), access.writes.end(), id) !=
         access.writes.end();
}

auto find_repo_root() -> std::filesystem::path {
  std::filesystem::path current = std::filesystem::current_path();
  for (int depth = 0; depth < 8; ++depth) {
    if (std::filesystem::exists(current / "CMakeLists.txt") &&
        std::filesystem::exists(current / "game")) {
      return current;
    }
    if (!current.has_parent_path()) {
      break;
    }
    current = current.parent_path();
  }
  return std::filesystem::current_path();
}

auto read_source(const std::string& relative) -> std::string {
  std::ifstream stream(find_repo_root() / relative);
  std::ostringstream buffer;
  buffer << stream.rdbuf();
  return buffer.str();
}

template <typename SystemType>
auto index_of_system(World& world) -> std::size_t {
  const auto& systems = world.systems();
  for (std::size_t index = 0; index < systems.size(); ++index) {
    if (dynamic_cast<const SystemType*>(systems[index].get()) != nullptr) {
      return index;
    }
  }
  return std::string::npos;
}

} // namespace

TEST(MovementStageOwnershipTest, TheRouteFollowerNeverMovesABody) {
  const auto access = Game::Systems::RouteFollowSystem{}.access();
  EXPECT_TRUE(writes<MovementFactsComponent>(access));
  EXPECT_TRUE(writes<MovementComponent>(access));
  EXPECT_FALSE(writes<TransformComponent>(access))
      << "the route follower published an intent and also moved the body";
}

TEST(MovementStageOwnershipTest, SteeringWritesOnlyItsOwnResult) {
  const auto access = Game::Systems::LocalAvoidanceSystem{}.access();
  EXPECT_TRUE(writes<MovementFactsComponent>(access));
  EXPECT_FALSE(writes<MovementComponent>(access))
      << "avoidance still writes the velocity the motor integrates";
  EXPECT_FALSE(writes<TransformComponent>(access));
}

TEST(MovementStageOwnershipTest, OnlyTheMotorWritesTheTransform) {
  const auto access = Game::Systems::MovementSystem{}.access();
  EXPECT_TRUE(writes<TransformComponent>(access));
  EXPECT_TRUE(writes<MovementFactsComponent>(access));
}

TEST(MovementStageOwnershipTest, SteeringDoesNotTouchTheIntegratedVelocity) {
  const auto source = read_source("game/systems/movement/local_avoidance_system.cpp");
  ASSERT_FALSE(source.empty());
  EXPECT_EQ(source.find("set_manual_velocity"), std::string::npos)
      << "the steering stage overwrites the motor's velocity again";
  EXPECT_EQ(source.find("->vx ="), std::string::npos);
  EXPECT_EQ(source.find("->vz ="), std::string::npos);
}

TEST(MovementStageOwnershipTest, TheYawHelpersAreExactForUnwrappedAngles) {

  for (float const from : {-1260.0F, -900.0F, -30.0F, 0.0F, 355.0F, 1085.0F}) {
    for (float const to : {-1000.0F, -181.0F, 0.0F, 179.0F, 720.0F, 2000.0F}) {
      float const delta = Game::Systems::signed_yaw_delta(from, to);
      EXPECT_LE(std::fabs(delta), 180.0F + 1.0e-3F) << from << " -> " << to;
      EXPECT_NEAR(std::remainder(from + delta - to, 360.0F), 0.0F, 1.0e-2F)
          << from << " -> " << to;
    }
  }
  EXPECT_NEAR(Game::Systems::turn_yaw_toward(-900.0F, 10.0F, 5.0F), -905.0F, 1.0e-3F);
}

TEST(MovementStageOwnershipTest, EverySimulationYawTurnsThroughOneHelper) {

  const auto root = find_repo_root();
  std::vector<std::string> offenders;
  for (const auto& entry :
       std::filesystem::recursive_directory_iterator(root / "game")) {
    if (!entry.is_regular_file()) {
      continue;
    }
    const auto extension = entry.path().extension().string();
    if (extension != ".cpp" && extension != ".h") {
      continue;
    }
    const auto relative =
        std::filesystem::relative(entry.path(), root).generic_string();
    if (relative == "game/util/planar_math.h") {
      continue;
    }
    std::ifstream stream(entry.path());
    std::string line;
    int number = 0;
    while (std::getline(stream, line)) {
      ++number;
      if (line.find("540.0F") != std::string::npos ||
          (line.find("std::remainder(") != std::string::npos &&
           line.find("360") != std::string::npos)) {
        offenders.push_back(relative + ":" + std::to_string(number));
      }
    }
  }
  std::string listing;
  for (const auto& offender : offenders) {
    listing += "\n  " + offender;
  }
  EXPECT_TRUE(offenders.empty())
      << "private yaw-wrap arithmetic outside planar_math.h:" << listing;
}

TEST(MovementStageOwnershipTest, TheRegistryOrdersFollowThenSteerThenMotor) {
  SessionContext session;
  const ScopedSession scope(session);
  Game::Systems::register_runtime_systems(session.world());

  const auto follow =
      index_of_system<Game::Systems::RouteFollowSystem>(session.world());
  const auto steer =
      index_of_system<Game::Systems::LocalAvoidanceSystem>(session.world());
  const auto motor = index_of_system<Game::Systems::MovementSystem>(session.world());
  const auto contact =
      index_of_system<Game::Systems::BodyContactSystem>(session.world());
  const auto traversal =
      index_of_system<Game::Systems::UnitTraversalLayoutSystem>(session.world());

  ASSERT_NE(follow, std::string::npos);
  ASSERT_NE(steer, std::string::npos);
  ASSERT_NE(motor, std::string::npos);
  ASSERT_NE(contact, std::string::npos)
      << "the shipped game runs no body-contact pass: bodies walk through each "
         "other and the BodyOverlap gate measures nothing";
  ASSERT_NE(traversal, std::string::npos);
  EXPECT_LT(follow, steer) << "steering ran before there was an intent to steer";
  EXPECT_LT(steer, motor) << "the motor ran before steering could correct it";
  EXPECT_LT(motor, contact) << "contact separated bodies the motor had not moved yet";
  EXPECT_LT(contact, traversal)
      << "traversal layout ran before the motor and contact published the root";

  const auto phases = session.world().system_phases();
  EXPECT_EQ(phases[follow], SystemPhase::Movement);
  EXPECT_EQ(phases[steer], SystemPhase::Movement);
  EXPECT_EQ(phases[motor], SystemPhase::Movement);
  EXPECT_EQ(phases[traversal], SystemPhase::Movement);
}

TEST(MovementStageOwnershipTest, TheCompositePipelineKeepsTheSameOrder) {
  const auto source = read_source("game/systems/movement/movement_pipeline.cpp");
  ASSERT_FALSE(source.empty());
  const auto follow = source.find("m_route_follow.update");
  const auto steer = source.find("m_avoidance.update");
  const auto motor = source.find("m_motor.update");
  const auto traversal = source.find("m_traversal_layout.update");
  ASSERT_NE(follow, std::string::npos);
  ASSERT_NE(steer, std::string::npos);
  ASSERT_NE(motor, std::string::npos);
  ASSERT_NE(traversal, std::string::npos);
  EXPECT_LT(follow, steer);
  EXPECT_LT(steer, motor);
  EXPECT_LT(motor, traversal);
}

TEST(MovementStageOwnershipTest, OnlyTheOrderPipelineBeginsOrdersAndRoutes) {
  for (const char* relative :
       {"game/systems/movement/movement_system.cpp",
        "game/systems/movement/movement_system_collision.cpp",
        "game/systems/movement/movement_system_duel_footwork.cpp",
        "game/systems/movement/movement_system_gates.cpp",
        "game/systems/movement/movement_system_heading.cpp",
        "game/systems/movement/movement_system_motor.cpp",
        "game/systems/movement/route_follow_system.cpp",
        "game/systems/movement/route_follow_system_arrival.cpp",
        "game/systems/movement/route_follow_system_gate.cpp",
        "game/systems/movement/route_follow_system_progress.cpp",
        "game/systems/movement/route_follow_system_stall.cpp",
        "game/systems/movement/route_follow_system_steering.cpp",
        "game/systems/movement/local_avoidance_system.cpp",
        "game/systems/movement/movement_pipeline.cpp"}) {
    const auto source = read_source(relative);
    ASSERT_FALSE(source.empty()) << relative;
    EXPECT_EQ(source.find("begin_order("), std::string::npos)
        << relative << " bumps the order sequence; only the order pipeline may";
    EXPECT_EQ(source.find("take_road("), std::string::npos)
        << relative << " lays a road of its own; only the order pipeline may";
  }

  const auto orders = read_source("game/systems/movement/movement_orders.cpp");
  ASSERT_FALSE(orders.empty());
  EXPECT_NE(orders.find("begin_order("), std::string::npos);
  const auto assignment =
      read_source("game/systems/movement/movement_orders_assignment.cpp");
  ASSERT_FALSE(assignment.empty());
  EXPECT_NE(assignment.find("take_road("), std::string::npos);
}

TEST(MovementStageOwnershipTest, ANewOrderSupersedesADeferredRoute) {
  Game::Systems::NavGrid::initialize(64, 64);
  SessionContext session;
  const ScopedSession scope(session);
  World& world = session.world();

  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit = entity->add_component<UnitComponent>(100, 100, 2.0F, 12.0F);
  unit->owner_id = 1;
  auto* movement = entity->add_component<MovementComponent>();

  Game::Systems::CommandService::move_unit(world, entity->get_id(), {8.0F, 0.0F, 0.0F});
  const auto first = movement->get_order_sequence();
  const auto first_road = movement->get_route();
  EXPECT_GT(first, 0U);
  EXPECT_TRUE(first_road.is_laid());

  Game::Systems::CommandService::move_unit(world, entity->get_id(), {0.0F, 0.0F, 9.0F});
  EXPECT_GT(movement->get_order_sequence(), first)
      << "a second accepted order reused the first order's sequence";
  EXPECT_NE(movement->get_route(), first_road);
}

TEST(MovementStageOwnershipTest, TraceReportsTheDistanceLeftOnTheCurrentRoad) {
  World world;
  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  entity->add_component<UnitComponent>();
  auto* movement = entity->add_component<MovementComponent>();
  auto* facts = entity->add_component<MovementFactsComponent>();

  // The route follower measured the previous road before a new one was laid.
  facts->progress.remaining_arclength = 1.0F;
  movement->walk_straight({}, {.x = 8.0F});
  movement->come_along({.x = 2.0F}, 2.0F);

  const ScopedMovementTrace trace(MovementTraceManifest{});
  Engine::Core::publish_movement_trace_frame(world, 1.0F / 30.0F);
  const auto& samples = MovementTrace::instance().troop_samples();
  ASSERT_EQ(samples.size(), 1U);
  EXPECT_FLOAT_EQ(samples.front().road_length, 8.0F);
  EXPECT_FLOAT_EQ(samples.front().remaining_arclength, 6.0F);
}

TEST(MovementStageOwnershipTest, OneTickOfTraceAccountsForTheWholeChain) {
  Game::Systems::NavGrid::initialize(64, 64);
  SessionContext session;
  const ScopedSession scope(session);
  World& world = session.world();

  auto* entity = world.create_entity();
  entity->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* unit = entity->add_component<UnitComponent>(100, 100, 2.0F, 12.0F);
  unit->owner_id = 1;
  entity->add_component<MovementComponent>();
  Game::Systems::CommandService::move_unit(world, entity->get_id(), {8.0F, 0.0F, 0.0F});

  MovementTraceManifest manifest;
  manifest.scenario = "movement_stage_ownership";
  manifest.fixed_step_seconds = 1.0F / 60.0F;
  const ScopedMovementTrace trace(manifest);

  world.add_system(std::make_unique<Game::Systems::MovementPipeline>(),
                   SystemPhase::Movement);

  for (int tick = 0; tick < 90; ++tick) {
    world.update(1.0F / 60.0F);
  }

  const auto& samples = MovementTrace::instance().troop_samples();
  ASSERT_FALSE(samples.empty());

  bool saw_moving_tick = false;
  for (const auto& sample : samples) {
    if (sample.state != MovementOrderState::Following) {
      continue;
    }
    if (std::hypot(sample.desired_vx, sample.desired_vz) < 0.01F) {
      continue;
    }
    saw_moving_tick = true;
    EXPECT_GT(sample.road_length, 0.0F) << "the trace lost the road it walks";

    if (sample.neighbor_count > 0U) {
      EXPECT_NEAR(sample.steered_vx, sample.desired_vx + sample.avoidance_dx, 1.0e-4F);
      EXPECT_NEAR(sample.steered_vz, sample.desired_vz + sample.avoidance_dz, 1.0e-4F);
    }
    EXPECT_GT(std::hypot(sample.accepted_dx, sample.accepted_dz), 0.0F)
        << "tick " << sample.tick << " was Following with no accepted displacement";
    EXPECT_NEAR(sample.root_x - sample.previous_root_x, sample.accepted_dx, 1.0e-3F);
    EXPECT_NEAR(sample.root_z - sample.previous_root_z, sample.accepted_dz, 1.0e-3F);
  }
  EXPECT_TRUE(saw_moving_tick) << "no tick of the trace showed the unit following";
}
