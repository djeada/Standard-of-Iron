#include <QVector3D>

#include <cmath>
#include <gtest/gtest.h>

#include "core/component_core.h"
#include "core/component_economy.h"
#include "core/component_gameplay.h"
#include "core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/builder_product_types.h"
#include "game/systems/economy/gather_loop_system.h"
#include "game/systems/economy/production_system_approach.h"
#include "game/systems/movement/order_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/units/spawn_type.h"

namespace {

class GatherLoopSystemTest : public ::testing::Test {
protected:
  void SetUp() override { lay_out_trees(3); }
  void TearDown() override { Game::Map::TerrainService::instance().clear(); }

  static void lay_out_trees(int tree_count) {
    Game::Map::MapDefinition map_def;
    map_def.grid.width = 64;
    map_def.grid.height = 64;
    map_def.grid.tile_size = 1.0F;
    for (int index = 0; index < tree_count; ++index) {
      map_def.world_props.push_back({.type = Game::Map::WorldProp::Type::PineTree,
                                     .x = 32.0F + (static_cast<float>(index) * 3.0F),
                                     .z = 32.0F});
    }
    Game::Map::TerrainService::instance().initialize(map_def);
    Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);
  }

  static auto add_woodcutter(Engine::Core::World& world,
                             float x,
                             float z) -> Engine::Core::Entity* {
    auto* worker = world.create_entity();
    auto* transform = worker->add_component<Engine::Core::TransformComponent>();
    transform->position = {x, 0.0F, z};
    auto* unit = worker->add_component<Engine::Core::UnitComponent>();
    unit->spawn_type = Game::Units::SpawnType::Builder;
    unit->owner_id = 1;
    unit->health = 100;
    unit->max_health = 100;
    unit->speed = 3.0F;
    worker->add_component<Engine::Core::MovementComponent>();

    auto* builder = worker->add_component<Engine::Core::BuilderProductionComponent>();
    builder->build_time = 6.0F;
    builder->has_gather_order = true;
    builder->gather_product_type =
        std::string(Game::Systems::k_builder_product_cut_tree);
    builder->gather_anchor_x = 0.0F;
    builder->gather_anchor_z = 0.0F;
    return worker;
  }

  static void think(Engine::Core::World& world) {
    Game::Systems::GatherLoopSystem system;

    system.update(&world, Game::Systems::GatherLoopSystem::k_think_interval + 0.1F);
  }
};

TEST_F(GatherLoopSystemTest, AFreeWorkerTakesTheNextTreeInTheStandByItself) {
  Engine::Core::World world;
  auto* worker = add_woodcutter(world, 6.0F, 6.0F);

  think(world);

  const auto* builder =
      worker->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder, nullptr);
  EXPECT_TRUE(builder->has_task_target);
  EXPECT_TRUE(builder->task_target_reserved);
  EXPECT_TRUE(builder->has_construction_site);
  EXPECT_EQ(builder->product_type,
            std::string(Game::Systems::k_builder_product_cut_tree));
  EXPECT_FLOAT_EQ(builder->time_remaining, builder->build_time);
  EXPECT_TRUE(Game::Map::TerrainService::instance().is_world_prop_reserved(
      builder->task_target_id));
}

TEST_F(GatherLoopSystemTest, TwoWorkersNeverClaimTheSameTree) {
  Engine::Core::World world;
  auto* first = add_woodcutter(world, 6.0F, 6.0F);
  auto* second = add_woodcutter(world, -6.0F, 6.0F);

  think(world);
  think(world);

  const auto* first_builder =
      first->get_component<Engine::Core::BuilderProductionComponent>();
  const auto* second_builder =
      second->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(first_builder, nullptr);
  ASSERT_NE(second_builder, nullptr);
  EXPECT_TRUE(first_builder->has_task_target);
  EXPECT_TRUE(second_builder->has_task_target);
  EXPECT_NE(first_builder->task_target_id, second_builder->task_target_id);
}

TEST_F(GatherLoopSystemTest, AWorkerStillCarryingALoadIsLeftToWalkItHome) {
  Engine::Core::World world;
  auto* worker = add_woodcutter(world, 6.0F, 6.0F);
  auto* carry = worker->add_component<Engine::Core::ResourceCarryComponent>();
  carry->amounts.add(Game::Systems::ResourceType::Wood, 20);

  think(world);

  const auto* builder =
      worker->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder, nullptr);
  EXPECT_FALSE(builder->has_task_target);
  EXPECT_TRUE(builder->has_gather_order);
}

