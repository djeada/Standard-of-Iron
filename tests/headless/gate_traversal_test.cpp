#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/core/component_gameplay.h"
#include "game/core/movement_facts.h"
#include "game/core/wall_walk_geometry.h"
#include "game/core/world.h"
#include "game/map/map_transformer.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/wall_network_service.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/resource_types.h"
#include "game/systems/runtime_system_registry.h"
#include "game/systems/wall_plan_service.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"

namespace {

using Engine::Core::EntityID;
using Game::Session::ScopedSession;
using Game::Session::SessionContext;

constexpr int k_defender = 1;
constexpr int k_raider = 2;
constexpr float k_gate_x = 0.0F;
constexpr float k_gate_z = 0.0F;

auto make_match() -> std::unique_ptr<SessionContext> {
  auto session = std::make_unique<SessionContext>();
  const ScopedSession scope(*session);
  auto& owners = session->owners();
  owners.register_owner_with_id(k_defender, Game::Systems::OwnerType::Player, "blue");
  owners.register_owner_with_id(k_raider, Game::Systems::OwnerType::AI, "red");
  owners.set_owner_team(k_defender, 1);
  owners.set_owner_team(k_raider, 2);
  Game::Systems::register_runtime_systems(session->world());
  Game::Systems::NavGrid::initialize(64, 64);
  return session;
}

void run_for(SessionContext& session, double seconds) {
  const double step = session.clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < seconds; elapsed += step) {
    session.clock().advance(step);
    while (session.clock().consume_tick()) {
      session.world().update(static_cast<float>(step));
    }
  }
}

auto run_watching_gate(SessionContext& session,
                       EntityID gate,
                       double seconds) -> float {
  const double step = session.clock().tick_seconds();
  float peak = 0.0F;
  for (double elapsed = 0.0; elapsed < seconds; elapsed += step) {
    run_for(session, step);
    auto* entity = session.world().get_entity(gate);
    const auto* component = entity != nullptr
                                ? entity->get_component<Engine::Core::GateComponent>()
                                : nullptr;
    if (component != nullptr) {
      peak = std::max(peak, component->open_amount);
    }
  }
  return peak;
}

auto add_wall_piece(SessionContext& session,
                    Game::Units::SpawnType spawn_type,
                    float x,
                    float z) -> EntityID {
  const auto snapped = Game::Systems::WallNetworkService::snap_world_position(x, z);
  const auto center =
      Game::Systems::NavGrid::grid_to_world(Game::Systems::Point(snapped.x, snapped.z));

  auto* entity = session.world().create_entity();
  auto* transform = entity->add_component<Engine::Core::TransformComponent>();
  transform->position.x = center.x();
  transform->position.z = center.z();
  entity->add_component<Engine::Core::RenderableComponent>();
  auto* unit = entity->add_component<Engine::Core::UnitComponent>(800, 800, 0.0F, 0.0F);
  unit->owner_id = k_defender;
  unit->spawn_type = spawn_type;
  entity->add_component<Engine::Core::BuildingComponent>();

  entity->add_component<Engine::Core::WallSegmentComponent>();

  const bool is_gate = spawn_type == Game::Units::SpawnType::WallGate;
  if (is_gate) {
    entity->add_component<Engine::Core::GateComponent>();
  }

  session.building_collision().register_building(entity->get_id(),
                                                 is_gate ? "wall_gate" : "wall_segment",
                                                 center.x(),
                                                 center.z(),
                                                 k_defender);
  return entity->get_id();
}

auto build_gated_wall(SessionContext& session) -> EntityID {

  constexpr float k_gatehouse_half_span =
      static_cast<float>(Game::Systems::WallNetworkService::k_segment_spacing);
  for (float x = -30.0F; x <= 30.0F; x += 2.0F) {
    if (std::fabs(x - k_gate_x) <= k_gatehouse_half_span + 0.01F) {
      continue;
    }
    add_wall_piece(session, Game::Units::SpawnType::WallSegment, x, k_gate_z);
  }
  const EntityID gate =
      add_wall_piece(session, Game::Units::SpawnType::WallGate, k_gate_x, k_gate_z);
  Game::Systems::WallNetworkService::refresh_world(session.world());
  return gate;
}

