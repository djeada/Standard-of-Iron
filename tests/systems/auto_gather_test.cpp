#include <QJsonObject>
#include <QVector3D>

#include <gtest/gtest.h>
#include <string>

#include "core/component_economy.h"
#include "core/world.h"
#include "game/command/command.h"
#include "game/command/command_dispatcher.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/session/session_context.h"
#include "game/systems/builder_product_types.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/economy/gather_loop_system.h"
#include "game/systems/economy/resource_delivery_system.h"
#include "game/systems/movement/order_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/resource_types.h"
#include "game/systems/unit_activity.h"
#include "game/systems/world_restore.h"
#include "game/units/spawn_type.h"
#include "save/serialization.h"
#include "tests/support/movement_test_access.h"

namespace {

using Game::Map::WorldProp;

class AutoGatherTest : public ::testing::Test {
protected:
  void SetUp() override { reset_shared_state(); }

  void TearDown() override { reset_shared_state(); }

  static void reset_shared_state() {
    Game::Map::TerrainService::instance().clear();
    Game::Session::SessionContext::active().simulation_visibility().clear();
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Systems::PlayerResourceRegistry::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  struct Node {
    WorldProp::Type type{WorldProp::Type::PineTree};
    float x{0.0F};
    float z{0.0F};
  };

  static constexpr int k_grid_extent = 24;

  static void lay_out(const std::vector<Node>& nodes) {
    lay_out_on(k_grid_extent, nodes);
  }

  static void lay_out_on(int extent, const std::vector<Node>& nodes) {
    const float origin = (static_cast<float>(extent) * 0.5F) - 0.5F;
    Game::Map::MapDefinition map_def;
    map_def.grid.width = extent;
    map_def.grid.height = extent;
    map_def.grid.tile_size = 1.0F;
    map_def.biome.procedural_trees_enabled = false;
    map_def.biome.procedural_boulders_enabled = false;
    map_def.biome.procedural_iron_ore_enabled = false;
    for (const auto& node : nodes) {

      map_def.world_props.push_back(
          {.type = node.type, .x = node.x + origin, .z = node.z + origin});
    }
    Game::Map::TerrainService::instance().initialize(map_def);
    Game::Session::SessionContext::active()
        .simulation_visibility()
        .grid_for(1)
        .initialize(map_def.grid.width, map_def.grid.height, map_def.grid.tile_size);
    Game::Session::SessionContext::active()
        .simulation_visibility()
        .grid_for(1)
        .reveal_all();
    Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);
    if (auto* pathfinder = Game::Systems::NavGrid::get_pathfinder()) {
      pathfinder->update_navigation_grid();
    }
  }

  static auto
  add_builder(Engine::Core::World& world, float x, float z) -> Engine::Core::Entity* {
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

  static auto
  add_sheep(Engine::Core::World& world, float x, float z) -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    auto* transform = entity->add_component<Engine::Core::TransformComponent>();
    transform->position = {x, 0.0F, z};
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    unit->spawn_type = Game::Units::SpawnType::Sheep;
    unit->owner_id = 0;
    unit->health = 60;
    unit->max_health = 60;
    entity->add_component<Engine::Core::MovementComponent>();
    auto* wildlife = entity->add_component<Engine::Core::WildlifeComponent>();
    wildlife->species = Game::Wildlife::Species::Sheep;
    return entity;
  }

  static void order_auto_gather(Engine::Core::World& world,
                                Engine::Core::Entity* worker,
                                const std::string& priority = {}) {
    Game::Command::Command command;
    command.owner_id = 1;
    command.payload = Game::Command::SetAutoGather{
        .units = {worker->get_id()}, .active = true, .priority_product_type = priority};
    Game::Command::dispatch(world, command);
  }

  static void think(Engine::Core::World& world) {
    Game::Systems::GatherLoopSystem system;
    system.update(&world, Game::Systems::GatherLoopSystem::k_think_interval + 0.1F);
  }