TEST_F(GatherLoopSystemTest, AManualMoveOrderEndsTheStandingOrder) {
  Engine::Core::World world;
  auto* worker = add_woodcutter(world, 6.0F, 6.0F);

  Game::Systems::OrderService::prepare_for_move(
      worker, Game::Systems::MoveOrderKind::PlayerMove, false);
  think(world);

  const auto* builder =
      worker->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder, nullptr);
  EXPECT_FALSE(builder->has_gather_order);
  EXPECT_FALSE(builder->has_task_target);
}

TEST_F(GatherLoopSystemTest, AHaulHomeIsNotMistakenForAManualMove) {
  Engine::Core::World world;
  auto* worker = add_woodcutter(world, 6.0F, 6.0F);

  Game::Systems::OrderService::prepare_for_move(
      worker, Game::Systems::MoveOrderKind::ScriptedMove, false);

  const auto* builder =
      worker->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder, nullptr);
  EXPECT_TRUE(builder->has_gather_order);
}

TEST_F(GatherLoopSystemTest, AnExhaustedRoundIsRetiredInsteadOfRescannedForever) {
  Engine::Core::World world;
  auto* worker = add_woodcutter(world, 300.0F, 300.0F);
  auto* anchored = worker->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(anchored, nullptr);

  anchored->gather_anchor_x = 400.0F;
  anchored->gather_anchor_z = 400.0F;

  think(world);

  const auto* builder =
      worker->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder, nullptr);
  EXPECT_FALSE(builder->has_gather_order);
  EXPECT_FALSE(builder->has_task_target);
}

TEST_F(GatherLoopSystemTest, AnExhaustedGroveMovesOnToStandingTreesNearTheWorker) {
  Engine::Core::World world;
  auto* worker = add_woodcutter(world, 6.0F, 6.0F);
  auto* builder = worker->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder, nullptr);
  builder->gather_anchor_x = 400.0F;
  builder->gather_anchor_z = 400.0F;

  think(world);

  EXPECT_TRUE(builder->has_gather_order);
  EXPECT_TRUE(builder->has_task_target);
  EXPECT_LT(std::abs(builder->gather_anchor_x), 32.0F);
  EXPECT_LT(std::abs(builder->gather_anchor_z), 32.0F);
}

TEST_F(GatherLoopSystemTest, TheWorkSpotIsTheTreeItself) {

  struct Approach {
    const char* name;
    float x;
    float z;
  };
  const Approach approaches[] = {{"north", 0.0F, -8.0F},
                                 {"south", 0.0F, 8.0F},
                                 {"west", -8.0F, 0.0F},
                                 {"east", 8.0F, 0.0F}};

  for (const auto& approach : approaches) {
    lay_out_trees(1);
    const QVector3D tree =
        Game::Map::TerrainService::instance().world_prop_world_position(
            Game::Map::TerrainService::instance().world_props().front());
    float const worker_x = tree.x() + approach.x;
    float const worker_z = tree.z() + approach.z;

    Engine::Core::World world;
    auto* worker = add_woodcutter(world, worker_x, worker_z);

    think(world);

    const auto* builder =
        worker->get_component<Engine::Core::BuilderProductionComponent>();
    ASSERT_NE(builder, nullptr) << approach.name;
    ASSERT_TRUE(builder->has_construction_site) << approach.name;

    EXPECT_NEAR(builder->construction_site_x, tree.x(), 0.0001F) << approach.name;
    EXPECT_NEAR(builder->construction_site_z, tree.z(), 0.0001F) << approach.name;
  }
}

TEST_F(GatherLoopSystemTest, AWorkerSentToBuildIsNotPulledOffTheBuildingSite) {
  Engine::Core::World world;
  auto* worker = add_woodcutter(world, 6.0F, 6.0F);
  auto* builder = worker->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder, nullptr);
  builder->product_type = "home";
  builder->has_construction_site = true;
  builder->construction_site_x = 8.0F;
  builder->construction_site_z = 8.0F;

  think(world);

  EXPECT_EQ(builder->product_type, std::string("home"));
  EXPECT_FLOAT_EQ(builder->construction_site_x, 8.0F);
  EXPECT_FALSE(builder->has_task_target);
}

TEST_F(GatherLoopSystemTest, AWorkerBorrowedForABuildGoesBackToTheTreeLine) {
  Engine::Core::World world;
  auto* worker = add_woodcutter(world, 6.0F, 6.0F);
  auto* builder = worker->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder, nullptr);
  builder->product_type = "home";
  builder->has_construction_site = true;

  think(world);
  ASSERT_TRUE(builder->has_gather_order);

  builder->product_type.clear();
  builder->has_construction_site = false;
  builder->construction_complete = true;
  think(world);

  EXPECT_TRUE(builder->has_task_target);
  EXPECT_EQ(builder->product_type,
            std::string(Game::Systems::k_builder_product_cut_tree));
}