auto walkable_wall_line_cells(const QVector3D& gate_position) -> std::vector<int> {
  const Game::Systems::Point gate_cell =
      Game::Systems::NavGrid::world_to_grid(gate_position.x(), gate_position.z());
  std::vector<int> walkable;
  for (int offset = -4; offset <= 4; ++offset) {
    if (Game::Systems::NavGrid::is_grid_walkable(
            Game::Systems::Point(gate_cell.x + offset, gate_cell.y))) {
      walkable.push_back(offset);
    }
  }
  return walkable;
}

auto spawn_troop(SessionContext& session, int owner_id, float x, float z) -> EntityID {
  auto* entity = session.world().create_entity();
  auto* transform = entity->add_component<Engine::Core::TransformComponent>();
  transform->position.x = x;
  transform->position.z = z;
  auto* unit = entity->add_component<Engine::Core::UnitComponent>(100, 100, 3.0F, 8.0F);
  unit->owner_id = owner_id;
  unit->spawn_type = Game::Units::SpawnType::Spearman;
  return entity->get_id();
}

void order_move(SessionContext& session, EntityID unit, const QVector3D& target) {
  Game::Command::submit(session.world(),
                        Game::Command::Source::Script,
                        session.world()
                            .get_entity(unit)
                            ->get_component<Engine::Core::UnitComponent>()
                            ->owner_id,
                        Game::Command::Move{.units = {unit}, .targets = {target}});
}

auto entity_position(SessionContext& session, EntityID unit) -> QVector3D {
  auto* entity = session.world().get_entity(unit);
  const auto* transform =
      entity != nullptr ? entity->get_component<Engine::Core::TransformComponent>()
                        : nullptr;
  return transform != nullptr
             ? QVector3D(transform->position.x, 0.0F, transform->position.z)
             : QVector3D();
}

auto position_z(SessionContext& session, EntityID unit) -> float {
  auto* entity = session.world().get_entity(unit);
  const auto* transform =
      entity != nullptr ? entity->get_component<Engine::Core::TransformComponent>()
                        : nullptr;
  return transform != nullptr ? transform->position.z : 0.0F;
}

class GateTraversalTest : public ::testing::Test {
protected:
  void SetUp() override { Game::Systems::NavGrid::initialize(64, 64); }
};

TEST_F(GateTraversalTest, OwnerTroopWalksThroughItsOwnGate) {
  auto session = make_match();
  const ScopedSession scope(*session);
  const EntityID gate = build_gated_wall(*session);

  const auto gate_position = entity_position(*session, gate);
  const EntityID troop =
      spawn_troop(*session, k_defender, gate_position.x(), gate_position.z() - 6.0F);
  order_move(
      *session, troop, QVector3D(gate_position.x(), 0.0F, gate_position.z() + 6.0F));

  const float peak_open = run_watching_gate(*session, gate, 12.0);

  const auto* gate_component =
      session->world().get_entity(gate)->get_component<Engine::Core::GateComponent>();
  ASSERT_NE(gate_component, nullptr);
  EXPECT_GE(peak_open, Engine::Core::GateComponent::k_passable_open_amount);
  EXPECT_GT(position_z(*session, troop), gate_position.z() + 2.0F);

  EXPECT_FLOAT_EQ(gate_component->open_amount, 0.0F);
}

