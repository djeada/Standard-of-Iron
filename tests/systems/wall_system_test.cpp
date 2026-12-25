#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "core/component_gameplay.h"
#include "core/death_sequence.h"
#include "core/entity.h"
#include "core/wall_walk_geometry.h"
#include "core/world.h"
#include "game/map/map_transformer.h"
#include "map/terrain_service.h"
#include "save/serialization.h"
#include "systems/ai_system/ai_strategy.h"
#include "systems/ai_system/ai_types.h"
#include "systems/building_collision_registry.h"
#include "systems/combat_system/damage_processor.h"
#include "systems/economy/build_site.h"
#include "systems/economy/construction_cost_catalog.h"
#include "systems/economy/production_system.h"
#include "systems/economy/production_system_wall.h"
#include "systems/nation_id.h"
#include "systems/navigation/gate_service.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/navigation/wall_network_service.h"
#include "systems/player_resource_registry.h"
#include "systems/rigid_bodies.h"
#include "systems/wall_plan_service.h"
#include "units/factory.h"
#include "units/spawn_type.h"
#include "util/box_walk.h"

using namespace Engine::Core;
using namespace Game::Systems;

namespace {

class WallMechanicsTest : public ::testing::Test {
protected:
  void SetUp() override {
    BuildingCollisionRegistry::instance().clear();
    PlayerResourceRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    NavGrid::initialize(8, 8);

    auto registry = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*registry);
    Game::Map::MapTransformer::setFactoryRegistry(std::move(registry));
  }

  void TearDown() override {
    Game::Map::MapTransformer::setFactoryRegistry(nullptr);
    Game::Map::TerrainService::instance().clear();
    PlayerResourceRegistry::instance().clear();
    BuildingCollisionRegistry::instance().clear();
  }

  auto make_wall(Engine::Core::World& world,
                 float x,
                 float y,
                 float z,
                 int owner_id,
                 int health = 800) -> Entity* {
    auto* wall = world.create_entity();
    wall->add_component<TransformComponent>(x, y, z);
    wall->add_component<RenderableComponent>();
    auto* unit = wall->add_component<UnitComponent>(health, 800, 0.0F, 0.0F);
    unit->owner_id = owner_id;
    unit->spawn_type = Game::Units::SpawnType::WallSegment;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    wall->add_component<BuildingComponent>();
    wall->add_component<WallSegmentComponent>();
    BuildingCollisionRegistry::instance().register_building(
        wall->get_id(), "wall_segment", x, z, owner_id);
    return wall;
  }

  auto wall_at(World& world, int x, int z, int owner = 1) -> EntityID {
    const auto at = NavGrid::grid_to_world({x, z});
    return make_wall(world, at.x(), at.y(), at.z(), owner)->get_id();
  }

  auto builder_at_socket(World& world) -> EntityID {
    const auto at = NavGrid::grid_to_world({4, 4});
    auto* entity = world.create_entity();
    entity->add_component<TransformComponent>(at.x(), at.y(), at.z());
    entity->add_component<BuilderProductionComponent>();
    auto* unit = entity->add_component<UnitComponent>(100, 100, 1.0F, 10.0F);
    unit->spawn_type = Game::Units::SpawnType::Builder;
    unit->owner_id = 1;
    return entity->get_id();
  }

  auto make_construction_site(Engine::Core::World& world,
                              float x,
                              float z,
                              int owner_id) -> Entity* {
    auto* site = world.create_entity();
    auto* transform = site->add_component<TransformComponent>(x, 0.0F, z);
    transform->rotation.y = 0.0F;
    auto* renderable = site->add_component<RenderableComponent>();
    renderable->visible = false;
    site->add_component<WallSegmentComponent>();
    auto* construction = site->add_component<WallConstructionSiteComponent>();
    construction->owner_id = owner_id;
    construction->nation_id = Game::Systems::NationID::RomanRepublic;
    construction->build_time = 1.0F;
    construction->progress = 0.0F;
    return site;
  }

  auto
  make_tower(Engine::Core::World& world, float x, float z, int owner_id) -> Entity* {
    auto* tower = world.create_entity();
    tower->add_component<TransformComponent>(x, 0.0F, z);
    tower->add_component<RenderableComponent>();
    auto* unit = tower->add_component<UnitComponent>(2000, 2000, 0.0F, 20.0F);
    unit->owner_id = owner_id;
    unit->spawn_type = Game::Units::SpawnType::DefenseTower;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    tower->add_component<BuildingComponent>();
    BuildingCollisionRegistry::instance().register_building(
        tower->get_id(), "defense_tower", x, z, owner_id);
    return tower;
  }
};

} // namespace