  static auto builder_of(Engine::Core::Entity* worker)
      -> Engine::Core::BuilderProductionComponent* {
    return worker->get_component<Engine::Core::BuilderProductionComponent>();
  }

  static void finish_the_load(Engine::Core::Entity* worker) {
    auto* builder = builder_of(worker);
    EXPECT_TRUE(Game::Map::TerrainService::instance().harvest_world_prop(
        builder->task_target_id));
    builder->has_task_target = false;
    builder->task_target_id = 0;
    builder->task_target_reserved = false;
    builder->has_construction_site = false;
    builder->at_construction_site = false;
    builder->in_progress = false;
    builder->product_type.clear();
  }
};

TEST_F(AutoGatherTest, ABuilderOnAutoGatherClaimsTheNearestResourceByItself) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 9.0F, .z = 0.0F},
           {.type = WorldProp::Type::Boulder, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  think(world);

  const auto* builder = builder_of(worker);
  ASSERT_NE(builder, nullptr);
  EXPECT_TRUE(builder->auto_gather);
  EXPECT_TRUE(builder->has_task_target);
  EXPECT_TRUE(builder->task_target_reserved);
  EXPECT_TRUE(builder->has_construction_site);

  EXPECT_EQ(builder->product_type,
            std::string(Game::Systems::k_builder_product_collect_stone));
  EXPECT_TRUE(Game::Map::TerrainService::instance().is_world_prop_reserved(
      builder->task_target_id));
}

TEST_F(AutoGatherTest, AnExhaustedNodeSendsTheBuilderOnToTheNextOne) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F},
           {.type = WorldProp::Type::PineTree, .x = 7.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  think(world);
  auto* builder = builder_of(worker);
  ASSERT_TRUE(builder->has_task_target);
  auto const first_target = builder->task_target_id;

  finish_the_load(worker);
  think(world);

  EXPECT_TRUE(builder->auto_gather);
  EXPECT_TRUE(builder->has_task_target);
  EXPECT_NE(builder->task_target_id, first_target);
}

TEST_F(AutoGatherTest, WhenEverythingIsGoneTheOrderStandsAndTheWorkerReportsIt) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  think(world);
  finish_the_load(worker);
  think(world);

  const auto* builder = builder_of(worker);
  EXPECT_TRUE(builder->auto_gather);
  EXPECT_FALSE(builder->has_task_target);
  EXPECT_TRUE(builder->has_active_fault());

  auto const activity = Game::Systems::classify_unit_activity(*worker);
  EXPECT_EQ(activity.kind, Game::Systems::ActivityKind::AutoGather);
  EXPECT_EQ(activity.state, Game::Systems::ActivityState::Unavailable);
}

TEST_F(AutoGatherTest, AResourceWalledOffFromTheWorkerIsPassedOver) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F},
           {.type = WorldProp::Type::PineTree, .x = -6.0F, .z = 0.0F}});
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);

  (void)pathfinder->find_path({0, 0}, {1, 1});

  auto const walled_in = Game::Systems::NavGrid::world_to_grid(3.0F, 0.0F);
  for (int dx = -2; dx <= 2; ++dx) {
    for (int dz = -2; dz <= 2; ++dz) {
      if (std::abs(dx) != 2 && std::abs(dz) != 2) {
        continue;
      }
      pathfinder->set_obstacle(walled_in.x + dx, walled_in.y + dz, true);
    }
  }

  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  think(world);

  const auto* builder = builder_of(worker);
  ASSERT_TRUE(builder->has_task_target);
  EXPECT_NEAR(builder->task_target_x, -6.0F, 1.0F)
      << "the builder should skip the resource it cannot walk to";
}