// A short crossing with one animal and the adjacent wall pieces is cheap
// enough to run with the fast tests, alongside the gate geometry checks.
TEST(ElephantClearance, WarElephantClearsTheGratesInBothDirections) {
  namespace Wall = Game::Systems::WallWalk;
  using Game::Units::SpawnType;
  for (const bool along_x : {true, false}) {
    SCOPED_TRACE(along_x);
    auto session = make_match();
    const ScopedSession scope(*session);
    auto& world = session->world();
    Game::Units::UnitFactoryRegistry registry;
    Game::Units::register_built_in_units(registry);
    const auto at = [along_x](float along, float across) {
      return along_x ? QVector3D(along, 0.0F, across) : QVector3D(across, 0.0F, along);
    };
    for (float x : {-6.0F, -4.0F, 4.0F, 6.0F}) {
      const auto spot = at(x, 0.0F);
      add_wall_piece(*session, SpawnType::WallSegment, spot.x(), spot.z());
    }
    Game::Units::SpawnParams params;
    params.player_id = k_defender;
    params.nation_id = Game::Systems::NationID::Carthage;
    params.spawn_type = SpawnType::WallGate;
    params.rotation_y = along_x ? 0.0F : 90.0F;
    const auto cell = Game::Systems::WallNetworkService::snap_world_position(0, 0);
    const auto center =
        Game::Systems::NavGrid::grid_to_world(Game::Systems::Point(cell.x, cell.z));
    params.position = center;
    const auto gate = registry.create(params.spawn_type, world, params);
    ASSERT_NE(gate, nullptr);

    params.spawn_type = SpawnType::Elephant;
    params.position = center + at(0.0F, -6.0F);
    params.rotation_y = 0.0F;
    const auto elephant = registry.create(params.spawn_type, world, params);
    ASSERT_NE(elephant, nullptr);
    const auto id = elephant->id();
    const float scale = world.try_get<Engine::Core::TransformComponent>(id)->scale.x;
    for (const bool veteran : {false, true}) {
      SCOPED_TRACE(veteran);
      world.try_get<Engine::Core::UnitComponent>(id)->rank = veteran ? 1 : 0;
      const float direction = veteran ? -1.0F : 1.0F;
      order_move(*session, id, center + at(0.0F, direction * 6.0F));
      bool crossed = false;
      for (int step = 0; step < 120; ++step) {
        run_for(*session, 0.10);
        const auto delta = entity_position(*session, id) - center;
        const float across = along_x ? delta.z() : delta.x();
        if (direction * across > 4.0F) {
          break;
        }
        if (std::abs(across) < Wall::k_gatehouse.bridge_half_across) {
          crossed = true;
          const float along = along_x ? delta.x() : delta.z();
          const auto* doors = world.try_get<Engine::Core::GateComponent>(gate->id());
          ASSERT_NE(doors, nullptr);
          const float lift =
              Wall::portcullis_lift(Wall::k_gatehouse, doors->open_amount);
          // Local flag and canopy heights above the feet, and half the ear span.
          EXPECT_GT(lift, (veteran ? 3.03F : 2.801F) * scale);
          EXPECT_LT(std::abs(along) + 0.69F * scale, Wall::k_gatehouse.passage_half);
        }
      }
      EXPECT_TRUE(crossed);
      const auto end = entity_position(*session, id) - center;
      EXPECT_GT(direction * (along_x ? end.z() : end.x()), 4.0F);
    }
  }
}

TEST_F(GateTraversalTest, OnlyTheMiddleTileOfTheGatehouseIsWalkable) {
  auto session = make_match();
  const ScopedSession scope(*session);
  const EntityID gate = build_gated_wall(*session);
  const QVector3D gate_position = entity_position(*session, gate);

  EXPECT_EQ(walkable_wall_line_cells(gate_position), std::vector<int>{0});
}

TEST_F(GateTraversalTest, GroupMembersIndividuallyUseTheGateCenterline) {
  auto session = make_match();
  const ScopedSession scope(*session);
  const EntityID gate = build_gated_wall(*session);
  const QVector3D gate_position = entity_position(*session, gate);

  constexpr int k_group_size = 24;
  constexpr int k_rank_width = 8;
  std::vector<EntityID> troops;
  std::vector<QVector3D> targets;
  for (int index = 0; index < k_group_size; ++index) {
    const float offset = (static_cast<float>(index % k_rank_width) - 3.5F) * 0.6F;
    troops.push_back(
        spawn_troop(*session,
                    k_defender,
                    gate_position.x() + offset,
                    gate_position.z() - 8.0F - float(index / k_rank_width)));
    targets.emplace_back(gate_position.x(), 0.0F, gate_position.z() + 8.0F);
  }
  Game::Systems::CommandService::move_units(session->world(), troops, targets);

  const float lane_half = Game::Systems::GateService::lane_half_width();
  std::vector<bool> used_centerline(troops.size(), false);
  const double step = session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 45.0; elapsed += step) {
    run_for(*session, step);
    for (std::size_t index = 0; index < troops.size(); ++index) {
      const QVector3D position = entity_position(*session, troops[index]);
      if (std::abs(position.z() - gate_position.z()) <= 1.0F) {
        used_centerline[index] = true;
        EXPECT_LE(std::abs(position.x() - gate_position.x()), lane_half)
            << "unit " << index << " crossed off the gate centerline";
      }
    }
  }

  EXPECT_TRUE(std::all_of(
      used_centerline.begin(), used_centerline.end(), [](bool used) { return used; }))
      << "not every group member traversed the gate independently";
  for (const auto troop : troops) {
    auto const* facts =
        session->world().try_get<Engine::Core::MovementFactsComponent>(troop);
    auto const* movement =
        session->world().try_get<Engine::Core::MovementComponent>(troop);
    const QVector3D where = entity_position(*session, troop);
    EXPECT_GT(position_z(*session, troop), gate_position.z() + 2.0F)
        << "unit " << troop << " at (" << where.x() << ", " << where.z() << ") state "
        << (facts != nullptr ? Engine::Core::movement_state_name(facts->progress.state)
                             : "?")
        << " rung "
        << (facts != nullptr ? static_cast<int>(facts->progress.stall.rung) : -1)
        << " arrived_short " << (facts != nullptr && facts->progress.arrived_short)
        << " steer "
        << (facts != nullptr ? static_cast<int>(facts->steering.result) : -1)
        << " overlap " << (facts != nullptr ? facts->steering.body_overlap : -1.0F)
        << " stalled " << (facts != nullptr ? facts->progress.stalled_seconds : -1.0F)
        << " target " << (movement != nullptr && movement->get_has_target())
        << " goal (" << (movement != nullptr ? movement->get_goal_x() : 0.0F) << ", "
        << (movement != nullptr ? movement->get_goal_y() : 0.0F) << ")";
  }
}