TEST_F(WallMechanicsTest, WallRunJoinsOwnedSocketsAndRejectsABlockedChain) {
  World world;
  auto& economy = PlayerResourceRegistry::instance();
  const auto price =
      construction_cost_info("wall_segment").resource_costs.get(ResourceType::Wood);
  economy.set(1, ResourceType::Wood, price);
  wall_at(world, 2, 4);
  wall_at(world, 6, 4);
  const WallPlanRequest run{.owner_id = 1, .anchor = {2, 4}, .target = {6, 4}};
  const auto quote = WallPlanService::plan(world, run);
  ASSERT_TRUE(quote.buildable());
  EXPECT_EQ(quote.valid_count, 1);
  EXPECT_EQ(quote.net_cost.get(ResourceType::Wood), price);
  EXPECT_EQ(quote.segments[1].connection_mask,
            WallNetworkService::k_connection_east |
                WallNetworkService::k_connection_west);
  const auto builder = builder_at_socket(world);
  const auto blocker = wall_at(world, 4, 4, 2);
  EXPECT_TRUE(WallPlanService::commit(world, run, quote, {builder}).empty());
  EXPECT_NE(world.get_entity(blocker), nullptr);
  EXPECT_EQ(economy.get(1, ResourceType::Wood), price);
}

TEST_F(WallMechanicsTest, GateReplacesOnlyItsThreeSocketsWhenConstructionFinishes) {
  World world;
  const auto end = wall_at(world, 4, 0);
  const auto left = wall_at(world, 4, 2);
  const auto center = wall_at(world, 4, 4);
  const auto right = wall_at(world, 4, 6);
  const auto builder = builder_at_socket(world);
  const WallPlanRequest gate{.owner_id = 1, .gate = true, .target = {4, 4}};
  const auto gross =
      construction_cost_info("wall_gate").resource_costs.get(ResourceType::Wood);
  const auto credit = 3 * dismantle_refund("wall_segment").get(ResourceType::Wood);
  auto& economy = PlayerResourceRegistry::instance();
  economy.set(1, ResourceType::Wood, gross - credit);
  const auto quote = WallPlanService::plan(world, gate, std::array{builder});
  ASSERT_TRUE(quote.buildable());
  EXPECT_FLOAT_EQ(quote.segments.front().rotation_y, 90.0F);
  EXPECT_EQ(quote.replaced, (std::vector<EntityID>{left, center, right}));
  EXPECT_EQ(quote.credit.get(ResourceType::Wood), credit);
  const auto sites = WallPlanService::commit(world, gate, quote, {builder});
  ASSERT_EQ(sites.size(), 1U);
  EXPECT_EQ(economy.get(1, ResourceType::Wood), 0);
  EXPECT_NE(world.get_entity(center), nullptr);
  EXPECT_TRUE(WallPlanService::commit(world, gate, quote, {builder}).empty());
  auto* work = world.try_get<BuilderProductionComponent>(builder);
  work->at_construction_site = true;
  work->in_progress = true;
  work->time_remaining = 0.0F;
  ProductionSystem system;
  system.update(&world, 0.1F);
  EXPECT_EQ(world.get_entity(sites.front()), nullptr);
  for (const auto id : quote.replaced) {
    EXPECT_EQ(world.get_entity(id), nullptr);
    EXPECT_EQ(BuildingCollisionRegistry::instance().find_building(id), nullptr);
  }
  EXPECT_NE(world.get_entity(end), nullptr);
  EXPECT_EQ(world.try_get<WallSegmentComponent>(end)->piece.connections,
            WallNetworkService::k_connection_south);
  const auto gates = world.entities_with<GateComponent>();
  ASSERT_EQ(gates.size(), 1U);
  EXPECT_FLOAT_EQ(world.try_get<TransformComponent>(gates.front())->rotation.y, 90.0F);
  const auto axis = QVector3D(4.0F, 0.0F, 0.0F);
  const auto position = quote.segments.front().world_position;
  GateService::refresh_blockers(world);
  EXPECT_TRUE(GateService::blocks_line(position - axis, position + axis));
  world.try_get<GateComponent>(gates.front())->open_amount = 1.0F;
  GateService::refresh_blockers(world);
  EXPECT_FALSE(GateService::blocks_line(position - axis, position + axis));
  EXPECT_EQ(economy.get(1, ResourceType::Wood), 0);
}