// Two stones: the near one sits inside a ring of blocked ground no crew can
// cross, the far one is out in the open.
struct StoneField {
  std::uint64_t walled_off_id{0};
  std::uint64_t open_id{0};
  QVector3D walled_off;
  QVector3D open;
};

auto lay_out_walled_off_stone() -> StoneField {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 64;
  map_def.grid.height = 64;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.procedural_trees_enabled = false;
  map_def.biome.procedural_boulders_enabled = false;
  map_def.biome.procedural_iron_ore_enabled = false;
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::Boulder, .x = 32.0F, .z = 32.0F});
  map_def.world_props.push_back(
      {.type = Game::Map::WorldProp::Type::Boulder, .x = 44.0F, .z = 23.0F});
  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);

  StoneField field;
  EXPECT_EQ(terrain.world_props().size(), 2U);
  for (const auto& prop : terrain.world_props()) {
    auto const position = terrain.world_prop_world_position(prop);
    if (field.walled_off_id == 0) {
      field.walled_off_id = prop.id;
      field.walled_off = position;
    } else {
      field.open_id = prop.id;
      field.open = position;
    }
  }

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  if (pathfinder != nullptr) {
    // Flush the grid first: a rebuild would wipe obstacles placed before it.
    (void)pathfinder->find_path({0, 0}, {1, 1});
    auto const centre = Game::Systems::NavGrid::world_to_grid(field.walled_off.x(),
                                                              field.walled_off.z());
    constexpr int k_ring = 5;
    for (int offset = -k_ring; offset <= k_ring; ++offset) {
      pathfinder->set_obstacle(centre.x + offset, centre.y - k_ring, true);
      pathfinder->set_obstacle(centre.x + offset, centre.y + k_ring, true);
      pathfinder->set_obstacle(centre.x - k_ring, centre.y + offset, true);
      pathfinder->set_obstacle(centre.x + k_ring, centre.y + offset, true);
    }
  }
  return field;
}

auto add_stone_crew(Engine::Core::World& world,
                    float x,
                    float z) -> Engine::Core::Entity* {
  auto* worker = world.create_entity();
  auto* transform = worker->add_component<Engine::Core::TransformComponent>();
  transform->position = {x, 0.0F, z};
  auto* unit = worker->add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Builder;
  unit->owner_id = 1;
  unit->health = 100;
  unit->max_health = 100;
  unit->speed = 3.0F;
  worker->add_component<Engine::Core::MovementComponent>();
  auto* builder = worker->add_component<Engine::Core::BuilderProductionComponent>();
  builder->build_time = 6.0F;
  return worker;
}

void think_once(Engine::Core::World& world) {
  Game::Systems::GatherLoopSystem system;
  system.update(&world, Game::Systems::GatherLoopSystem::k_think_interval + 0.1F);
}

class GatherReachabilityTest : public ::testing::Test {
protected:
  void TearDown() override { Game::Map::TerrainService::instance().clear(); }
};

TEST_F(GatherReachabilityTest, AutoGatherPassesOverAStoneItCannotWalkTo) {
  auto const field = lay_out_walled_off_stone();
  ASSERT_NE(Game::Systems::NavGrid::get_pathfinder(), nullptr);

  Engine::Core::World world;
  auto* worker =
      add_stone_crew(world, field.walled_off.x(), field.walled_off.z() - 9.0F);
  auto* builder = worker->get_component<Engine::Core::BuilderProductionComponent>();
  builder->auto_gather = true;

  think_once(world);

  ASSERT_TRUE(builder->has_task_target)
      << "with one stone walled off the crew must take the open one";
  EXPECT_EQ(builder->task_target_id, field.open_id)
      << "the nearer stone sits inside blocked ground and can never be reached";
  EXPECT_TRUE(builder->skips_gather_node(field.walled_off_id))
      << "the unreachable stone must be remembered so later searches look past it";
}

