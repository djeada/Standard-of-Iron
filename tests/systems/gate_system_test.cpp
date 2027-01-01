#include <algorithm>
#include <gtest/gtest.h>
#include <memory>

#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/world.h"
#include "map/terrain_service.h"
#include "save/serialization.h"
#include "systems/building_collision_registry.h"
#include "systems/gate_system.h"
#include "systems/navigation/gate_service.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/navigation/wall_network_service.h"
#include "systems/owner_registry.h"
#include "systems/world_restore.h"
#include "tests/support/movement_test_access.h"
#include "units/spawn_type.h"
#include "units/troop_config.h"
#include "units/troop_type.h"

using namespace Engine::Core;
using namespace Game::Systems;

namespace {

constexpr int k_gate_owner = 1;
constexpr int k_ally_owner = 3;
constexpr int k_enemy_owner = 2;

// A little more than the time they need.
constexpr float k_grates_go_up = 1.0F / GateComponent{}.open_speed + 0.1F;
constexpr float k_grates_come_down = 1.0F / GateComponent{}.close_speed + 0.1F;
// So long an open gate stays open behind them.
constexpr float k_men_are_through = 1.0F;

class GateSystemTest : public ::testing::Test {
protected:
  void SetUp() override {
    BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();

    NavGrid::initialize(33, 33);

    auto& owners = OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(k_gate_owner, OwnerType::Player, "Defender");
    owners.register_owner_with_id(k_enemy_owner, OwnerType::AI, "Raider");
    owners.register_owner_with_id(k_ally_owner, OwnerType::AI, "Ally");
    owners.set_owner_team(k_gate_owner, 1);
    owners.set_owner_team(k_enemy_owner, 2);
    owners.set_owner_team(k_ally_owner, 1);
  }

  void TearDown() override {
    GateService::clear_blockers();
    OwnerRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    BuildingCollisionRegistry::instance().clear();
  }

  auto make_wall(World& world, float x, float z, int owner_id) -> Entity* {
    auto* entity = world.create_entity();
    entity->add_component<TransformComponent>(x, 0.0F, z);
    entity->add_component<RenderableComponent>();
    auto* unit = entity->add_component<UnitComponent>(800, 800, 0.0F, 0.0F);
    unit->owner_id = owner_id;
    unit->spawn_type = Game::Units::SpawnType::WallSegment;
    entity->add_component<BuildingComponent>();
    entity->add_component<WallSegmentComponent>();
    BuildingCollisionRegistry::instance().register_building(
        entity->get_id(), "wall_segment", x, z, owner_id);
    return entity;
  }

  auto make_gate(World& world, float x, float z, int owner_id) -> Entity* {
    auto* entity = world.create_entity();
    entity->add_component<TransformComponent>(x, 0.0F, z);
    entity->add_component<RenderableComponent>();
    auto* unit = entity->add_component<UnitComponent>(700, 700, 0.0F, 0.0F);
    unit->owner_id = owner_id;
    unit->spawn_type = Game::Units::SpawnType::WallGate;
    entity->add_component<BuildingComponent>();
    entity->add_component<WallSegmentComponent>();
    entity->add_component<GateComponent>();
    BuildingCollisionRegistry::instance().register_building(
        entity->get_id(), "wall_gate", x, z, owner_id);
    return entity;
  }

  static auto make_troop(World& world, float x, float z, int owner_id) -> Entity* {
    auto* entity = world.create_entity();
    entity->add_component<TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<UnitComponent>(100, 100, 3.0F, 10.0F);
    unit->owner_id = owner_id;
    unit->spawn_type = Game::Units::SpawnType::Spearman;
    return entity;
  }

  static void tick(World& world, float seconds, float step = 0.05F) {
    GateSystem system;
    for (float elapsed = 0.0F; elapsed < seconds; elapsed += step) {
      system.update(&world, step);
    }
  }
};

auto walkable_cells_across(const Point& gate_cell) -> std::vector<int> {
  std::vector<int> walkable;
  for (int offset = -4; offset <= 4; ++offset) {
    if (NavGrid::is_grid_walkable(Point(gate_cell.x + offset, gate_cell.y))) {
      walkable.push_back(offset);
    }
  }
  return walkable;
}

void expect_passage_on_gate(const NavigationPassage& passage,
                            const Entity& gate_entity) {
  const auto* transform = gate_entity.get_component<TransformComponent>();
  ASSERT_NE(transform, nullptr);
  EXPECT_FLOAT_EQ(passage.center_x, transform->position.x);
  EXPECT_FLOAT_EQ(passage.center_z, transform->position.z);
}

} // namespace