TEST_F(WallMechanicsTest,
       TowerReservationPersistsAndCancellationRefundsOnlyNetPayment) {
  World world;
  const auto wall = wall_at(world, 4, 4);
  world.try_get<UnitComponent>(wall)->health = 1;
  const auto builder = builder_at_socket(world);
  const std::array crew{builder};
  const WallPlanRequest tower{.owner_id = 1, .target = {4, 4}, .tower = true};
  auto& economy = PlayerResourceRegistry::instance();
  const auto cost = construction_cost_info("defense_tower").resource_costs;
  economy.set(1, ResourceType::Wood, cost.get(ResourceType::Wood));
  economy.set(1, ResourceType::Stone, 0);
  const auto short_quote = WallPlanService::plan(world, tower, crew);
  EXPECT_FALSE(short_quote.buildable());
  EXPECT_TRUE(WallPlanService::commit(world, tower, short_quote, {builder}).empty());
  economy.set(1, ResourceType::Stone, cost.get(ResourceType::Stone));
  const auto quote = WallPlanService::plan(world, tower, crew);
  ASSERT_TRUE(quote.buildable());
  EXPECT_EQ(quote.replaced, (std::vector<EntityID>{wall}));
  EXPECT_EQ(quote.credit.values, dismantle_refund("wall_segment").values);
  const auto sites = WallPlanService::commit(world, tower, quote, {builder});
  ASSERT_EQ(sites.size(), 1U);
  const auto saved = Serialization::serialize_entity(world.get_entity(sites.front()));
  World restored;
  auto* copy = restored.create_entity();
  Serialization::deserialize_entity(copy, saved);
  const auto* site = copy->get_component<WallConstructionSiteComponent>();
  ASSERT_NE(site, nullptr);
  EXPECT_EQ(site->replaced_walls, quote.replaced);
  EXPECT_EQ(site->paid.values, quote.net_cost.values);
  ProductionTasks::release_wall_sites(world, builder);
  ProductionTasks::release_wall_sites(world, builder);
  EXPECT_EQ(economy.get(1, ResourceType::Wood), cost.get(ResourceType::Wood));
  EXPECT_EQ(economy.get(1, ResourceType::Stone), cost.get(ResourceType::Stone));
  EXPECT_NE(world.get_entity(wall), nullptr);
  EXPECT_EQ(world.get_entity(sites.front()), nullptr);
}

TEST_F(WallMechanicsTest, TowerCompletesInPlaceAndJoinsTheRemainingWall) {
  World world;
  const auto wall = wall_at(world, 4, 4);
  const auto end = wall_at(world, 2, 4);
  const auto builder = builder_at_socket(world);
  const WallPlanRequest tower{.owner_id = 1, .target = {4, 4}, .tower = true};
  auto& economy = PlayerResourceRegistry::instance();
  economy.set(1, ResourceType::Wood, 100);
  economy.set(1, ResourceType::Stone, 100);
  const auto quote = WallPlanService::plan(world, tower, std::array{builder});
  const auto sites = WallPlanService::commit(world, tower, quote, {builder});
  ASSERT_EQ(sites.size(), 1U);
  auto* work = world.try_get<BuilderProductionComponent>(builder);
  work->at_construction_site = true;
  work->in_progress = true;
  work->time_remaining = 0.0F;
  ProductionSystem system;
  system.update(&world, 0.1F);
  EXPECT_EQ(world.get_entity(wall), nullptr);
  EXPECT_EQ(world.get_entity(sites.front()), nullptr);
  EXPECT_EQ(world.try_get<WallSegmentComponent>(end)->piece.connections,
            WallNetworkService::k_connection_east);
  const auto units = world.entities_with<UnitComponent>();
  EXPECT_EQ(
      std::ranges::count_if(units,
                            [&](auto id) {
                              return world.try_get<UnitComponent>(id)->spawn_type ==
                                     Game::Units::SpawnType::DefenseTower;
                            }),
      1);
  EXPECT_EQ(economy.get(1, ResourceType::Wood),
            100 - quote.net_cost.get(ResourceType::Wood));
  EXPECT_EQ(economy.get(1, ResourceType::Stone),
            100 - quote.net_cost.get(ResourceType::Stone));
}

TEST_F(WallMechanicsTest, GateCannotClaimEnemyOrUnfinishedFlanks) {
  World world;
  PlayerResourceRegistry::instance().set(1, ResourceType::Wood, 100);
  const auto center = wall_at(world, 4, 4);
  const auto enemy = wall_at(world, 6, 4, 2);
  const WallPlanRequest gate{.owner_id = 1, .gate = true, .target = {4, 4}};
  EXPECT_FALSE(WallPlanService::plan(world, gate).buildable());
  world.destroy_entity(enemy);
  const auto flank = NavGrid::grid_to_world({6, 4});
  make_construction_site(world, flank.x(), flank.z(), 1);
  EXPECT_FALSE(WallPlanService::plan(world, gate).buildable());
  EXPECT_NE(world.get_entity(center), nullptr);
  EXPECT_EQ(PlayerResourceRegistry::instance().get(1, ResourceType::Wood), 100);
}

TEST_F(WallMechanicsTest, WallSegmentUsesDedicatedFootprint) {
  const auto size = BuildingCollisionRegistry::get_building_size("wall_segment");

  EXPECT_FLOAT_EQ(size.width, 2.0F);
  EXPECT_FLOAT_EQ(size.depth, 2.0F);
}