// A gate let into a wall that already stands, and the crew that hung it idling
// wherever it finished, must still let a whole column through.
TEST_F(GateTraversalTest, ACohortColumnPassesAGateLetIntoAFinishedWall) {
  for (const bool along_x : {true, false}) {
    SCOPED_TRACE(along_x ? "wall runs east-west" : "wall runs north-south");
    auto session = make_match();
    const ScopedSession scope(*session);
    auto& world = session->world();
    const auto registry = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*registry);
    Game::Map::MapTransformer::setFactoryRegistry(registry);
    const auto at = [along_x](float along, float across) {
      return along_x ? QVector3D(along, 0.0F, across) : QVector3D(across, 0.0F, along);
    };
    for (float run = -30.0F; run <= 30.0F; run += 2.0F) {
      const QVector3D spot = at(run, 0.0F);
      add_wall_piece(*session, Game::Units::SpawnType::WallSegment, spot.x(), spot.z());
    }
    Game::Systems::WallNetworkService::refresh_world(world);
    session->economy().add(k_defender, Game::Systems::ResourceType::Wood, 5000);
    session->economy().add(k_defender, Game::Systems::ResourceType::Stone, 5000);
    session->economy().add(k_defender, Game::Systems::ResourceType::Iron, 5000);

    const QVector3D crew_at = at(1.0F, -5.0F);
    Game::Units::SpawnParams params;
    params.position = crew_at;
    params.player_id = k_defender;
    params.spawn_type = Game::Units::SpawnType::Builder;
    params.nation_id = Game::Systems::NationID::RomanRepublic;
    const auto builder_unit = registry->create(params.spawn_type, world, params);
    ASSERT_NE(builder_unit, nullptr);
    const EntityID crew = builder_unit->id();
    const auto socket =
        Game::Systems::WallNetworkService::snap_world_position(0.0F, 0.0F);
    const std::vector<EntityID> builders{crew};
    const auto plan =
        Game::Systems::WallPlanService::plan(world,
                                             {.owner_id = k_defender,
                                              .gate = true,
                                              .target = socket,
                                              .rotation_y = along_x ? 0.0F : 90.0F},
                                             builders);
    ASSERT_EQ(plan.valid_count, 1);
    ASSERT_EQ(plan.replaced.size(), 3U);
    Game::Command::submit(
        world,
        Game::Command::Source::Script,
        k_defender,
        Game::Command::PlaceWallPlan{.units = {crew},
                                     .gate = true,
                                     .anchor_x = socket.x,
                                     .anchor_z = socket.z,
                                     .target_x = socket.x,
                                     .target_z = socket.z,
                                     .rotation_y = along_x ? 0.0F : 90.0F,
                                     .replaced_walls = plan.replaced});
    EntityID gate = Engine::Core::NULL_ENTITY;
    for (int second = 0; second < 180 && gate == Engine::Core::NULL_ENTITY; ++second) {
      run_for(*session, 1.0);
      for (const auto* entity :
           world.collect_entities_with<Engine::Core::GateComponent>()) {
        gate = entity->get_id();
      }
    }
    ASSERT_NE(gate, Engine::Core::NULL_ENTITY) << "the gate was never hung";

    const QVector3D gate_position = entity_position(*session, gate);
    std::vector<EntityID> column;
    std::vector<QVector3D> targets;
    for (int index = 0; index < 3; ++index) {
      const QVector3D from = at((static_cast<float>(index) - 1.0F) * 4.0F, -12.0F);
      column.push_back(spawn_troop(*session, k_defender, from.x(), from.z()));
      targets.push_back(at((static_cast<float>(index) - 1.0F) * 4.0F, 14.0F));
    }
    Game::Systems::CommandService::move_units(world, column, targets);
    run_for(*session, 40.0);
    const auto across = [along_x](const QVector3D& spot) {
      return along_x ? spot.z() : spot.x();
    };
    const QVector3D crew_rest = entity_position(*session, crew);
    for (const EntityID cohort : column) {
      const QVector3D end = entity_position(*session, cohort);
      EXPECT_GT(across(end), across(gate_position) + 8.0F)
          << "cohort stopped at " << end.x() << ", " << end.z() << "; crew rests at "
          << crew_rest.x() << ", " << crew_rest.z();
    }
  }
}