TEST_F(GateSystemTest, GateFootprintSpansTheWallLineItInterrupts) {
  const auto gate = BuildingCollisionRegistry::get_building_size("wall_gate");
  const auto wall = BuildingCollisionRegistry::get_building_size("wall_segment");

  EXPECT_GT(gate.width, wall.width);
  EXPECT_GE(gate.depth, wall.depth);
  EXPECT_FLOAT_EQ(gate.width, WallWalk::k_gatehouse.half_span() * 2.0F);
  EXPECT_FLOAT_EQ(gate.depth, GateComponent::k_cross_half_extent * 2.0F);
}

TEST_F(GateSystemTest, GatehouseIsSolidAcrossThreeCellsAndOpensOnlyInTheMiddle) {
  World world;
  auto* gate = make_gate(world, 0.0F, 0.0F, k_gate_owner);

  const auto* footprint =
      BuildingCollisionRegistry::instance().find_building(gate->get_id());

  ASSERT_NE(footprint, nullptr);

  EXPECT_TRUE(footprint->blocks_navigation);
  EXPECT_FLOAT_EQ(footprint->width, WallWalk::k_gatehouse.half_span() * 2.0F);
  EXPECT_FLOAT_EQ(footprint->depth, GateComponent::k_cross_half_extent * 2.0F);

  WallNetworkService::refresh_world(world);
  const auto& passages = BuildingCollisionRegistry::instance().navigation_passages();
  ASSERT_EQ(passages.size(), 1U);
  EXPECT_FLOAT_EQ(passages.front().width, GateService::lane_half_width() * 2.0F);
  EXPECT_LT(passages.front().width, footprint->width);

  EXPECT_EQ(walkable_cells_across(NavGrid::world_to_grid(0.0F, 0.0F)),
            std::vector<int>{0});
}

TEST_F(GateSystemTest, SingleFileLaneKeepsTheLargestUnitClearOfTheJambs) {

  const float elephant_width =
      Game::Units::TroopConfig::instance().get_selection_ring_size(
          Game::Units::TroopType::Elephant);

  EXPECT_GT(WallWalk::k_gatehouse.passage_half * 2.0F, elephant_width * 1.5F);

  const float widest_reach = GateService::lane_half_width() + (elephant_width * 0.5F);
  EXPECT_LT(widest_reach, WallWalk::k_gatehouse.passage_half);
}

TEST_F(GateSystemTest, OpensForOwnerTroopInRange) {
  World world;
  make_gate(world, 0.0F, 0.0F, k_gate_owner);
  make_troop(world, 0.0F, -3.0F, k_gate_owner);

  tick(world, 2.0F);

  const auto* gate = world.collect_entities_with<GateComponent>()
                         .front()
                         ->get_component<GateComponent>();
  EXPECT_TRUE(gate->is_passable());
  EXPECT_EQ(gate->state, GateComponent::State::Open);
}

TEST_F(GateSystemTest, OpensForAlliedTroopInRange) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  make_troop(world, 0.0F, -3.0F, k_ally_owner);

  tick(world, 2.0F);

  EXPECT_TRUE(gate_entity->get_component<GateComponent>()->is_passable());
}

TEST_F(GateSystemTest, ConvoyHoldsPassageForTheTeamDuringAPursuit) {
  World world;
  auto* gate =
      make_gate(world, 0.0F, 0.0F, k_gate_owner)->get_component<GateComponent>();
  auto* wagon = make_troop(world, 0.0F, -4.8F, k_ally_owner);
  wagon->get_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::SupplyWagon;
  make_troop(world, 0.0F, -9.0F, k_enemy_owner);

  tick(world, k_grates_go_up);
  EXPECT_TRUE(gate->is_passable());
  wagon->get_component<TransformComponent>()->position.z = 8.0F;
  tick(world, 1.0F);
  EXPECT_FALSE(gate->is_passable());
}

TEST_F(GateSystemTest, OnlyAnAlignedFriendlyWagonCanReserveTheGate) {
  World world;
  auto* gate =
      make_gate(world, 0.0F, 0.0F, k_gate_owner)->get_component<GateComponent>();
  auto* enemy = make_troop(world, 0.0F, -3.0F, k_enemy_owner);
  auto* beside = make_troop(world, 4.0F, 0.0F, k_gate_owner);
  for (auto* wagon : {enemy, beside}) {
    wagon->get_component<UnitComponent>()->spawn_type =
        Game::Units::SpawnType::SupplyWagon;
  }

  tick(world, 1.0F);
  EXPECT_FLOAT_EQ(gate->open_amount, 0.0F);
}