TEST_F(WallMechanicsTest, PlacementAllowsSegmentBetweenAdjacentWalls) {
  Engine::Core::World world;

  const QVector3D left = NavGrid::grid_to_world(Game::Systems::Point{2, 4});
  const QVector3D right = NavGrid::grid_to_world(Game::Systems::Point{6, 4});
  make_wall(world, left.x(), 0.0F, left.z(), 1);
  make_wall(world, right.x(), 0.0F, right.z(), 1);

  const auto snapped = WallGridPosition{4, 4};
  const auto validation = WallNetworkService::validate_wall_segment_placement(
      world, snapped, wall_ground_probe(world), true);

  EXPECT_TRUE(validation.valid);
  EXPECT_TRUE(validation.failure_reason.empty());
}

TEST_F(WallMechanicsTest, PlacementAllowsWallTouchingTowerSocket) {
  Engine::Core::World world;

  const QVector3D tower = NavGrid::grid_to_world(Game::Systems::Point{6, 4});
  make_tower(world, tower.x(), tower.z(), 1);

  const auto snapped = WallGridPosition{4, 4};
  const auto validation = WallNetworkService::validate_wall_segment_placement(
      world, snapped, wall_ground_probe(world), true);

  EXPECT_TRUE(validation.valid);
  EXPECT_TRUE(validation.failure_reason.empty());
}

TEST_F(WallMechanicsTest, CombatDamageCollapsesWallSegmentAndOpensItsFootprint) {
  Engine::Core::World world;

  auto* attacker = world.create_entity();
  attacker->add_component<TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* attacker_unit = attacker->add_component<UnitComponent>(100, 100, 1.0F, 12.0F);
  attacker_unit->owner_id = 1;
  attacker_unit->spawn_type = Game::Units::SpawnType::Catapult;

  auto* wall = make_wall(world, 4.0F, 0.0F, 1.0F, 2, 40);
  auto* renderable = wall->get_component<RenderableComponent>();
  ASSERT_NE(renderable, nullptr);

  EXPECT_TRUE(BuildingCollisionRegistry::instance().is_point_in_building(4.0F, 1.0F));

  Game::Systems::Combat::deal_damage(&world, wall, 40, attacker->get_id());

  EXPECT_TRUE(Engine::Core::is_collapsing_structure(*wall))
      << "a destroyed segment collapses before CleanupSystem removes it";
  EXPECT_TRUE(renderable->visible);
  EXPECT_FALSE(BuildingCollisionRegistry::instance().is_point_in_building(4.0F, 1.0F))
      << "the breach opens the moment the segment falls, not when the rubble sinks";
}

TEST_F(WallMechanicsTest, BuilderConstructionSpawnsWallSegment) {
  Engine::Core::World world;

  const QVector3D site = NavGrid::grid_to_world(Game::Systems::Point{4, 4});

  auto* builder = world.create_entity();
  builder->add_component<TransformComponent>(site.x(), 0.0F, site.z());
  builder->add_component<MovementComponent>();
  auto* unit = builder->add_component<UnitComponent>(100, 100, 1.0F, 10.0F);
  unit->owner_id = 1;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->spawn_type = Game::Units::SpawnType::Builder;

  auto* production = builder->add_component<BuilderProductionComponent>();
  production->in_progress = true;
  production->time_remaining = 0.0F;
  production->product_type = "wall_segment";
  production->has_construction_site = true;
  production->construction_site_x = site.x();
  production->construction_site_z = site.z();
  production->at_construction_site = true;

  Game::Systems::ProductionSystem system;
  system.update(&world, 0.1F);

  Entity* spawned_wall = nullptr;
  for (auto* entity : world.collect_entities_with<UnitComponent>()) {
    if (entity == builder) {
      continue;
    }

    auto* spawned_unit = entity->get_component<UnitComponent>();
    if (spawned_unit != nullptr &&
        spawned_unit->spawn_type == Game::Units::SpawnType::WallSegment) {
      spawned_wall = entity;
      break;
    }
  }

  ASSERT_NE(spawned_wall, nullptr);
  EXPECT_TRUE(spawned_wall->has_component<BuildingComponent>());
  EXPECT_TRUE(
      BuildingCollisionRegistry::instance().is_point_in_building(site.x(), site.z()));
  EXPECT_TRUE(production->construction_complete);
  EXPECT_FALSE(production->has_construction_site);
  EXPECT_FALSE(production->in_progress);
}