TEST_F(GateTraversalTest, AlliedTroopIsAdmittedOnTheSameTerms) {
  auto session = make_match();
  const ScopedSession scope(*session);

  session->owners().register_owner_with_id(3, Game::Systems::OwnerType::AI, "green");
  session->owners().set_owner_team(3, 1);
  const EntityID gate = build_gated_wall(*session);

  const auto gate_position = entity_position(*session, gate);
  const EntityID troop =
      spawn_troop(*session, 3, gate_position.x(), gate_position.z() - 6.0F);
  order_move(
      *session, troop, QVector3D(gate_position.x(), 0.0F, gate_position.z() + 6.0F));

  const float peak_open = run_watching_gate(*session, gate, 12.0);

  EXPECT_GE(peak_open, Engine::Core::GateComponent::k_passable_open_amount);
  EXPECT_GT(position_z(*session, troop), gate_position.z() + 2.0F);
}

TEST_F(GateTraversalTest, HostileTroopIsHeldOnItsOwnSideOfTheWall) {
  auto session = make_match();
  const ScopedSession scope(*session);
  const EntityID gate = build_gated_wall(*session);

  const auto gate_position = entity_position(*session, gate);
  const EntityID raider =
      spawn_troop(*session, k_raider, gate_position.x(), gate_position.z() - 6.0F);
  order_move(
      *session, raider, QVector3D(gate_position.x(), 0.0F, gate_position.z() + 6.0F));

  const float peak_open = run_watching_gate(*session, gate, 12.0);

  const auto* gate_component =
      session->world().get_entity(gate)->get_component<Engine::Core::GateComponent>();
  ASSERT_NE(gate_component, nullptr);
  EXPECT_FLOAT_EQ(peak_open, 0.0F);
  EXPECT_FLOAT_EQ(gate_component->open_amount, 0.0F);
  EXPECT_LT(position_z(*session, raider), gate_position.z() - 0.5F);
}

TEST_F(GateTraversalTest, DestroyingTheGateOpensAPassableBreach) {
  auto session = make_match();
  const ScopedSession scope(*session);
  const EntityID gate = build_gated_wall(*session);

  const auto gate_position = entity_position(*session, gate);
  const QVector3D far_side(gate_position.x(), 0.0F, gate_position.z() + 6.0F);
  const EntityID raider =
      spawn_troop(*session, k_raider, gate_position.x(), gate_position.z() - 6.0F);
  order_move(*session, raider, far_side);
  run_for(*session, 4.0);
  ASSERT_LT(position_z(*session, raider), gate_position.z() - 0.5F);

  session->building_collision().unregister_building(gate);
  session->world().destroy_entity(gate);
  Game::Systems::WallNetworkService::refresh_world(session->world());

  order_move(*session, raider, far_side);
  run_for(*session, 12.0);

  EXPECT_GT(position_z(*session, raider), gate_position.z() + 2.0F);
}

} // namespace