TEST_F(GateSystemTest, StaysShutForEnemyTroopInRange) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  make_troop(world, 0.0F, -2.0F, k_enemy_owner);

  tick(world, 3.0F);

  const auto* gate = gate_entity->get_component<GateComponent>();
  EXPECT_FLOAT_EQ(gate->open_amount, 0.0F);
  EXPECT_EQ(gate->state, GateComponent::State::Closed);
  EXPECT_FALSE(gate->is_passable());
}

TEST_F(GateSystemTest, StaysBarredForItsOwnMenWhileTheEnemyIsAtIt) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);

  make_troop(world, 0.0F, -3.0F, k_gate_owner);
  make_troop(world, 0.0F, 8.0F, k_enemy_owner);

  tick(world, 3.0F);

  const auto* gate = gate_entity->get_component<GateComponent>();
  EXPECT_FLOAT_EQ(gate->open_amount, 0.0F);
  EXPECT_FALSE(gate->is_passable());
}

TEST_F(GateSystemTest, OpensForItsOwnMenOnceTheEnemyDrawsOff) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  make_troop(world, 0.0F, -3.0F, k_gate_owner);
  auto* enemy = make_troop(world, 0.0F, 8.0F, k_enemy_owner);

  tick(world, 1.0F);
  enemy->get_component<TransformComponent>()->position.z = 30.0F;
  tick(world, 4.0F);

  EXPECT_TRUE(gate_entity->get_component<GateComponent>()->is_passable());
}

TEST_F(GateSystemTest, ARaiderPacingUpAndDownDoesNotSwingTheDoors) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto* troop = make_troop(world, 0.0F, -3.0F, k_gate_owner);
  troop->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*troop, 3.0F, -3.0F);
  auto* enemy = make_troop(world, 0.0F, 11.0F, k_enemy_owner);

  GateSystem system;
  const auto* gate = gate_entity->get_component<GateComponent>();
  int swings = 0;
  auto state = gate->state;
  for (int step = 0; step < 1200; ++step) {
    // A second inside the twelve metres, a second outside them.
    enemy->get_component<TransformComponent>()->position.z =
        (step / 20) % 2 == 0 ? 11.0F : 13.0F;
    system.update(&world, 0.05F);
    if (gate->state != state) {
      state = gate->state;
      ++swings;
    }
  }
  EXPECT_EQ(swings, 0);
}

TEST_F(GateSystemTest, ACompanyItsPlayerSendsOutIsLetThroughUnderTheEnemysEyes) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto* troop = make_troop(world, 0.0F, -4.0F, k_gate_owner);
  troop->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*troop, 0.0F, 20.0F);
  troop->add_component<PlayerOrderIntentComponent>()->kind =
      PlayerOrderIntentKind::ManualMove;
  make_troop(world, 0.0F, 9.0F, k_enemy_owner);

  tick(world, k_grates_go_up);
  EXPECT_TRUE(gate_entity->get_component<GateComponent>()->is_passable());

  troop->get_component<TransformComponent>()->position.z = 12.0F;
  tick(world, k_men_are_through + k_grates_come_down);
  EXPECT_FLOAT_EQ(gate_entity->get_component<GateComponent>()->open_amount, 0.0F)
      << "and it shuts again behind them";
}

TEST_F(GateSystemTest, AnAttackOrderedAcrossTheWallAlsoOpensTheDoors) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto* troop = make_troop(world, 0.0F, -4.0F, k_gate_owner);
  troop->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*troop, 0.0F, 9.0F);
  auto* enemy = make_troop(world, 0.0F, 9.0F, k_enemy_owner);
  auto* attack = troop->add_component<AttackTargetComponent>();
  attack->target_id = enemy->get_id();
  attack->is_player_command = true;

  tick(world, k_grates_go_up);
  EXPECT_TRUE(gate_entity->get_component<GateComponent>()->is_passable());
}

TEST_F(GateSystemTest, MenWhoChaseOnTheirOwnAccountDoNotOpenABarredGate) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto* troop = make_troop(world, 0.0F, -4.0F, k_gate_owner);
  troop->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*troop, 0.0F, 9.0F);
  auto* enemy = make_troop(world, 0.0F, 9.0F, k_enemy_owner);
  auto* attack = troop->add_component<AttackTargetComponent>();
  attack->target_id = enemy->get_id();
  attack->should_chase = true;

  tick(world, 3.0F);
  EXPECT_FLOAT_EQ(gate_entity->get_component<GateComponent>()->open_amount, 0.0F);
}