TEST_F(AutoGatherTest, TwoBuildersSpreadOverTwoNodesInsteadOfOne) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F},
           {.type = WorldProp::Type::PineTree, .x = 3.5F, .z = 1.0F}});
  Engine::Core::World world;
  auto* first = add_builder(world, 0.0F, 0.0F);
  auto* second = add_builder(world, 0.5F, 0.0F);
  order_auto_gather(world, first);
  order_auto_gather(world, second);

  think(world);

  const auto* first_builder = builder_of(first);
  const auto* second_builder = builder_of(second);
  ASSERT_TRUE(first_builder->has_task_target);
  ASSERT_TRUE(second_builder->has_task_target);
  EXPECT_NE(first_builder->task_target_id, second_builder->task_target_id);
}

TEST_F(AutoGatherTest, ACrewFromASaveStillHasItsTreeToItself) {
  lay_out({{.x = 4.0F, .z = 0.0F}, {.x = 8.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* first = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, first);
  think(world);
  const auto tree = builder_of(first)->task_target_id;
  ASSERT_NE(tree, 0U);

  // A loaded battlefield brings its trees back, but not who was on them.
  Game::Map::TerrainService::instance().release_world_prop(tree);
  Game::Persistence::rebuild_gather_claims(world);

  auto* second = add_builder(world, 1.0F, 0.0F);
  order_auto_gather(world, second);
  think(world);
  ASSERT_NE(builder_of(second)->task_target_id, 0U);
  EXPECT_NE(builder_of(second)->task_target_id, tree)
      << "two crews were sent to one tree after loading";
}

TEST_F(AutoGatherTest, EquallyDistantNodesDoNotMakeTheWorkerDither) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = -4.0F, .z = 0.0F},
           {.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  think(world);
  auto* builder = builder_of(worker);
  ASSERT_TRUE(builder->has_task_target);
  auto const chosen = builder->task_target_id;

  think(world);
  think(world);

  EXPECT_EQ(builder->task_target_id, chosen);
  EXPECT_TRUE(builder->task_target_reserved);
}

TEST_F(AutoGatherTest, APlayerMoveOrderCancelsTheStandingOrder) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);
  think(world);
  ASSERT_TRUE(builder_of(worker)->auto_gather);

  Game::Systems::OrderService::prepare_for_move(
      worker, Game::Systems::MoveOrderKind::PlayerMove, false);

  EXPECT_FALSE(builder_of(worker)->auto_gather);
}

TEST_F(AutoGatherTest, AStopOrderCancelsTheStandingOrder) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  Game::Systems::OrderService::apply_stop(worker);

  EXPECT_FALSE(builder_of(worker)->auto_gather);
}

TEST_F(AutoGatherTest, AStopOrderCallsOffTheNodeTheWorkerIsAlreadyOn) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);
  think(world);
  const auto claimed = builder_of(worker)->task_target_id;
  ASSERT_TRUE(builder_of(worker)->has_task_target);
  builder_of(worker)->in_progress = true;

  Game::Command::Command command;
  command.owner_id = 1;
  command.payload = Game::Command::Stop{.units = {worker->get_id()}};
  Game::Command::dispatch(world, command);

  const auto* builder = builder_of(worker);
  EXPECT_FALSE(builder->auto_gather);
  EXPECT_FALSE(builder->has_gather_order);
  EXPECT_FALSE(builder->has_task_target);
  EXPECT_FALSE(builder->has_construction_site)
      << "a claimed node left behind walks the worker straight back to it";
  EXPECT_FALSE(builder->in_progress);
  EXPECT_FALSE(Game::Map::TerrainService::instance().is_world_prop_reserved(claimed));

  think(world);
  EXPECT_FALSE(builder_of(worker)->has_task_target);
}

TEST_F(AutoGatherTest, APlayerMoveCallsOffTheNodeTheWorkerIsAlreadyOn) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);
  think(world);
  ASSERT_TRUE(builder_of(worker)->has_task_target);

  Game::Command::Command command;
  command.owner_id = 1;
  command.payload = Game::Command::Move{.units = {worker->get_id()},
                                        .targets = {QVector3D(-4.0F, 0.0F, 0.0F)}};
  Game::Command::dispatch(world, command);

  EXPECT_FALSE(builder_of(worker)->has_task_target);
  EXPECT_FALSE(builder_of(worker)->has_construction_site);
}