TEST_F(WallMechanicsTest, AdjacentWallsRefreshConnectionVisuals) {
  Engine::Core::World world;

  auto* left = make_wall(world, 0.0F, 0.0F, 0.0F, 1);
  auto* right = make_wall(world, 2.0F, 0.0F, 0.0F, 1);

  WallNetworkService::refresh_world(world);

  const auto* left_wall = left->get_component<WallSegmentComponent>();
  const auto* right_wall = right->get_component<WallSegmentComponent>();
  const auto* left_renderable = left->get_component<RenderableComponent>();
  const auto* right_renderable = right->get_component<RenderableComponent>();

  ASSERT_NE(left_wall, nullptr);
  ASSERT_NE(right_wall, nullptr);
  ASSERT_NE(left_renderable, nullptr);
  ASSERT_NE(right_renderable, nullptr);

  EXPECT_EQ(left_wall->piece.connections, WallNetworkService::k_connection_east);
  EXPECT_EQ(right_wall->piece.connections, WallNetworkService::k_connection_west);
  EXPECT_NE(left_renderable->renderer_id.find("wall_segment_end"), std::string::npos);
  EXPECT_NE(right_renderable->renderer_id.find("wall_segment_end"), std::string::npos);
}

TEST_F(WallMechanicsTest, MenWalkRoundTheStairThatIsDrawnBeforeAWall) {
  for (bool const along_x : {true, false}) {
    BuildingCollisionRegistry::instance().clear();
    Engine::Core::World world;
    for (int piece = 0; piece < 9; ++piece) {
      float const along = 2.0F * static_cast<float>(piece) - 8.0F;
      make_wall(world, along_x ? along : 0.0F, 0.0F, along_x ? 0.0F : along, 1);
    }
    WallNetworkService::refresh_world(world);

    auto const solid = [](PlanarPoint at, float radius) {
      auto const& bodies = BuildingCollisionRegistry::instance().solid_bodies();
      return deepest_overlap(bodies.boxes(), at, radius);
    };
    std::size_t stairs = 0;
    for (auto [id, wall, transform] :
         world.view<const WallSegmentComponent, const TransformComponent>()) {
      if (wall.piece.stair == 0) {
        continue;
      }
      ++stairs;
      PlanarPoint const middle{.x = transform.position.x, .z = transform.position.z};
      auto const beside_the_wall = [&](int step, float across) {
        float const along = WallWalk::stair_block(step).middle();
        return WallWalk::beside(middle,
                                wall.piece.inward,
                                along * static_cast<float>(wall.piece.stair),
                                across);
      };
      for (int step = 0; step < WallWalk::k_stair_blocks; ++step) {
        EXPECT_GT(solid(beside_the_wall(step, WallWalk::k_stair_lane), 0.01F), 0.0F)
            << "along x " << along_x << ": step " << step << " is open ground";
        EXPECT_FLOAT_EQ(
            solid(beside_the_wall(step, WallWalk::k_stair_lane + 0.9F), 0.4F), 0.0F)
            << "along x " << along_x << ": and beside it he has room";
      }
    }
    EXPECT_EQ(stairs, 1U) << "along x " << along_x;
  }
}

TEST_F(WallMechanicsTest, PerpendicularWallsFormSingleCornerAndUpdateOnConnectivity) {
  Engine::Core::World world;

  auto* center = make_wall(world, 0.0F, 0.0F, 0.0F, 1);
  auto* east = make_wall(world, 2.0F, 0.0F, 0.0F, 1);
  auto* north = make_wall(world, 0.0F, 0.0F, -2.0F, 1);

  WallNetworkService::refresh_world(world);

  auto* center_wall = center->get_component<WallSegmentComponent>();
  const auto* center_renderable = center->get_component<RenderableComponent>();
  ASSERT_NE(center_wall, nullptr);
  ASSERT_NE(center_renderable, nullptr);

  EXPECT_EQ(center_wall->piece.connections,
            static_cast<std::uint8_t>(WallNetworkService::k_connection_east |
                                      WallNetworkService::k_connection_north));
  EXPECT_NE(center_renderable->renderer_id.find("wall_segment_corner"),
            std::string::npos);

  auto* south = make_wall(world, 0.0F, 0.0F, 2.0F, 1);
  WallNetworkService::refresh_world(world);

  EXPECT_EQ(center_wall->piece.connections,
            static_cast<std::uint8_t>(WallNetworkService::k_connection_east |
                                      WallNetworkService::k_connection_north |
                                      WallNetworkService::k_connection_south));
  EXPECT_NE(center_renderable->renderer_id.find("wall_segment_tee"), std::string::npos);

  auto* north_unit = north->get_component<UnitComponent>();
  ASSERT_NE(north_unit, nullptr);
  north_unit->health = 0;
  WallNetworkService::refresh_world(world);

  EXPECT_EQ(center_wall->piece.connections,
            static_cast<std::uint8_t>(WallNetworkService::k_connection_east |
                                      WallNetworkService::k_connection_south));
  EXPECT_NE(center_renderable->renderer_id.find("wall_segment_corner"),
            std::string::npos);
  EXPECT_EQ(center_renderable->renderer_id.find("wall_segment_tee"), std::string::npos);

  (void)east;
  (void)south;
}