TEST_F(GateSystemTest, AnAiGarrisonStaysBehindItsBarredGate) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_ally_owner);
  auto* troop = make_troop(world, 0.0F, -4.0F, k_ally_owner);
  troop->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*troop, 0.0F, 20.0F);
  troop->add_component<PlayerOrderIntentComponent>()->kind =
      PlayerOrderIntentKind::ManualMove;
  make_troop(world, 0.0F, 9.0F, k_enemy_owner);

  tick(world, 3.0F);
  EXPECT_FLOAT_EQ(gate_entity->get_component<GateComponent>()->open_amount, 0.0F);
}

TEST_F(GateSystemTest, AManInThePassageHoldsItOpenEvenWithTheEnemyAtTheGate) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto* troop = make_troop(world, 0.0F, -3.0F, k_gate_owner);

  tick(world, 2.0F);
  ASSERT_TRUE(gate_entity->get_component<GateComponent>()->is_passable());
  troop->get_component<TransformComponent>()->position.z = 0.0F;
  make_troop(world, 0.0F, 6.0F, k_enemy_owner);
  tick(world, 3.0F);

  EXPECT_TRUE(gate_entity->get_component<GateComponent>()->is_passable());
}

TEST_F(GateSystemTest, ACompanyStandingIdleBesideTheGateDoesNotHoldItOpen) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto* troop = make_troop(world, 0.0F, -3.0F, k_gate_owner);
  troop->add_component<MovementComponent>();

  tick(world, 3.0F);

  EXPECT_FLOAT_EQ(gate_entity->get_component<GateComponent>()->open_amount, 0.0F);
}

TEST_F(GateSystemTest, AManWalkingUpToTheGateOpensIt) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto* troop = make_troop(world, 3.0F, -3.0F, k_gate_owner);
  troop->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*troop, 3.0F, -12.0F);

  tick(world, 2.0F);

  EXPECT_TRUE(gate_entity->get_component<GateComponent>()->is_passable());
}

TEST_F(GateSystemTest, MenOnTheWallWalkOverTheGateDoNotOpenIt) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto* troop = make_troop(world, 1.0F, 0.0F, k_gate_owner);
  troop->add_component<MovementComponent>();
  MovementTestAccess::walk_to(*troop, 4.0F, 0.0F);
  world.emplace<WallWalkerComponent>(troop->get_id());

  tick(world, 3.0F);

  EXPECT_FLOAT_EQ(gate_entity->get_component<GateComponent>()->open_amount, 0.0F);
}

TEST_F(GateSystemTest, ClosesOnceTheApproachClears) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto* troop = make_troop(world, 0.0F, -3.0F, k_gate_owner);

  tick(world, 2.0F);
  ASSERT_TRUE(gate_entity->get_component<GateComponent>()->is_passable());

  troop->get_component<TransformComponent>()->position.z = -20.0F;
  tick(world, 4.0F);

  EXPECT_FLOAT_EQ(gate_entity->get_component<GateComponent>()->open_amount, 0.0F);
}

TEST_F(GateSystemTest, DoesNotCloseWhileAServedTroopStandsInThePassage) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto* troop = make_troop(world, 0.0F, -3.0F, k_gate_owner);

  tick(world, 2.0F);
  troop->get_component<TransformComponent>()->position.z = 0.0F;
  gate_entity->get_component<GateComponent>()->manual_mode =
      GateComponent::ManualMode::ForcedClosed;
  tick(world, 3.0F);

  EXPECT_TRUE(gate_entity->get_component<GateComponent>()->is_passable());
}

TEST_F(GateSystemTest, ManualHoldOpenNeedsNoTroopNearby) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  gate_entity->get_component<GateComponent>()->manual_mode =
      GateComponent::ManualMode::ForcedOpen;

  tick(world, 2.0F);

  EXPECT_TRUE(gate_entity->get_component<GateComponent>()->is_passable());
}

TEST_F(GateSystemTest, ManualHoldShutOverridesAFriendlyApproach) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  make_troop(world, 0.0F, -3.0F, k_gate_owner);
  gate_entity->get_component<GateComponent>()->manual_mode =
      GateComponent::ManualMode::ForcedClosed;

  tick(world, 3.0F);

  EXPECT_FLOAT_EQ(gate_entity->get_component<GateComponent>()->open_amount, 0.0F);
}