TEST_F(AutoGatherTest, AStopOrderCallsOffAConstructionJob) {
  lay_out({});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  auto* builder = builder_of(worker);
  builder->product_type = "home";
  builder->has_construction_site = true;

  Game::Command::Command command;
  command.owner_id = 1;
  command.payload = Game::Command::Stop{.units = {worker->get_id()}};
  Game::Command::dispatch(world, command);

  EXPECT_FALSE(builder_of(worker)->has_construction_site);
  EXPECT_TRUE(builder_of(worker)->product_type.empty());
}

TEST_F(AutoGatherTest, TheOrderCanBeToggledOffWithoutTouchingTheRest) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);
  ASSERT_TRUE(builder_of(worker)->auto_gather);

  Game::Command::Command command;
  command.owner_id = 1;
  command.payload =
      Game::Command::SetAutoGather{.units = {worker->get_id()}, .active = false};
  Game::Command::dispatch(world, command);

  EXPECT_FALSE(builder_of(worker)->auto_gather);
}

TEST_F(AutoGatherTest, APreferredResourceWinsOverACloserOne) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 2.0F, .z = 0.0F},
           {.type = WorldProp::Type::IronOre, .x = 7.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(
      world, worker, std::string(Game::Systems::k_builder_product_collect_iron_ore));

  think(world);

  const auto* builder = builder_of(worker);
  EXPECT_EQ(builder->product_type,
            std::string(Game::Systems::k_builder_product_collect_iron_ore));
}

TEST_F(AutoGatherTest, APreferredResourceThatRanOutFallsBackToWhatIsLeft) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 2.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(
      world, worker, std::string(Game::Systems::k_builder_product_collect_iron_ore));

  think(world);

  const auto* builder = builder_of(worker);
  ASSERT_TRUE(builder->has_task_target);
  EXPECT_EQ(builder->product_type,
            std::string(Game::Systems::k_builder_product_cut_tree));
}

TEST_F(AutoGatherTest, RepeatingTheOrderLeavesAWorkerWalkingToItsNodeAlone) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 6.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);
  think(world);
  auto* builder = builder_of(worker);
  ASSERT_TRUE(builder->has_construction_site);
  auto* movement = worker->get_component<Engine::Core::MovementComponent>();
  MovementTestAccess::walk_to(
      *worker, builder->construction_site_x, builder->construction_site_z);

  order_auto_gather(world, worker);

  EXPECT_TRUE(builder->has_construction_site)
      << "a repeated order turned the worker back off the node it was walking to";
  EXPECT_TRUE(movement->get_has_target());
}

TEST_F(AutoGatherTest, ANewPriorityCallsOffTheWalkWithTheNode) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 2.0F, .z = 0.0F},
           {.type = WorldProp::Type::IronOre, .x = -7.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);
  think(world);
  auto* builder = builder_of(worker);
  ASSERT_EQ(builder->product_type,
            std::string(Game::Systems::k_builder_product_cut_tree));
  auto* movement = worker->get_component<Engine::Core::MovementComponent>();
  MovementTestAccess::walk_to(
      *worker, builder->construction_site_x, builder->construction_site_z);

  order_auto_gather(
      world, worker, std::string(Game::Systems::k_builder_product_collect_iron_ore));
  EXPECT_FALSE(movement->get_has_target())
      << "the walk to the dropped node kept going with nobody left to steer it, "
         "so the worker stalled short of it and could not take new work";

  think(world);
  EXPECT_EQ(builder->product_type,
            std::string(Game::Systems::k_builder_product_collect_iron_ore));
}