TEST_F(WallMechanicsTest, EveryConnectionMaskOrientsItsArmsAtItsNeighbours) {

  constexpr std::array<std::uint8_t, 4> k_direction_bits{
      WallNetworkService::k_connection_north,
      WallNetworkService::k_connection_east,
      WallNetworkService::k_connection_south,
      WallNetworkService::k_connection_west};

  auto rotate_mask = [&](std::uint8_t mask, float degrees) {
    const int quarter_turns =
        ((static_cast<int>(std::lround(degrees / 90.0F)) % 4) + 4) % 4;
    std::uint8_t rotated = 0;
    for (int i = 0; i < 4; ++i) {
      if ((mask & k_direction_bits[static_cast<std::size_t>(i)]) != 0U) {
        const auto turned = static_cast<std::size_t>(((i - quarter_turns) % 4 + 4) % 4);
        rotated = static_cast<std::uint8_t>(rotated | k_direction_bits[turned]);
      }
    }
    return rotated;
  };

  const std::vector<std::pair<std::string, std::uint8_t>> k_canonical_arms{
      {"wall_segment_isolated", 0U},
      {"wall_segment_end", WallNetworkService::k_connection_east},
      {"wall_segment_straight",
       WallNetworkService::k_connection_east | WallNetworkService::k_connection_west},
      {"wall_segment_corner",
       WallNetworkService::k_connection_east | WallNetworkService::k_connection_north},
      {"wall_segment_tee",
       WallNetworkService::k_connection_east | WallNetworkService::k_connection_north |
           WallNetworkService::k_connection_south},
      {"wall_segment_cross",
       WallNetworkService::k_connection_north | WallNetworkService::k_connection_east |
           WallNetworkService::k_connection_south |
           WallNetworkService::k_connection_west},
  };

  for (std::uint8_t mask = 0; mask < 16U; ++mask) {
    const auto appearance =
        WallNetworkService::resolve_appearance(NationID::RomanRepublic, mask);

    const auto match = std::find_if(
        k_canonical_arms.begin(), k_canonical_arms.end(), [&](const auto& entry) {
          return appearance.renderer_id.find(entry.first) != std::string::npos;
        });
    ASSERT_NE(match, k_canonical_arms.end())
        << "unmapped renderer " << appearance.renderer_id;

    EXPECT_EQ(rotate_mask(match->second, appearance.rotation_y), mask)
        << "mask " << static_cast<int>(mask) << " resolved to "
        << appearance.renderer_id << " at " << appearance.rotation_y << " degrees";
  }
}

TEST_F(WallMechanicsTest, IsolatedWallsPreserveChosenOrientationAcrossRefresh) {
  Engine::Core::World world;

  auto* wall = make_wall(world, 0.0F, 0.0F, 0.0F, 1);
  auto* transform = wall->get_component<TransformComponent>();
  ASSERT_NE(transform, nullptr);
  transform->rotation.y = 90.0F;

  WallNetworkService::refresh_world(world);

  EXPECT_FLOAT_EQ(transform->rotation.y, 90.0F);
}

TEST_F(WallMechanicsTest, EnemyWallsDoNotMergeConnectionVisuals) {
  Engine::Core::World world;

  auto* left = make_wall(world, 0.0F, 0.0F, 0.0F, 1);
  auto* right = make_wall(world, 2.0F, 0.0F, 0.0F, 2);

  WallNetworkService::refresh_world(world);

  const auto* left_wall = left->get_component<WallSegmentComponent>();
  const auto* right_wall = right->get_component<WallSegmentComponent>();
  ASSERT_NE(left_wall, nullptr);
  ASSERT_NE(right_wall, nullptr);

  EXPECT_EQ(left_wall->piece.connections, 0);
  EXPECT_EQ(right_wall->piece.connections, 0);
}

TEST_F(WallMechanicsTest, WallConnectionsIncludeFriendlyTowerSockets) {
  Engine::Core::World world;

  auto* wall = make_wall(world, 0.0F, 0.0F, 0.0F, 1);
  make_tower(world, 2.0F, 0.0F, 1);

  WallNetworkService::refresh_world(world);

  const auto* wall_segment = wall->get_component<WallSegmentComponent>();
  ASSERT_NE(wall_segment, nullptr);
  EXPECT_EQ(wall_segment->piece.connections, WallNetworkService::k_connection_east);
}

TEST_F(WallMechanicsTest, ConstructionSitesUseSiteOwnerForFriendlyTowerSockets) {
  Engine::Core::World world;

  auto* site = make_construction_site(world, 0.0F, 0.0F, 1);
  make_tower(world, 2.0F, 0.0F, 1);

  WallNetworkService::refresh_world(world);

  const auto* wall_segment = site->get_component<WallSegmentComponent>();
  ASSERT_NE(wall_segment, nullptr);
  EXPECT_EQ(wall_segment->piece.connections, WallNetworkService::k_connection_east);
}