TEST_F(GateSystemTest, ClosedGateBlocksAMoveIntoThePassage) {
  World world;
  make_gate(world, 0.0F, 0.0F, k_gate_owner);

  tick(world, 0.1F);

  EXPECT_TRUE(GateService::blocks_move(QVector3D(0.0F, 0.0F, -2.0F),
                                       QVector3D(0.0F, 0.0F, -0.5F)));
}

TEST_F(GateSystemTest, OpenGateStopsBlockingMoves) {
  World world;
  make_gate(world, 0.0F, 0.0F, k_gate_owner);
  make_troop(world, 0.0F, -3.0F, k_gate_owner);

  tick(world, 2.0F);

  EXPECT_FALSE(GateService::blocks_move(QVector3D(0.0F, 0.0F, -2.0F),
                                        QVector3D(0.0F, 0.0F, -0.5F)));
}

TEST_F(GateSystemTest, GateStateIsPublishedIntoTheNavigationGrid) {
  World world;
  make_wall(world, -2.0F, 0.0F, k_gate_owner);
  make_wall(world, 2.0F, 0.0F, k_gate_owner);
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  WallNetworkService::refresh_world(world);
  Point const gate_cell = NavGrid::world_to_grid(0.0F, 0.0F);

  tick(world, 0.1F);
  EXPECT_FALSE(NavGrid::is_grid_walkable(gate_cell));

  gate_entity->get_component<GateComponent>()->manual_mode =
      GateComponent::ManualMode::ForcedOpen;
  tick(world, 2.0F);
  EXPECT_TRUE(NavGrid::is_grid_walkable(gate_cell));
}

TEST_F(GateSystemTest, ABodyAlreadyInThePassageIsNeverTrapped) {
  World world;
  make_gate(world, 0.0F, 0.0F, k_gate_owner);

  tick(world, 0.1F);

  EXPECT_FALSE(GateService::blocks_move(QVector3D(0.0F, 0.0F, 0.0F),
                                        QVector3D(0.0F, 0.0F, 0.5F)));
}

TEST_F(GateSystemTest, DestroyedGateStopsBeingABarrier) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);

  tick(world, 0.1F);
  ASSERT_FALSE(GateService::blockers().empty());

  gate_entity->get_component<UnitComponent>()->health = 0;
  tick(world, 0.1F);

  EXPECT_TRUE(GateService::blockers().empty());
}

TEST_F(GateSystemTest, LiveGateOpensAPassageInTheNavigationGrid) {
  World world;
  make_wall(world, -2.0F, 0.0F, k_gate_owner);
  make_wall(world, 2.0F, 0.0F, k_gate_owner);
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);

  WallNetworkService::refresh_world(world);

  const auto& passages = BuildingCollisionRegistry::instance().navigation_passages();
  ASSERT_EQ(passages.size(), 1U);
  expect_passage_on_gate(passages.front(), *gate_entity);
}

TEST_F(GateSystemTest, OnlySoftPaddingYieldsAtTheGateApproach) {
  World world;
  make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto& buildings = BuildingCollisionRegistry::instance();
  auto const market = world.create_entity()->get_id();
  // As at Rome's Esquiline gate, a rotated lot stops just short of the lane.
  buildings.register_building(
      market, "marketplace", -4.31F, -5.89F, k_gate_owner, 16.0F);
  WallNetworkService::refresh_world(world);

  auto const approach = NavGrid::world_to_grid(0.0F, -3.0F);
  EXPECT_TRUE(NavGrid::is_grid_walkable(approach));
  EXPECT_FALSE(NavGrid::is_grid_walkable(NavGrid::world_to_grid(0.0F, -4.0F)));
  buildings.update_building_position(market, -3.0F, -5.89F);
  EXPECT_FALSE(NavGrid::is_grid_walkable(approach));
}

TEST_F(GateSystemTest, DestroyedGateLeavesAPassableBreach) {
  World world;
  make_wall(world, -2.0F, 0.0F, k_gate_owner);
  make_wall(world, 2.0F, 0.0F, k_gate_owner);
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);

  WallNetworkService::refresh_world(world);
  ASSERT_EQ(BuildingCollisionRegistry::instance().navigation_passages().size(), 1U);
  const auto cell = NavGrid::world_to_grid(0.0F, 0.0F);

  BuildingCollisionRegistry::instance().unregister_building(gate_entity->get_id());
  world.destroy_entity(gate_entity->get_id());
  WallNetworkService::refresh_world(world);

  const auto& passages = BuildingCollisionRegistry::instance().navigation_passages();
  ASSERT_EQ(passages.size(), 1U);
  const auto expected = NavGrid::grid_to_world(cell);
  EXPECT_FLOAT_EQ(passages.front().center_x, expected.x());
  EXPECT_FLOAT_EQ(passages.front().center_z, expected.z());
}