TEST_F(AutoGatherTest, ResourcesUnderFogAreLeftAlone) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Game::Systems::OwnerRegistry::instance().set_local_player_id(1);
  Game::Session::SessionContext::active()
      .simulation_visibility()
      .grid_for(1)
      .initialize(k_grid_extent, k_grid_extent, 1.0F);

  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  think(world);

  EXPECT_FALSE(builder_of(worker)->has_task_target);

  Game::Session::SessionContext::active()
      .simulation_visibility()
      .grid_for(1)
      .reveal_all();
  think(world);

  EXPECT_TRUE(builder_of(worker)->has_task_target);
}

TEST_F(AutoGatherTest, ASheepCloserThanAnyNodeIsHuntedWithoutAFoodPriority) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 9.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  auto* sheep = add_sheep(world, 3.0F, 0.0F);
  order_auto_gather(world, worker);

  think(world);

  EXPECT_EQ(builder_of(worker)->product_type,
            Game::Systems::k_builder_product_slaughter_sheep);
  EXPECT_EQ(builder_of(worker)->structure_task_entity_id, sheep->get_id());
}

TEST_F(AutoGatherTest, APreferredNodeStillBeatsACloserSheep) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 9.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  add_sheep(world, 3.0F, 0.0F);
  order_auto_gather(
      world, worker, std::string(Game::Systems::k_builder_product_cut_tree));

  think(world);

  EXPECT_EQ(builder_of(worker)->product_type,
            Game::Systems::k_builder_product_cut_tree);
  EXPECT_EQ(builder_of(worker)->structure_task_entity_id, 0U);
}

TEST_F(AutoGatherTest, ASheepUnderFogIsLeftAlone) {
  lay_out({});
  Game::Systems::OwnerRegistry::instance().set_local_player_id(1);
  Game::Session::SessionContext::active()
      .simulation_visibility()
      .grid_for(1)
      .initialize(k_grid_extent, k_grid_extent, 1.0F);

  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  add_sheep(world, 3.0F, 0.0F);
  order_auto_gather(world, worker);

  think(world);

  EXPECT_EQ(builder_of(worker)->structure_task_entity_id, 0U);

  Game::Session::SessionContext::active()
      .simulation_visibility()
      .grid_for(1)
      .reveal_all();
  think(world);

  EXPECT_NE(builder_of(worker)->structure_task_entity_id, 0U);
}

TEST_F(AutoGatherTest, WithNoDropOffLeftTheWorkerBanksTheLoadAndCarriesOn) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F},
           {.type = WorldProp::Type::PineTree, .x = 7.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  think(world);
  finish_the_load(worker);

  auto* carry = worker->add_component<Engine::Core::ResourceCarryComponent>();
  carry->amounts.add(Game::Systems::ResourceType::Wood, 20);

  int const banked_before = Game::Systems::PlayerResourceRegistry::instance().get(
      1, Game::Systems::ResourceType::Wood);

  Game::Systems::ResourceDeliverySystem delivery;
  delivery.update(&world, 0.1F);

  EXPECT_FALSE(worker->has_component<Engine::Core::ResourceCarryComponent>())
      << "a load with nowhere to go must not pin the worker forever";
  EXPECT_GT(Game::Systems::PlayerResourceRegistry::instance().get(
                1, Game::Systems::ResourceType::Wood),
            banked_before);

  think(world);
  EXPECT_TRUE(builder_of(worker)->has_task_target);
}

TEST_F(AutoGatherTest, TheStandingOrderSurvivesSaveAndLoad) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(
      world, worker, std::string(Game::Systems::k_builder_product_collect_stone));

  QJsonObject const saved = Engine::Core::Serialization::serialize_entity(worker);

  Engine::Core::World restored_world;
  auto* restored = restored_world.create_entity();
  Engine::Core::Serialization::deserialize_entity(restored, saved);

  const auto* builder =
      restored->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder, nullptr);
  EXPECT_TRUE(builder->auto_gather);
  EXPECT_EQ(builder->auto_gather_priority,
            std::string(Game::Systems::k_builder_product_collect_stone));
}