TEST_F(GatherReachabilityTest, AGatherOrderMovesOnFromAnUnreachableStone) {
  auto const field = lay_out_walled_off_stone();
  ASSERT_NE(Game::Systems::NavGrid::get_pathfinder(), nullptr);

  Engine::Core::World world;
  auto* worker =
      add_stone_crew(world, field.walled_off.x(), field.walled_off.z() - 9.0F);
  auto* builder = worker->get_component<Engine::Core::BuilderProductionComponent>();
  builder->has_gather_order = true;
  builder->gather_product_type =
      std::string(Game::Systems::k_builder_product_collect_stone);
  builder->gather_anchor_x = field.walled_off.x();
  builder->gather_anchor_z = field.walled_off.z();

  think_once(world);

  EXPECT_TRUE(builder->has_gather_order);
  ASSERT_TRUE(builder->has_task_target);
  EXPECT_EQ(builder->task_target_id, field.open_id);
}

TEST_F(GatherReachabilityTest, ASkippedNodeComesBackWhenItsTimeRunsOut) {
  auto const field = lay_out_walled_off_stone();

  Engine::Core::World world;
  auto* worker = add_stone_crew(world, field.open.x(), field.open.z() - 4.0F);
  auto* builder = worker->get_component<Engine::Core::BuilderProductionComponent>();
  builder->auto_gather = true;
  builder->skip_gather_node(field.open_id,
                            Game::Systems::k_unreachable_gather_node_skip_seconds);

  think_once(world);
  EXPECT_FALSE(builder->has_task_target)
      << "the only reachable stone is skipped and the other is walled off";

  float waited = 0.0F;
  while (builder->skips_gather_node(field.open_id) &&
         waited < Game::Systems::k_unreachable_gather_node_skip_seconds + 5.0F) {
    think_once(world);
    waited += Game::Systems::GatherLoopSystem::k_think_interval;
  }
  EXPECT_FALSE(builder->skips_gather_node(field.open_id));
  EXPECT_LE(waited, Game::Systems::k_unreachable_gather_node_skip_seconds + 1.0F);

  think_once(world);
  ASSERT_TRUE(builder->has_task_target);
  EXPECT_EQ(builder->task_target_id, field.open_id);
}

TEST_F(GatherReachabilityTest, AWalkTheRouteGaveUpOnDropsTheNodeAndSkipsIt) {
  auto const field = lay_out_walled_off_stone();
  auto& terrain = Game::Map::TerrainService::instance();

  Engine::Core::World world;
  auto* worker = add_stone_crew(world, field.open.x(), field.open.z() - 12.0F);
  auto* builder = worker->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_TRUE(terrain.reserve_world_prop(field.open_id));
  builder->product_type = std::string(Game::Systems::k_builder_product_collect_stone);
  builder->has_construction_site = true;
  builder->construction_site_x = field.open.x();
  builder->construction_site_z = field.open.z();
  builder->has_task_target = true;
  builder->task_target_id = field.open_id;
  builder->task_target_x = field.open.x();
  builder->task_target_z = field.open.z();
  builder->task_target_reserved = true;

  auto* facts = worker->add_component<Engine::Core::MovementFactsComponent>();
  facts->progress.state = Engine::Core::MovementOrderState::Unreachable;
  facts->progress.stall.rung = Engine::Core::MovementRecoveryRung::Abandoned;
  facts->progress.stall.objective_x = field.open.x() + 0.5F;
  facts->progress.stall.objective_z = field.open.z() - 1.0F;

  Game::Systems::ProductionTasks::advance_site_approach(
      world,
      {.id = worker->get_id(),
       .owner_id = 1,
       .transform = worker->get_component<Engine::Core::TransformComponent>(),
       .movement = worker->get_component<Engine::Core::MovementComponent>()},
      *builder,
      0.1F);

  EXPECT_FALSE(builder->has_task_target)
      << "the route follower already gave the walk up; walking it again only "
         "repeats the same climb";
  EXPECT_EQ(builder->fault, Engine::Core::BuilderTaskFault::Unreachable);
  EXPECT_FALSE(terrain.is_world_prop_reserved(field.open_id));
  EXPECT_TRUE(builder->skips_gather_node(field.open_id));
}

TEST_F(GatherReachabilityTest, TheSkipListStaysSmall) {
  Engine::Core::BuilderProductionComponent builder;
  for (std::uint64_t id = 1; id <= 100; ++id) {
    builder.skip_gather_node(id, static_cast<float>(id));
  }
  EXPECT_EQ(builder.skipped_gather_nodes.size(),
            Engine::Core::BuilderProductionComponent::k_max_skipped_gather_nodes);
  EXPECT_TRUE(builder.skips_gather_node(100));
  EXPECT_FALSE(builder.skips_gather_node(1))
      << "the entry closest to expiring makes room for a new one";
}

} // namespace