TEST_F(WallMechanicsTest, TowerSnapSocketFindsNearestFriendlyWallEndpoint) {
  Engine::Core::World world;

  make_wall(world, 0.0F, 0.0F, 0.0F, 1);
  const auto wall_grid = WallNetworkService::snap_world_position(0.0F, 0.0F);
  const auto endpoint_world = NavGrid::grid_to_world(Game::Systems::Point{
      wall_grid.x + WallNetworkService::k_segment_spacing, wall_grid.z});

  const auto snapped =
      WallNetworkService::find_tower_snap_socket(world,
                                                 1,
                                                 endpoint_world.x() + 0.1F,
                                                 endpoint_world.z() + 0.1F,
                                                 wall_ground_probe(world));

  ASSERT_TRUE(snapped.has_value());
  EXPECT_EQ(snapped->x, wall_grid.x + WallNetworkService::k_segment_spacing);
  EXPECT_EQ(snapped->z, wall_grid.z);
}

TEST_F(WallMechanicsTest, TowerSnapSocketRejectsOccupiedEndpoint) {
  Engine::Core::World world;

  make_wall(world, 0.0F, 0.0F, 0.0F, 1);
  make_tower(world, 2.0F, 0.0F, 1);
  const auto wall_grid = WallNetworkService::snap_world_position(0.0F, 0.0F);
  const auto endpoint_world = NavGrid::grid_to_world(Game::Systems::Point{
      wall_grid.x + WallNetworkService::k_segment_spacing, wall_grid.z});

  const auto snapped =
      WallNetworkService::find_tower_snap_socket(world,
                                                 1,
                                                 endpoint_world.x() + 0.1F,
                                                 endpoint_world.z() + 0.1F,
                                                 wall_ground_probe(world));

  EXPECT_FALSE(snapped.has_value());
}

TEST_F(WallMechanicsTest, BuilderConstructionQueueConsumesMultipleWallSites) {
  Engine::Core::World world;

  auto* first_site = make_construction_site(world, 2.0F, 0.0F, 1);
  auto* second_site = make_construction_site(world, 4.0F, 0.0F, 1);

  const auto first_site_id = first_site->get_id();
  const auto second_site_id = second_site->get_id();

  auto* builder = world.create_entity();
  builder->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  builder->add_component<MovementComponent>();
  auto* unit = builder->add_component<UnitComponent>(100, 100, 1.0F, 10.0F);
  unit->owner_id = 1;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->spawn_type = Game::Units::SpawnType::Builder;

  auto* production = builder->add_component<BuilderProductionComponent>();
  production->product_type = "wall_segment";
  production->build_time = 1.0F;
  production->time_remaining = 0.0F;
  production->has_construction_site = true;
  production->construction_site_entity_id = first_site_id;
  production->construction_site_x = 2.0F;
  production->construction_site_z = 0.0F;
  production->at_construction_site = true;
  production->in_progress = true;
  production->queued_construction_site_ids.push_back(second_site_id);

  Game::Systems::ProductionSystem system;
  system.update(&world, 0.1F);

  EXPECT_EQ(world.get_entity(first_site_id), nullptr);
  EXPECT_FALSE(production->has_construction_site);
  EXPECT_EQ(production->queued_construction_site_ids.size(), 1U);

  system.update(&world, 0.1F);

  EXPECT_TRUE(production->has_construction_site);
  EXPECT_EQ(production->construction_site_entity_id, second_site_id);
  EXPECT_FLOAT_EQ(production->construction_site_x, 4.0F);
}