TEST_F(AutoGatherTest, TheSelectedUnitPanelNamesTheStandingOrder) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  auto const waiting = Game::Systems::classify_unit_activity(*worker);
  EXPECT_EQ(waiting.kind, Game::Systems::ActivityKind::AutoGather);
  EXPECT_EQ(waiting.state, Game::Systems::ActivityState::Queued);
  EXPECT_EQ(Game::Systems::activity_kind_id(waiting.kind), "auto_gather");

  think(world);

  auto const working = Game::Systems::classify_unit_activity(*worker);
  EXPECT_EQ(working.kind, Game::Systems::ActivityKind::ChopWood)
      << "once it is on a node the panel should name the work, not the standing order";
}

TEST_F(AutoGatherTest, AHaulHomeIsStillReportedAsADelivery) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  auto* carry = worker->add_component<Engine::Core::ResourceCarryComponent>();
  carry->amounts.add(Game::Systems::ResourceType::Wood, 20);

  auto const activity = Game::Systems::classify_unit_activity(*worker);
  EXPECT_EQ(activity.kind, Game::Systems::ActivityKind::Deliver);
}

TEST_F(AutoGatherTest, TheNearbyPatchIsWorkedBeforeAnythingAcrossTheMap) {
  lay_out_on(160,
             {{.type = WorldProp::Type::PineTree, .x = 6.0F, .z = 0.0F},
              {.type = WorldProp::Type::PineTree, .x = 60.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  think(world);

  const auto* builder = builder_of(worker);
  ASSERT_TRUE(builder->has_task_target);
  EXPECT_NEAR(builder->task_target_x, 6.0F, 1.5F)
      << "the worker walked past the patch beside it";
}

TEST_F(AutoGatherTest, AStrippedNeighbourhoodSendsTheWorkerFurtherOut) {
  const float beyond = Game::Systems::GatherLoopSystem::k_search_radius + 20.0F;
  lay_out_on(160, {{.type = WorldProp::Type::PineTree, .x = beyond, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  think(world);

  const auto* builder = builder_of(worker);
  ASSERT_TRUE(builder->has_task_target)
      << "with nothing close by the worker should still go and find the far node";
  EXPECT_NEAR(builder->task_target_x, beyond, 1.5F);
}

TEST_F(AutoGatherTest, APreferredResourceAcrossTheMapIsLeftForWorkCloseBy) {
  const float near_by = Game::Systems::GatherLoopSystem::k_search_radius + 5.0F;
  lay_out_on(160,
             {{.type = WorldProp::Type::PineTree, .x = near_by, .z = 0.0F},
              {.type = WorldProp::Type::IronOre, .x = 74.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(
      world, worker, std::string(Game::Systems::k_builder_product_collect_iron_ore));

  think(world);

  const auto* builder = builder_of(worker);
  ASSERT_TRUE(builder->has_task_target);
  EXPECT_NEAR(builder->task_target_x, near_by, 1.5F)
      << "the worker set off across the map past the trees beside it";
}

TEST_F(AutoGatherTest, ACarriedLoadIsWalkedHomeBeforeTheNextNodeIsTaken) {
  lay_out({{.type = WorldProp::Type::PineTree, .x = 3.0F, .z = 0.0F}});
  Engine::Core::World world;
  auto* worker = add_builder(world, 0.0F, 0.0F);
  order_auto_gather(world, worker);

  auto* carry = worker->add_component<Engine::Core::ResourceCarryComponent>();
  carry->amounts.add(Game::Systems::ResourceType::Wood, 20);

  think(world);

  const auto* builder = builder_of(worker);
  EXPECT_FALSE(builder->has_task_target);
  EXPECT_TRUE(builder->auto_gather);
}

} // namespace