TEST_F(GateSystemTest, IntactWallRunPublishesNoPassage) {
  World world;
  make_wall(world, -2.0F, 0.0F, k_gate_owner);
  make_wall(world, 0.0F, 0.0F, k_gate_owner);
  make_wall(world, 2.0F, 0.0F, k_gate_owner);

  WallNetworkService::refresh_world(world);

  EXPECT_TRUE(BuildingCollisionRegistry::instance().navigation_passages().empty());
}

TEST_F(GateSystemTest, GateKeepsTheWallLineOrientation) {
  World world;
  make_wall(world, -2.0F, 0.0F, k_gate_owner);
  make_wall(world, 2.0F, 0.0F, k_gate_owner);
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);

  WallNetworkService::refresh_world(world);

  const auto* transform = gate_entity->get_component<TransformComponent>();
  const auto* renderable = gate_entity->get_component<RenderableComponent>();
  EXPECT_FLOAT_EQ(transform->rotation.y, 0.0F);
  EXPECT_NE(renderable->renderer_id.find("wall_gate"), std::string::npos);
}

TEST_F(GateSystemTest, GateAcrossAVerticalRunTurnsToFaceIt) {
  World world;
  make_wall(world, 0.0F, -2.0F, k_gate_owner);
  make_wall(world, 0.0F, 2.0F, k_gate_owner);
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);

  WallNetworkService::refresh_world(world);

  EXPECT_FLOAT_EQ(gate_entity->get_component<TransformComponent>()->rotation.y, 90.0F);
}

TEST_F(GateSystemTest, AReloadedGateKeepsItsSingleFileLane) {
  World world;
  make_wall(world, -4.0F, 0.0F, k_gate_owner);
  make_wall(world, 4.0F, 0.0F, k_gate_owner);
  make_gate(world, 0.0F, 0.0F, k_gate_owner);
  WallNetworkService::refresh_world(world);

  const Point gate_cell = NavGrid::world_to_grid(0.0F, 0.0F);
  ASSERT_EQ(walkable_cells_across(gate_cell), std::vector<int>{0});

  Game::Persistence::rebuild_building_collisions(&world);

  EXPECT_EQ(walkable_cells_across(gate_cell), std::vector<int>{0});
}

TEST_F(GateSystemTest, ManualModeSurvivesASaveRoundTrip) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  auto* gate = gate_entity->get_component<GateComponent>();
  gate->manual_mode = GateComponent::ManualMode::ForcedOpen;
  gate->open_amount = 0.5F;
  gate->state = GateComponent::State::Opening;

  const auto json = Engine::Core::Serialization::serialize_entity(gate_entity);

  World restored;
  auto* clone = restored.create_entity();
  Engine::Core::Serialization::deserialize_entity(clone, json);

  const auto* restored_gate = clone->get_component<GateComponent>();
  ASSERT_NE(restored_gate, nullptr);
  EXPECT_EQ(restored_gate->manual_mode, GateComponent::ManualMode::ForcedOpen);
  EXPECT_FLOAT_EQ(restored_gate->open_amount, 0.5F);
  EXPECT_EQ(restored_gate->state, GateComponent::State::Opening);
}

TEST_F(GateSystemTest, RenderSnapshotCarriesTheLeafPosition) {
  World world;
  auto* gate_entity = make_gate(world, 0.0F, 0.0F, k_gate_owner);
  make_troop(world, 0.0F, -3.0F, k_gate_owner);

  tick(world, 2.0F);
  const float open_amount = gate_entity->get_component<GateComponent>()->open_amount;
  ASSERT_GT(open_amount, GateComponent::k_passable_open_amount);

  world.request_render_snapshots();
  world.update(0.016F);
  const auto snapshot = world.acquire_render_snapshot();
  ASSERT_NE(snapshot, nullptr);

  auto* mirrored = snapshot->get_entity(gate_entity->get_id());
  ASSERT_NE(mirrored, nullptr);
  const auto* mirrored_gate = mirrored->get_component<GateComponent>();
  ASSERT_NE(mirrored_gate, nullptr);
  EXPECT_FLOAT_EQ(mirrored_gate->open_amount, open_amount);
}