TEST_F(WallMechanicsTest, InvalidatedWallSiteRefundsWoodAndAdvancesQueue) {
  Engine::Core::World world;

  PlayerResourceRegistry::instance().set(1, ResourceType::Wood, 0);
  PlayerResourceRegistry::instance().set(2, ResourceType::Wood, 0);

  auto* first_site = make_construction_site(world, 2.0F, 0.0F, 1);
  auto* second_site = make_construction_site(world, 4.0F, 0.0F, 1);

  const auto first_site_id = first_site->get_id();
  const auto second_site_id = second_site->get_id();
  make_wall(world, 2.0F, 0.0F, 0.0F, 3);

  auto* builder = world.create_entity();
  builder->add_component<TransformComponent>(2.0F, 0.0F, 0.0F);
  builder->add_component<MovementComponent>();
  auto* unit = builder->add_component<UnitComponent>(100, 100, 1.0F, 10.0F);
  unit->owner_id = 2;
  unit->nation_id = Game::Systems::NationID::RomanRepublic;
  unit->spawn_type = Game::Units::SpawnType::Builder;

  auto* production = builder->add_component<BuilderProductionComponent>();
  production->product_type = "wall_segment";
  production->build_time = 1.0F;
  production->time_remaining = 0.0F;
  production->has_construction_site = true;
  production->construction_site_entity_id = first_site_id;
  production->construction_site_x = 2.0F;
  production->construction_site_z = 0.0F;
  production->at_construction_site = true;
  production->in_progress = true;
  production->queued_construction_site_ids.push_back(second_site_id);

  Game::Systems::ProductionSystem system;
  system.update(&world, 0.1F);

  EXPECT_EQ(world.get_entity(first_site_id), nullptr);
  EXPECT_EQ(PlayerResourceRegistry::instance().get(1, ResourceType::Wood),
            WallNetworkService::k_wall_segment_wood_cost);
  EXPECT_EQ(PlayerResourceRegistry::instance().get(2, ResourceType::Wood), 0);
  EXPECT_TRUE(production->has_construction_site);
  EXPECT_EQ(production->construction_site_entity_id, second_site_id);
  EXPECT_FALSE(production->in_progress);
  EXPECT_FALSE(production->construction_complete);
  EXPECT_TRUE(production->queued_construction_site_ids.empty());
}

TEST(WallBuilderProductionTest, WallSegmentSpawnTypeExists) {

  constexpr auto wall_type = Game::Units::SpawnType::WallSegment;
  EXPECT_NE(wall_type, Game::Units::SpawnType::DefenseTower);
  EXPECT_NE(wall_type, Game::Units::SpawnType::Barracks);
  EXPECT_NE(wall_type, Game::Units::SpawnType::Home);
}

TEST(WallBuilderProductionTest, BuilderProductionComponentProductTypeStorable) {
  BuilderProductionComponent comp;
  comp.product_type = "wall_segment";
  EXPECT_EQ(comp.product_type, "wall_segment");
}

TEST(AIWallStrategyTest, DefensiveStrategyWantsWalls) {
  auto config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Defensive);
  EXPECT_GT(config.desired_wall_segment_count, 0);
}

TEST(AIWallStrategyTest, RusherStrategyWantsNoWalls) {
  auto config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Rusher);
  EXPECT_EQ(config.desired_wall_segment_count, 0);
}

TEST(AIWallStrategyTest, AggressiveStrategyWantsNoWalls) {
  auto config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Aggressive);
  EXPECT_EQ(config.desired_wall_segment_count, 0);
}

TEST(AIWallStrategyTest, BalancedStrategyWantsAtLeastOneWall) {
  auto config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Balanced);
  EXPECT_GE(config.desired_wall_segment_count, 1);
}

TEST(AIWallStrategyTest, HighDefensePersonalityBoostsWallCount) {
  auto config = Game::Systems::AI::AIStrategyFactory::create_config(
      Game::Systems::AI::AIStrategy::Balanced);
  const int baseline = config.desired_wall_segment_count;
  Game::Systems::AI::AIStrategyFactory::apply_personality(config, 0.5F, 0.8F, 0.5F);
  EXPECT_GE(config.desired_wall_segment_count, baseline);
}

TEST(AIWallContextTest, AIContextHasWallSegmentCount) {
  Game::Systems::AI::AIContext ctx;
  ctx.wall_segment_count = 5;
  EXPECT_EQ(ctx.wall_segment_count, 5);
}

TEST(AIWallContextTest, MacroTargetsHasWallSegmentCount) {
  Game::Systems::AI::AIContext::MacroTargets targets;
  targets.wall_segment_count = 3;
  EXPECT_EQ(targets.wall_segment_count, 3);
}

TEST_F(WallMechanicsTest, FreeformWallsKeepTheirBearingAndStayOutOfTheNetwork) {
  Engine::Core::World world;

  auto* angled = make_wall(world, 0.0F, 0.0F, 0.0F, 1);
  auto* angled_transform = angled->get_component<TransformComponent>();
  ASSERT_NE(angled_transform, nullptr);
  angled_transform->rotation.y = 37.0F;

  auto* neighbour = make_wall(world, 2.0F, 0.0F, 0.0F, 1);

  WallNetworkService::refresh_world(world);

  EXPECT_FLOAT_EQ(angled_transform->rotation.y, 37.0F)
      << "a refresh must not snap a freeform wall back onto a quarter turn";
  EXPECT_EQ(angled->get_component<WallSegmentComponent>()->piece.connections, 0U);
  EXPECT_EQ(neighbour->get_component<WallSegmentComponent>()->piece.connections, 0U)
      << "an angled link is not a network neighbour of an axis-aligned one";
  EXPECT_TRUE(WallSegmentComponent::is_freeform_rotation(37.0F));
  EXPECT_FALSE(WallSegmentComponent::is_freeform_rotation(270.0F));
}
