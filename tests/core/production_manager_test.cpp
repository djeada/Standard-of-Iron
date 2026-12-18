#include <algorithm>
#include <cmath>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <vector>

#include "app/input/input_command_handler.h"
#include "game/command/command_queue.h"
#include "game/session/session_context.h"
#include "game/systems/navigation/nav_grid.h"
#define private public
#include "app/economy/production_manager.h"
#include "app/economy/production_readouts.h"
#undef private
#include "game/core/component_economy.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/map_transformer.h"
#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "game/render_bridge/picking_service.h"
#include "game/session/selection_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/economy/marketplace_system.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/wall_network_service.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/resource_types.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"
#include "scene/camera.h"

namespace {

class ProductionManagerTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Session::SessionContext::active().selection().clear_selection();
    // No fog: the collect cursor only finds resources the player has charted,
    // and an earlier test in this binary may have left an unexplored map.
    Game::Session::SessionContext::active().visibility().shutdown();
    Game::Systems::PlayerResourceRegistry::instance().clear();
    auto& resources = Game::Systems::PlayerResourceRegistry::instance();
    resources.set(1, Game::Systems::ResourceType::Wood, 1000);
    resources.set(1, Game::Systems::ResourceType::Stone, 1000);
    resources.set(1, Game::Systems::ResourceType::Iron, 1000);
    Game::Systems::NavGrid::initialize(32, 32);

    auto registry = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*registry);
    Game::Map::MapTransformer::setFactoryRegistry(std::move(registry));

    selection = &Game::Session::SessionContext::active().selection();
    ASSERT_NE(selection, nullptr);

    camera.set_perspective(60.0F, 4.0F / 3.0F, 0.1F, 100.0F);
    camera.look_at(QVector3D(0.0F, 10.0F, 10.0F),
                   QVector3D(0.0F, 0.0F, 0.0F),
                   QVector3D(0.0F, 1.0F, 0.0F));
  }

  void TearDown() override {
    Game::Map::MapTransformer::setFactoryRegistry(nullptr);
    Game::Map::TerrainService::instance().clear();
    Game::Systems::PlayerResourceRegistry::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  auto add_selected_builder(float x = 4.0F, float z = 6.0F) -> Engine::Core::Entity* {
    auto* builder = world.create_entity();
    builder->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    auto* unit =
        builder->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 10.0F);
    unit->owner_id = 1;
    unit->spawn_type = Game::Units::SpawnType::Builder;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    builder->add_component<Engine::Core::BuilderProductionComponent>();
    selection->select_unit(builder->get_id());
    return builder;
  }

  auto add_selected_production_building(Game::Units::SpawnType spawn_type,
                                        float x,
                                        float z,
                                        int owner_id = 1) -> Engine::Core::Entity* {
    auto* building = world.create_entity();
    if (building == nullptr) {
      return nullptr;
    }
    auto* transform =
        building->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    auto* unit =
        building->add_component<Engine::Core::UnitComponent>(500, 500, 0.0F, 0.0F);
    auto* production = building->add_component<Engine::Core::ProductionComponent>();
    if (transform == nullptr || unit == nullptr || production == nullptr) {
      return nullptr;
    }
    unit->owner_id = owner_id;
    unit->spawn_type = spawn_type;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    selection->select_unit(building->get_id());
    return building;
  }

  auto world_to_screen(const QVector3D& world_pos) -> QPointF {
    QPointF screen_pos;
    EXPECT_TRUE(
        camera.world_to_screen(world_pos, viewport.width, viewport.height, screen_pos));
    return screen_pos;
  }

  static auto preview_entities(const ProductionManager& manager)
      -> std::vector<Engine::Core::Entity*> {
    const auto preview = manager.construction_preview_world();
    return preview != nullptr ? preview->collect_entities_with<
                                    Engine::Core::ConstructionPreviewComponent>()
                              : std::vector<Engine::Core::Entity*>{};
  }

  auto find_spawned_unit(Game::Units::SpawnType spawn_type) -> Engine::Core::Entity* {
    for (auto* entity : world.collect_entities_with<Engine::Core::UnitComponent>()) {
      auto* unit = entity->get_component<Engine::Core::UnitComponent>();
      if (unit != nullptr && unit->spawn_type == spawn_type) {
        return entity;
      }
    }
    return nullptr;
  }

  auto find_wall_construction_site() -> Engine::Core::Entity* {
    auto sites =
        world.collect_entities_with<Engine::Core::WallConstructionSiteComponent>();
    return sites.empty() ? nullptr : sites.front();
  }

  auto add_existing_wall(float x, float z, int owner_id = 1) -> Engine::Core::Entity* {
    auto* wall = world.create_entity();
    if (wall == nullptr) {
      return nullptr;
    }

    wall->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    wall->add_component<Engine::Core::RenderableComponent>();
    auto* unit = wall->add_component<Engine::Core::UnitComponent>(800, 800, 0.0F, 0.0F);
    auto* building = wall->add_component<Engine::Core::BuildingComponent>();
    auto* wall_segment = wall->add_component<Engine::Core::WallSegmentComponent>();
    if (unit == nullptr || building == nullptr || wall_segment == nullptr) {
      return nullptr;
    }

    unit->owner_id = owner_id;
    unit->nation_id = Game::Systems::NationID::RomanRepublic;
    unit->spawn_type = Game::Units::SpawnType::WallSegment;
    const auto snapped = Game::Systems::WallNetworkService::snap_world_position(x, z);
    wall_segment->grid_x = snapped.x;
    wall_segment->grid_z = snapped.z;
    Game::Systems::BuildingCollisionRegistry::instance().register_building(
        wall->get_id(), "wall_segment", x, z, owner_id);
    return wall;
  }

  void initialize_collect_map(Game::Map::WorldProp::Type prop_type) {
    Game::Map::MapDefinition map_def;
    map_def.grid.width = 32;
    map_def.grid.height = 32;
    map_def.grid.tile_size = 1.0F;
    map_def.world_props.push_back({.type = prop_type, .x = 16.0F, .z = 16.0F});
    Game::Map::TerrainService::instance().initialize(map_def);
    Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);
  }

  void initialize_collect_hill_map(Game::Map::WorldProp::Type prop_type) {
    Game::Map::MapDefinition map_def;
    map_def.grid.width = 32;
    map_def.grid.height = 32;
    map_def.grid.tile_size = 1.0F;
    Game::Map::apply_ground_type_defaults(map_def.biome,
                                          Game::Map::GroundType::SoilRocky);
    map_def.biome.height_noise_amplitude = 0.0F;
    map_def.biome.ground_irregularity_enabled = false;
    map_def.terrain.push_back({.type = Game::Map::TerrainType::Hill,
                               .center_x = 0.5F,
                               .center_z = 0.5F,
                               .width = 9.0F,
                               .depth = 9.0F,
                               .height = 8.0F});
    map_def.world_props.push_back({.type = prop_type, .x = 16.0F, .z = 16.0F});
    Game::Map::TerrainService::instance().initialize(map_def);
    Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);
  }

  auto find_collect_target(Game::Map::WorldProp::Type prop_type)
      -> std::optional<Game::Map::WorldPropTarget> {
    auto& terrain = Game::Map::TerrainService::instance();
    switch (prop_type) {
    case Game::Map::WorldProp::Type::PineTree:
      return terrain.find_tree_near_world(0.0F, 0.0F, 100.0F);
    case Game::Map::WorldProp::Type::Boulder:
      return terrain.find_boulder_near_world(0.0F, 0.0F, 100.0F);
    case Game::Map::WorldProp::Type::IronOre:
      return terrain.find_iron_ore_near_world(0.0F, 0.0F, 100.0F);
    default:
      return std::nullopt;
    }
  }

  auto elevated_collect_click_screen(const Game::Map::WorldPropTarget& target,
                                     float minimum_ground_distance) -> QPointF {
    float const minimum_ground_distance_sq =
        minimum_ground_distance * minimum_ground_distance;
    float const surface_y = collect_surface_y(target);
    for (float const height : {4.0F, 6.0F, 8.0F, 10.0F, 12.0F}) {
      QPointF const screen =
          world_to_screen(QVector3D(target.x, surface_y + height, target.z));
      QVector3D ground_hit;
      if (!Game::Systems::PickingService::screen_to_ground(
              QPointF(screen.x(), screen.y()),
              camera,
              viewport.width,
              viewport.height,
              ground_hit)) {
        continue;
      }

      float const dx = ground_hit.x() - target.x;
      float const dz = ground_hit.z() - target.z;
      if (dx * dx + dz * dz > minimum_ground_distance_sq) {
        return screen;
      }
    }

    ADD_FAILURE()
        << "Failed to find an elevated click that misses the ground fallback window";
    return world_to_screen(QVector3D(target.x, 0.0F, target.z));
  }

  auto collect_surface_y(const Game::Map::WorldPropTarget& target) -> float {
    return Game::Map::TerrainService::instance().resolve_surface_world_y(target.x,
                                                                         target.z);
  }

  void look_at_collect_target(const Game::Map::WorldPropTarget& target,
                              const QVector3D& camera_position) {
    camera.look_at(camera_position,
                   QVector3D(target.x, collect_surface_y(target), target.z),
                   QVector3D(0.0F, 1.0F, 0.0F));
  }

  void expect_collect_order_from_elevated_click(Game::Map::WorldProp::Type prop_type,
                                                const char* expected_product_type) {
    initialize_collect_map(prop_type);
    auto target = find_collect_target(prop_type);
    ASSERT_TRUE(target.has_value());

    auto* builder = add_selected_builder(-2.0F, 2.0F);
    ProductionManager manager(&world, &picking_service, &camera);
    manager.start_builder_construction(QStringLiteral("collect"));

    QPointF const screen = elevated_collect_click_screen(*target, 1.6F);
    manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);

    ASSERT_TRUE(manager.construction_preview_active());
    EXPECT_TRUE(manager.construction_preview_valid());

    manager.on_construction_pointer_released(screen.x(), screen.y(), viewport);

    const auto* builder_prod =
        builder->get_component<Engine::Core::BuilderProductionComponent>();
    ASSERT_NE(builder_prod, nullptr);
    EXPECT_FALSE(manager.is_placing_construction());
    EXPECT_TRUE(builder_prod->has_construction_site);
    EXPECT_TRUE(builder_prod->has_task_target);
    EXPECT_EQ(builder_prod->task_target_id, target->id);

    EXPECT_NEAR(builder_prod->task_target_x, target->x, 0.0001F);
    EXPECT_NEAR(builder_prod->task_target_z, target->z, 0.0001F);

    EXPECT_NEAR(builder_prod->construction_site_x, target->x, 0.0001F);
    EXPECT_NEAR(builder_prod->construction_site_z, target->z, 0.0001F);

    EXPECT_STREQ(builder_prod->product_type.c_str(), expected_product_type);
  }

  Game::Command::ScopedImmediateDispatch immediate_orders;
  Engine::Core::World world;
  Game::Session::SelectionService* selection = nullptr;
  Game::Systems::PickingService picking_service;
  Render::GL::Camera camera;
  ViewportState viewport{800, 600};
};

TEST_F(ProductionManagerTest, NonWallBuilderConstructionStartsWithoutGhostPreview) {
  auto* builder = add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);

  manager.start_builder_construction(QStringLiteral("defense_tower"));

  const auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  EXPECT_TRUE(manager.is_placing_construction());
  EXPECT_FALSE(manager.construction_preview_active());
  EXPECT_FALSE(manager.construction_preview_valid());
  EXPECT_FALSE(builder_prod->has_construction_site);
  EXPECT_TRUE(preview_entities(manager).empty());
}

TEST_F(ProductionManagerTest, WallConstructionPreviewAppearsOnHoverAndRotates) {
  auto* builder = add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);

  manager.start_builder_construction(QStringLiteral("wall_segment"));

  const auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  EXPECT_TRUE(manager.is_placing_construction());
  EXPECT_FALSE(manager.construction_preview_active());
  EXPECT_FALSE(manager.construction_preview_valid());
  EXPECT_EQ(manager.construction_preview_segment_count(), 0);
  EXPECT_FALSE(builder_prod->has_construction_site);

  const auto next_entity = world.get_next_entity_id();
  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);

  auto previews = preview_entities(manager);
  ASSERT_EQ(previews.size(), 1U);
  EXPECT_TRUE(manager.construction_preview_active());
  EXPECT_TRUE(manager.construction_preview_valid());
  EXPECT_TRUE(manager.construction_preview_rotatable());
  EXPECT_EQ(manager.construction_preview_segment_count(), 1);
  auto* preview_transform =
      previews.front()->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(preview_transform, nullptr);
  EXPECT_FLOAT_EQ(preview_transform->rotation.y, 0.0F);

  manager.on_construction_scroll(1.0F);

  previews = preview_entities(manager);
  ASSERT_EQ(previews.size(), 1U);
  preview_transform =
      previews.front()->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(preview_transform, nullptr);
  EXPECT_FLOAT_EQ(preview_transform->rotation.y, 90.0F);
  EXPECT_EQ(world.get_next_entity_id(), next_entity);
}

TEST_F(ProductionManagerTest, WallConstructionKeepsRotatedSingleSegmentOrientation) {
  add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);

  manager.start_builder_construction(QStringLiteral("wall_segment"));

  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
  manager.on_construction_scroll(1.0F);
  manager.on_construction_pointer_pressed(screen.x(), screen.y(), viewport);
  manager.on_construction_pointer_released(screen.x(), screen.y(), viewport);

  EXPECT_FALSE(manager.is_placing_construction());

  auto* site = find_wall_construction_site();
  ASSERT_NE(site, nullptr);
  auto* transform = site->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  EXPECT_FLOAT_EQ(transform->rotation.y, 90.0F);
}

TEST_F(ProductionManagerTest,
       RotatedWallPreviewSnapsPerpendicularExtensionOffExistingWall) {
  add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);

  const QVector3D anchor_world =
      Game::Systems::NavGrid::grid_to_world(Game::Systems::Point{16, 16});
  auto* existing_wall = add_existing_wall(anchor_world.x(), anchor_world.z());
  ASSERT_NE(existing_wall, nullptr);

  manager.start_builder_construction(QStringLiteral("wall_segment"));

  const QPointF hover_screen =
      world_to_screen(anchor_world + QVector3D(0.0F, 0.0F, 0.6F));
  manager.on_construction_mouse_move(hover_screen.x(), hover_screen.y(), viewport);
  manager.on_construction_scroll(1.0F);

  auto previews = preview_entities(manager);
  ASSERT_EQ(previews.size(), 1U);
  EXPECT_TRUE(manager.construction_preview_valid());

  auto* preview_transform =
      previews.front()->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(preview_transform, nullptr);

  const QVector3D expected_world =
      Game::Systems::NavGrid::grid_to_world(Game::Systems::Point{16, 18});
  EXPECT_NEAR(preview_transform->position.x, expected_world.x(), 0.0001F);
  EXPECT_NEAR(preview_transform->position.z, expected_world.z(), 0.0001F);

  manager.on_construction_pointer_released(
      hover_screen.x(), hover_screen.y(), viewport);

  auto* site = find_wall_construction_site();
  ASSERT_NE(site, nullptr);
  auto* transform = site->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);
  EXPECT_NEAR(transform->position.x, expected_world.x(), 0.0001F);
  EXPECT_NEAR(transform->position.z, expected_world.z(), 0.0001F);
}

TEST_F(ProductionManagerTest, AGateClickedOnTheFaceOfAWallOpensThatWall) {
  add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);

  const QVector3D node =
      Game::Systems::NavGrid::grid_to_world(Game::Systems::Point{16, 16});
  std::vector<Engine::Core::EntityID> middle;
  for (int step = -4; step <= 4; ++step) {
    auto* piece =
        add_existing_wall(node.x() + 2.0F * static_cast<float>(step), node.z());
    ASSERT_NE(piece, nullptr);
    if (std::abs(step) <= 1) {
      middle.push_back(piece->get_id());
    }
  }

  const QPointF face = world_to_screen(node + QVector3D(0.0F, 1.9F, 0.0F));
  QVector3D ground;
  ASSERT_TRUE(Game::Systems::PickingService::screen_to_plane(
      camera, viewport.width, viewport.height, face, ground));
  ASSERT_GT(std::abs(ground.z() - node.z()), 1.0F)
      << "the ground behind the wall must lie in another socket";

  manager.start_builder_construction(QStringLiteral("wall_gate"));
  manager.on_construction_mouse_move(face.x(), face.y(), viewport);
  EXPECT_TRUE(manager.construction_preview_valid());
  manager.on_construction_pointer_pressed(face.x(), face.y(), viewport);
  manager.on_construction_pointer_released(face.x(), face.y(), viewport);

  auto* site = find_wall_construction_site();
  ASSERT_NE(site, nullptr);
  const auto* transform = site->get_component<Engine::Core::TransformComponent>();
  EXPECT_NEAR(transform->position.x, node.x(), 0.0001F);
  EXPECT_NEAR(transform->position.z, node.z(), 0.0001F);
  EXPECT_NEAR(std::fmod(std::abs(transform->rotation.y), 180.0F), 0.0F, 0.0001F);
  EXPECT_THAT(site->get_component<Engine::Core::WallConstructionSiteComponent>()
                  ->replaced_walls,
              ::testing::UnorderedElementsAreArray(middle));
}

TEST_F(ProductionManagerTest, DirectBuildingPlacementUsesGhostPreviewAndRotation) {
  ProductionManager manager(&world, &picking_service, &camera);

  manager.start_building_placement(QStringLiteral("defense_tower"), 1);

  EXPECT_TRUE(manager.is_placing_construction());
  EXPECT_FALSE(manager.construction_preview_active());
  EXPECT_TRUE(preview_entities(manager).empty());

  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);

  auto previews = preview_entities(manager);
  ASSERT_EQ(previews.size(), 1U);
  EXPECT_TRUE(manager.construction_preview_active());
  EXPECT_TRUE(manager.construction_preview_valid());
  auto* preview_transform =
      previews.front()->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(preview_transform, nullptr);
  EXPECT_FLOAT_EQ(preview_transform->rotation.y, 0.0F);

  manager.on_construction_scroll(2.0F);

  previews = preview_entities(manager);
  ASSERT_EQ(previews.size(), 1U);
  preview_transform =
      previews.front()->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(preview_transform, nullptr);
  EXPECT_FLOAT_EQ(preview_transform->rotation.y, 10.0F);

  manager.on_construction_confirm();

  EXPECT_FALSE(manager.is_placing_construction());
  EXPECT_FALSE(manager.construction_preview_active());
  EXPECT_TRUE(preview_entities(manager).empty());

  auto* tower = find_spawned_unit(Game::Units::SpawnType::DefenseTower);
  ASSERT_NE(tower, nullptr);
  auto* tower_transform = tower->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(tower_transform, nullptr);
  EXPECT_FLOAT_EQ(tower_transform->rotation.y, 10.0F);
}

TEST_F(ProductionManagerTest, MarketplaceConstructionInfoIncludesGoldCost) {
  const QVariantMap info =
      App::Economy::construction_info(QStringLiteral("marketplace"));
  const QVariantMap resource_costs = info.value("resource_costs").toMap();

  EXPECT_EQ(resource_costs.value("wood").toInt(), 60);
  EXPECT_EQ(resource_costs.value("stone").toInt(), 40);
  EXPECT_EQ(resource_costs.value("gold").toInt(), 50);
}

TEST_F(ProductionManagerTest, DirectMarketplacePlacementSpawnsAndRegistersBuilding) {
  ProductionManager manager(&world, &picking_service, &camera);
  auto& resources = Game::Systems::PlayerResourceRegistry::instance();
  resources.set(1, Game::Systems::ResourceType::Gold, 100);

  manager.start_building_placement(QStringLiteral("marketplace"), 1);

  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);

  ASSERT_TRUE(manager.construction_preview_valid());

  manager.on_construction_confirm();

  EXPECT_FALSE(manager.is_placing_construction());
  EXPECT_TRUE(preview_entities(manager).empty());

  auto* marketplace = find_spawned_unit(Game::Units::SpawnType::Marketplace);
  ASSERT_NE(marketplace, nullptr);
  EXPECT_TRUE(Game::Systems::MarketplaceSystem::owner_has_marketplace(world, 1));
}

TEST_F(ProductionManagerTest,
       SelectedMarketplaceStateExposesTradeRatesForOwnedSelection) {
  add_selected_production_building(Game::Units::SpawnType::Marketplace, 2.0F, 3.0F, 1);

  const QVariantMap state = App::Economy::selected_marketplace_state(&world, 1);
  const QVariantMap buy_prices = state.value("buy_prices").toMap();
  const QVariantMap sell_prices = state.value("sell_prices").toMap();

  EXPECT_TRUE(state.value("has_marketplace").toBool());
  EXPECT_EQ(state.value("trade_quantity").toInt(), 10);
  EXPECT_EQ(state.value("nation_id").toString(), QStringLiteral("roman_republic"));
  EXPECT_EQ(buy_prices.value("food").toInt(), 10);
  EXPECT_EQ(buy_prices.value("wood").toInt(), 12);
  EXPECT_EQ(buy_prices.value("stone").toInt(), 15);
  EXPECT_EQ(buy_prices.value("iron").toInt(), 20);
  EXPECT_EQ(sell_prices.value("food").toInt(), 5);
  EXPECT_EQ(sell_prices.value("wood").toInt(), 6);
  EXPECT_EQ(sell_prices.value("stone").toInt(), 8);
  EXPECT_EQ(sell_prices.value("iron").toInt(), 12);
}

TEST_F(ProductionManagerTest, MarketplaceSystemTradesEveryResourceForGold) {
  auto& resources = Game::Systems::PlayerResourceRegistry::instance();
  resources.set(1, Game::Systems::ResourceType::Gold, 100);
  resources.set(1, Game::Systems::ResourceType::Food, 5);
  resources.set(1, Game::Systems::ResourceType::Wood, 15);
  resources.set(1, Game::Systems::ResourceType::Stone, 20);
  resources.set(1, Game::Systems::ResourceType::Iron, 25);

  auto* market = world.create_entity();
  market->add_component<Engine::Core::TransformComponent>(10.0F, 0.0F, 10.0F);
  market->add_component<Engine::Core::BuildingComponent>();
  auto* market_unit =
      market->add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  market_unit->owner_id = 1;
  market_unit->spawn_type = Game::Units::SpawnType::Marketplace;
  ASSERT_TRUE(Game::Systems::MarketplaceSystem::owner_has_marketplace(world, 1));
  EXPECT_FALSE(Game::Systems::MarketplaceSystem::owner_has_marketplace(world, 2));

  auto& marketplace = Game::Systems::MarketplaceSystem::instance();

  EXPECT_TRUE(marketplace.buy_resource(world, 1, Game::Systems::ResourceType::Wood));
  EXPECT_EQ(resources.get(1, Game::Systems::ResourceType::Gold), 88);
  EXPECT_EQ(resources.get(1, Game::Systems::ResourceType::Wood), 25);

  EXPECT_TRUE(marketplace.sell_resource(world, 1, Game::Systems::ResourceType::Stone));
  EXPECT_EQ(resources.get(1, Game::Systems::ResourceType::Gold), 96);
  EXPECT_EQ(resources.get(1, Game::Systems::ResourceType::Stone), 10);

  EXPECT_TRUE(marketplace.sell_resource(world, 1, Game::Systems::ResourceType::Iron));
  EXPECT_EQ(resources.get(1, Game::Systems::ResourceType::Gold), 108);
  EXPECT_EQ(resources.get(1, Game::Systems::ResourceType::Iron), 15);

  EXPECT_TRUE(marketplace.buy_resource(world, 1, Game::Systems::ResourceType::Food))
      << "gold buys bread as readily as it buys iron";
  EXPECT_EQ(resources.get(1, Game::Systems::ResourceType::Gold), 98);
  EXPECT_EQ(resources.get(1, Game::Systems::ResourceType::Food), 15);

  EXPECT_TRUE(marketplace.sell_resource(world, 1, Game::Systems::ResourceType::Food));
  EXPECT_EQ(resources.get(1, Game::Systems::ResourceType::Gold), 103);
  EXPECT_EQ(resources.get(1, Game::Systems::ResourceType::Food), 5);
}

TEST_F(ProductionManagerTest, BuilderConstructionPreviewRotationCarriesIntoQueuedSite) {
  auto* builder = add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);

  manager.start_builder_construction(QStringLiteral("defense_tower"));

  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);

  auto previews = preview_entities(manager);
  ASSERT_EQ(previews.size(), 1U);

  manager.on_construction_scroll(3.0F);
  manager.on_construction_confirm();

  const auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  EXPECT_FALSE(manager.is_placing_construction());
  EXPECT_TRUE(builder_prod->has_construction_site);
  EXPECT_FLOAT_EQ(builder_prod->construction_site_rotation_y, 15.0F);

  EXPECT_TRUE(preview_entities(manager).empty());
  EXPECT_TRUE(world.collect_entities_with<Engine::Core::ConstructionPreviewComponent>()
                  .empty());
}

TEST_F(ProductionManagerTest,
       ResourcesSpentAfterThePreviewRefuseTheConfirmAndKeepPlacing) {
  add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);
  std::vector<QString> rejections;
  int feedback_count = 0;
  QObject::connect(
      &manager,
      &ProductionManager::construction_placement_rejected,
      [&rejections](const QString& reason) { rejections.push_back(reason); });
  QObject::connect(
      &manager,
      &ProductionManager::order_feedback,
      [&feedback_count](const App::Core::OrderOutcome&) { ++feedback_count; });

  manager.start_builder_construction(QStringLiteral("defense_tower"));
  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
  ASSERT_TRUE(manager.construction_preview_valid());

  auto& resources = Game::Systems::PlayerResourceRegistry::instance();
  resources.set(1, Game::Systems::ResourceType::Wood, 0);
  resources.set(1, Game::Systems::ResourceType::Stone, 0);
  resources.set(1, Game::Systems::ResourceType::Iron, 0);
  manager.on_construction_confirm();

  ASSERT_EQ(rejections.size(), 1U);
  EXPECT_FALSE(rejections.front().isEmpty());
  EXPECT_EQ(feedback_count, 0) << "nothing was submitted, so no order outcome exists";
  EXPECT_TRUE(manager.is_placing_construction());
  EXPECT_EQ(manager.placement_phase(), App::Economy::PlacementPhase::Previewing);
}

TEST_F(ProductionManagerTest, ABuilderLostAfterThePreviewStillEndsThePlacementCleanly) {
  auto* builder = add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);
  int feedback_count = 0;
  QObject::connect(
      &manager,
      &ProductionManager::order_feedback,
      [&feedback_count](const App::Core::OrderOutcome&) { ++feedback_count; });

  manager.start_builder_construction(QStringLiteral("defense_tower"));
  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
  ASSERT_TRUE(manager.construction_preview_active());

  world.destroy_entity(builder->get_id());
  manager.on_construction_confirm();

  EXPECT_EQ(feedback_count, 1) << "the refused order is reported through the one path";
  EXPECT_FALSE(manager.is_placing_construction());
  EXPECT_EQ(manager.placement_phase(), App::Economy::PlacementPhase::Idle);
  EXPECT_FALSE(manager.construction_preview_active());
}

TEST_F(ProductionManagerTest, ResettingMidPlacementClearsEveryPreviewEntity) {
  add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);
  manager.start_builder_construction(QStringLiteral("wall_segment"));
  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
  manager.on_construction_pointer_pressed(screen.x(), screen.y(), viewport);
  ASSERT_FALSE(preview_entities(manager).empty());
  EXPECT_EQ(manager.placement_phase(), App::Economy::PlacementPhase::Previewing);

  manager.reset_transient_state();

  EXPECT_TRUE(preview_entities(manager).empty());
  EXPECT_FALSE(manager.is_placing_construction());
  EXPECT_EQ(manager.construction_preview_segment_count(), 0);
  EXPECT_FALSE(manager.construction_preview_active());
}

TEST_F(ProductionManagerTest, DirectBuildingPlacementRejectsConfirmWithoutResources) {
  ProductionManager manager(&world, &picking_service, &camera);
  auto& resources = Game::Systems::PlayerResourceRegistry::instance();
  resources.set(1, Game::Systems::ResourceType::Wood, 0);
  resources.set(1, Game::Systems::ResourceType::Stone, 0);

  manager.start_building_placement(QStringLiteral("defense_tower"), 1);

  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
  ASSERT_FALSE(manager.construction_preview_valid())
      << "the ghost must refuse before the click, not after it.";
  EXPECT_FALSE(manager.construction_preview_reason().isEmpty())
      << "an unaffordable ghost has to say so.";

  manager.on_construction_confirm();

  EXPECT_TRUE(manager.is_placing_construction());
  EXPECT_EQ(find_spawned_unit(Game::Units::SpawnType::DefenseTower), nullptr);

  resources.set(1, Game::Systems::ResourceType::Wood, 90);
  resources.set(1, Game::Systems::ResourceType::Stone, 120);
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
  EXPECT_TRUE(manager.construction_preview_valid());
  EXPECT_TRUE(manager.construction_preview_reason().isEmpty())
      << "a buildable ghost carries no complaint.";

  manager.on_construction_confirm();

  EXPECT_FALSE(manager.is_placing_construction());
  EXPECT_NE(find_spawned_unit(Game::Units::SpawnType::DefenseTower), nullptr);
}

TEST_F(ProductionManagerTest, PreviewNamesTheReasonAFootprintIsBlocked) {
  ProductionManager manager(&world, &picking_service, &camera);

  manager.start_building_placement(QStringLiteral("defense_tower"), 1);
  const QPointF free_ground = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(free_ground.x(), free_ground.y(), viewport);
  ASSERT_TRUE(manager.construction_preview_valid());
  manager.on_construction_confirm();
  ASSERT_NE(find_spawned_unit(Game::Units::SpawnType::DefenseTower), nullptr);

  manager.start_building_placement(QStringLiteral("defense_tower"), 1);
  manager.on_construction_mouse_move(free_ground.x(), free_ground.y(), viewport);

  EXPECT_FALSE(manager.construction_preview_valid());
  EXPECT_FALSE(manager.construction_preview_reason().isEmpty())
      << "a ghost blocked by an existing building must say what is in the way, "
         "not just turn red.";
}

TEST_F(ProductionManagerTest, PreviewReasonClearsWhenThePlacementIsPutAway) {
  ProductionManager manager(&world, &picking_service, &camera);
  auto& resources = Game::Systems::PlayerResourceRegistry::instance();
  resources.set(1, Game::Systems::ResourceType::Wood, 0);
  resources.set(1, Game::Systems::ResourceType::Stone, 0);

  manager.start_building_placement(QStringLiteral("defense_tower"), 1);
  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
  ASSERT_FALSE(manager.construction_preview_reason().isEmpty());

  manager.on_construction_cancel();

  EXPECT_TRUE(manager.construction_preview_reason().isEmpty())
      << "a stale complaint must not outlive the ghost that earned it.";
}

TEST_F(ProductionManagerTest, CollectPreviewSnapsToResourceCenterWhenNearby) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 64;
  map_def.grid.height = 64;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.seed = 4242U;
  Game::Map::apply_ground_type_defaults(map_def.biome,
                                        Game::Map::GroundType::SoilRocky);
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);

  auto& terrain = Game::Map::TerrainService::instance();
  auto target = terrain.find_boulder_near_world(0.0F, 0.0F, 100.0F);
  if (!target.has_value()) {
    target = terrain.find_iron_ore_near_world(0.0F, 0.0F, 100.0F);
  }
  ASSERT_TRUE(target.has_value());

  auto* builder = add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);
  manager.start_builder_construction(QStringLiteral("collect"));

  const QPointF screen = world_to_screen(QVector3D(target->x + 0.9F, 0.0F, target->z));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);

  const auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  EXPECT_TRUE(manager.is_placing_construction());
  EXPECT_TRUE(manager.construction_preview_active());
  EXPECT_TRUE(manager.construction_preview_valid());
  EXPECT_NEAR(manager.m_session.position().x(), target->x, 0.0001F);
  EXPECT_NEAR(manager.m_session.position().z(), target->z, 0.0001F);
}

TEST_F(ProductionManagerTest,
       CollectPreviewStaysInvalidWhenPointerIsTooFarFromResource) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 64;
  map_def.grid.height = 64;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.seed = 4242U;
  Game::Map::apply_ground_type_defaults(map_def.biome,
                                        Game::Map::GroundType::SoilRocky);
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);

  auto& terrain = Game::Map::TerrainService::instance();
  auto target = terrain.find_boulder_near_world(0.0F, 0.0F, 100.0F);
  if (!target.has_value()) {
    target = terrain.find_iron_ore_near_world(0.0F, 0.0F, 100.0F);
  }
  ASSERT_TRUE(target.has_value());

  auto* builder = add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);
  manager.start_builder_construction(QStringLiteral("collect"));

  const QPointF screen = world_to_screen(QVector3D(target->x + 4.6F, 0.0F, target->z));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);

  const auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  EXPECT_TRUE(manager.is_placing_construction());
  EXPECT_FALSE(manager.construction_preview_active());
  EXPECT_FALSE(manager.construction_preview_valid());
  EXPECT_TRUE(preview_entities(manager).empty());
}

TEST_F(ProductionManagerTest, GenericCollectPicksTreeFromElevatedClick) {
  expect_collect_order_from_elevated_click(Game::Map::WorldProp::Type::PineTree,
                                           "cut_tree");
}

TEST_F(ProductionManagerTest, GenericCollectPicksBoulderFromElevatedClick) {
  expect_collect_order_from_elevated_click(Game::Map::WorldProp::Type::Boulder,
                                           "collect_stone");
}

TEST_F(ProductionManagerTest, GenericCollectPicksIronOreFromElevatedClick) {
  expect_collect_order_from_elevated_click(Game::Map::WorldProp::Type::IronOre,
                                           "collect_iron_ore");
}

TEST_F(ProductionManagerTest, GenericCollectPreviewStaysValidOnRaisedTerrain) {
  initialize_collect_hill_map(Game::Map::WorldProp::Type::PineTree);
  auto target = find_collect_target(Game::Map::WorldProp::Type::PineTree);
  ASSERT_TRUE(target.has_value());

  look_at_collect_target(*target, QVector3D(0.0F, 10.0F, 10.0F));

  auto* builder = add_selected_builder(-2.0F, 2.0F);
  ProductionManager manager(&world, &picking_service, &camera);
  manager.start_builder_construction(QStringLiteral("collect"));

  QPointF const screen = world_to_screen(
      QVector3D(target->x, collect_surface_y(*target) + 1.0F, target->z));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);

  EXPECT_TRUE(manager.construction_preview_active());
  EXPECT_EQ(manager.m_session.harvest_target_id(), target->id);
  EXPECT_NEAR(manager.m_session.position().x(), target->x, 0.0001F);
  EXPECT_NEAR(manager.m_session.position().z(), target->z, 0.0001F);
  EXPECT_TRUE(manager.construction_preview_valid());

  manager.on_construction_pointer_released(screen.x(), screen.y(), viewport);

  const auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  EXPECT_FALSE(manager.is_placing_construction());
  EXPECT_TRUE(builder_prod->has_task_target);
  EXPECT_EQ(builder_prod->task_target_id, target->id);
  EXPECT_NEAR(builder_prod->task_target_x, target->x, 0.0001F);
  EXPECT_NEAR(builder_prod->task_target_z, target->z, 0.0001F);

  EXPECT_NEAR(builder_prod->construction_site_x, target->x, 0.0001F);
  EXPECT_NEAR(builder_prod->construction_site_z, target->z, 0.0001F);

  EXPECT_STREQ(builder_prod->product_type.c_str(), "cut_tree");
}

TEST_F(ProductionManagerTest, RestartingCollectReleasesPreviousResourceReservation) {
  initialize_collect_map(Game::Map::WorldProp::Type::PineTree);
  auto target = find_collect_target(Game::Map::WorldProp::Type::PineTree);
  ASSERT_TRUE(target.has_value());

  auto* builder = add_selected_builder(-2.0F, 2.0F);
  auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);

  auto& terrain = Game::Map::TerrainService::instance();
  ASSERT_TRUE(terrain.reserve_world_prop(target->id));
  builder_prod->has_task_target = true;
  builder_prod->task_target_id = target->id;
  builder_prod->task_target_x = target->x;
  builder_prod->task_target_z = target->z;
  builder_prod->task_target_reserved = true;

  ProductionManager manager(&world, &picking_service, &camera);
  manager.start_builder_construction(QStringLiteral("collect"));

  EXPECT_TRUE(terrain.is_world_prop_reserved(target->id));
  QPointF const screen = elevated_collect_click_screen(*target, 3.6F);
  manager.on_construction_pointer_released(screen.x(), screen.y(), viewport);

  EXPECT_TRUE(terrain.is_world_prop_reserved(target->id));
  EXPECT_TRUE(builder_prod->task_target_reserved);
  EXPECT_EQ(builder_prod->task_target_id, target->id);
  EXPECT_FALSE(manager.is_placing_construction());
}

TEST_F(ProductionManagerTest, CollectCanRetaskABuilderThatIsAlreadyWorking) {
  auto* builder = add_selected_builder();
  auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  builder_prod->has_construction_site = true;
  builder_prod->product_type = "cut_tree";

  ProductionManager manager(&world, &picking_service, &camera);
  manager.start_builder_construction(QStringLiteral("collect"));

  EXPECT_TRUE(manager.is_placing_construction())
      << "a builder chopping one tree must still take a Collect order for another; "
         "otherwise the button silently does nothing after the first trip";
}

TEST_F(ProductionManagerTest, AGatheringBuilderCanStillBeSentToBuild) {
  auto* builder = add_selected_builder();
  auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  builder_prod->has_construction_site = true;
  builder_prod->in_progress = true;
  builder_prod->product_type = "collect_iron_ore";

  const auto state = App::Economy::selected_builder_state(&world);
  EXPECT_TRUE(state.value("gathering").toBool())
      << "a worker at an ore seam is not building; its Build cards must not read "
         "'Already building...'";

  ProductionManager manager(&world, &picking_service, &camera);
  manager.start_builder_construction(QStringLiteral("home"));
  EXPECT_TRUE(manager.is_placing_construction());
}

TEST_F(ProductionManagerTest, ACatapultPlacedFromTheBuilderPanelSendsTheBuilder) {
  auto* builder = add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);

  manager.start_builder_construction(QStringLiteral("catapult"));
  ASSERT_TRUE(manager.is_placing_construction());

  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
  EXPECT_TRUE(manager.construction_preview_active());
  EXPECT_TRUE(manager.construction_preview_valid())
      << manager.construction_preview_reason().toStdString();
  manager.on_construction_confirm();

  const auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  EXPECT_FALSE(manager.is_placing_construction());
  EXPECT_TRUE(builder_prod->has_construction_site);
  EXPECT_EQ(builder_prod->product_type, "catapult");
}

TEST_F(ProductionManagerTest, SiegePlacementPreviewsUseTheActualNationModels) {
  using Game::Units::SpawnType;
  auto* builder = add_selected_builder();
  auto* unit = builder->get_component<Engine::Core::UnitComponent>();
  unit->nation_id = Game::Systems::NationID::Carthage;
  ProductionManager manager(&world, &picking_service, &camera);
  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));

  for (const auto type : {SpawnType::Catapult,
                          SpawnType::Ballista,
                          SpawnType::Ram,
                          SpawnType::SiegeTower}) {
    const auto name = Game::Units::spawn_type_name(type);
    SCOPED_TRACE(name);
    manager.start_builder_construction(QString::fromUtf8(name.data(), name.size()));
    ASSERT_TRUE(manager.is_placing_construction());
    manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
    ASSERT_TRUE(manager.construction_preview_valid())
        << manager.construction_preview_reason().toStdString();
    ASSERT_TRUE(manager.construction_preview_rotatable());
    manager.on_construction_scroll(3.0F);

    const auto ghosts = preview_entities(manager);
    ASSERT_EQ(ghosts.size(), 1U);
    const auto* preview =
        ghosts.front()->get_component<Engine::Core::ConstructionPreviewComponent>();
    ASSERT_NE(preview, nullptr);
    EXPECT_EQ(preview->nation_id, unit->nation_id);
    const auto* transform =
        ghosts.front()->get_component<Engine::Core::TransformComponent>();
    const auto* renderable =
        ghosts.front()->get_component<Engine::Core::RenderableComponent>();
    ASSERT_NE(transform, nullptr);
    ASSERT_NE(renderable, nullptr);
    const auto& visuals =
        Game::Systems::TroopProfileService::instance()
            .get_profile_ref(unit->nation_id, *Game::Units::spawn_typeToTroopType(type))
            .visuals;
    EXPECT_EQ(renderable->renderer_id, visuals.renderer_id);
    EXPECT_FLOAT_EQ(transform->scale.x, visuals.render_scale);
    EXPECT_FLOAT_EQ(transform->rotation.y, 15.0F);
    EXPECT_FALSE(ghosts.front()->has_component<Engine::Core::UnitComponent>());
    manager.on_construction_cancel();
  }
}

TEST_F(ProductionManagerTest, AShortSquadCannotStartSiegePlacement) {
  auto* builder = add_selected_builder();
  builder->get_component<Engine::Core::UnitComponent>()->squad_strength = 3;
  ProductionManager manager(&world, &picking_service, &camera);
  QString refusal;
  QObject::connect(&manager,
                   &ProductionManager::construction_placement_rejected,
                   &manager,
                   [&](const QString& reason) { refusal = reason; });

  manager.start_builder_construction(QStringLiteral("catapult"));
  EXPECT_FALSE(manager.is_placing_construction());
  EXPECT_TRUE(refusal.contains(QStringLiteral("4")));
  EXPECT_TRUE(preview_entities(manager).empty());

  manager.start_builder_construction(QStringLiteral("ballista"));
  EXPECT_TRUE(manager.is_placing_construction());
}

TEST_F(ProductionManagerTest, ABallistaPlacedFromTheBuilderPanelSendsTheBuilder) {
  auto* builder = add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);

  manager.start_builder_construction(QStringLiteral("ballista"));
  ASSERT_TRUE(manager.is_placing_construction());

  const QPointF screen = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
  EXPECT_TRUE(manager.construction_preview_valid())
      << manager.construction_preview_reason().toStdString();
  manager.on_construction_confirm();

  const auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  EXPECT_FALSE(manager.is_placing_construction());
  EXPECT_TRUE(builder_prod->has_construction_site);
  EXPECT_EQ(builder_prod->product_type, "ballista");
}

TEST_F(ProductionManagerTest, ABusyCrewQueuesTheNextSiteInsteadOfDroppingTheFirst) {
  auto* builder = add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);
  const auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);

  manager.start_builder_construction(QStringLiteral("catapult"));
  ASSERT_TRUE(manager.is_placing_construction());
  const QPointF first = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(first.x(), first.y(), viewport);
  ASSERT_TRUE(manager.construction_preview_valid())
      << manager.construction_preview_reason().toStdString();
  manager.on_construction_confirm();
  ASSERT_TRUE(builder_prod->has_construction_site);
  const float first_x = builder_prod->construction_site_x;
  const float first_z = builder_prod->construction_site_z;

  manager.start_builder_construction(QStringLiteral("ballista"));
  ASSERT_TRUE(manager.is_placing_construction())
      << "a crew raising one site must still be able to place the next";
  const QPointF second = world_to_screen(QVector3D(-8.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(second.x(), second.y(), viewport);
  ASSERT_TRUE(manager.construction_preview_valid())
      << manager.construction_preview_reason().toStdString();
  manager.on_construction_confirm();

  EXPECT_EQ(builder_prod->product_type, "catapult")
      << "placing a second site must not drop the one being raised";
  EXPECT_FLOAT_EQ(builder_prod->construction_site_x, first_x);
  EXPECT_FLOAT_EQ(builder_prod->construction_site_z, first_z);
  ASSERT_EQ(builder_prod->queued_structure_sites.size(), 1U);
  EXPECT_EQ(builder_prod->queued_structure_sites.front().construction_type, "ballista");
}

TEST_F(ProductionManagerTest, BuildingStillWaitsForAFreeBuilder) {
  auto* builder = add_selected_builder();
  auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  builder_prod->has_construction_site = true;

  ProductionManager manager(&world, &picking_service, &camera);
  std::vector<App::Core::OrderOutcome> refusals;
  QObject::connect(&manager,
                   &ProductionManager::order_feedback,
                   [&refusals](const App::Core::OrderOutcome& outcome) {
                     refusals.push_back(outcome);
                   });
  manager.start_builder_construction(QStringLiteral("defense_tower"));

  EXPECT_FALSE(manager.is_placing_construction());
  ASSERT_EQ(refusals.size(), 1U) << "a press that cannot start must say why";
  EXPECT_TRUE(refusals.front().rejected());
}

TEST_F(ProductionManagerTest, AMissedCollectClickSaysWhereItLandedAndStaysArmed) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 64;
  map_def.grid.height = 64;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.procedural_trees_enabled = false;
  map_def.biome.procedural_boulders_enabled = false;
  map_def.biome.procedural_iron_ore_enabled = false;
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);

  add_selected_builder();
  ProductionManager manager(&world, &picking_service, &camera);
  manager.start_builder_construction(QStringLiteral("collect"));
  ASSERT_TRUE(manager.is_placing_construction());

  QString reason;
  std::optional<QVector3D> landed;
  QObject::connect(&manager,
                   &ProductionManager::construction_placement_rejected,
                   [&](const QString& rejected_reason) {
                     reason = rejected_reason;
                     landed = manager.release_position();
                   });

  const QPointF screen = world_to_screen(QVector3D(2.0F, 0.0F, -3.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
  manager.on_construction_pointer_released(screen.x(), screen.y(), viewport);

  EXPECT_FALSE(reason.isEmpty());
  ASSERT_TRUE(landed.has_value()) << "the refusal needs a spot to mark on the ground";
  EXPECT_NEAR(landed->x(), 2.0F, 0.5F);
  EXPECT_NEAR(landed->z(), -3.0F, 0.5F);
  EXPECT_TRUE(manager.is_placing_construction()) << "a miss must keep Collect armed";
  EXPECT_FALSE(manager.release_position().has_value());
}

TEST_F(ProductionManagerTest, CollectOnASheepBesideItsButcherStillTakesTheSheep) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 64;
  map_def.grid.height = 64;
  map_def.grid.tile_size = 1.0F;
  map_def.biome.procedural_trees_enabled = false;
  map_def.biome.procedural_boulders_enabled = false;
  map_def.biome.procedural_iron_ore_enabled = false;
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);

  auto* sheep = world.create_entity();
  sheep->add_component<Engine::Core::TransformComponent>(0.0F, 0.0F, 0.0F);
  auto* sheep_unit =
      sheep->add_component<Engine::Core::UnitComponent>(40, 40, 1.0F, 10.0F);
  sheep_unit->spawn_type = Game::Units::SpawnType::Sheep;
  sheep_unit->owner_id = 0;
  sheep->add_component<Engine::Core::WildlifeComponent>()->species =
      Game::Wildlife::Species::Sheep;

  auto* builder = add_selected_builder(0.6F, 0.0F);
  ProductionManager manager(&world, &picking_service, &camera);
  manager.start_builder_construction(QStringLiteral("collect"));
  ASSERT_TRUE(manager.is_placing_construction());

  QPointF const screen = world_to_screen(QVector3D(0.4F, 0.35F, 0.0F));
  manager.on_construction_mouse_move(screen.x(), screen.y(), viewport);
  ASSERT_TRUE(manager.construction_preview_valid())
      << manager.construction_preview_reason().toStdString();
  manager.on_construction_pointer_released(screen.x(), screen.y(), viewport);

  const auto* builder_prod =
      builder->get_component<Engine::Core::BuilderProductionComponent>();
  ASSERT_NE(builder_prod, nullptr);
  EXPECT_FALSE(manager.is_placing_construction());
  EXPECT_EQ(builder_prod->product_type, "slaughter_sheep");
  EXPECT_EQ(builder_prod->structure_task_entity_id, sheep->get_id());
}

TEST_F(ProductionManagerTest, SetRallyAtScreenTargetsOnlySelectedBarracks) {
  auto* barracks_a =
      add_selected_production_building(Game::Units::SpawnType::Barracks, -4.0F, 0.0F);
  auto* barracks_b =
      add_selected_production_building(Game::Units::SpawnType::Barracks, -2.0F, -1.5F);
  auto* home =
      add_selected_production_building(Game::Units::SpawnType::Home, -6.0F, 1.0F);
  ASSERT_NE(barracks_a, nullptr);
  ASSERT_NE(barracks_b, nullptr);
  ASSERT_NE(home, nullptr);

  auto* home_production = home->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(home_production, nullptr);
  home_production->rally_x = -9.0F;
  home_production->rally_z = 7.5F;
  home_production->rally_set = true;

  ProductionManager manager(&world, &picking_service, &camera);
  QPointF const screen = world_to_screen(QVector3D(6.0F, 0.0F, 4.0F));

  EXPECT_TRUE(manager.set_rally_at_screen(screen.x(), screen.y(), 1, viewport));

  for (auto* barracks : {barracks_a, barracks_b}) {
    auto* production = barracks->get_component<Engine::Core::ProductionComponent>();
    ASSERT_NE(production, nullptr);
    EXPECT_TRUE(production->rally_set);
    EXPECT_NEAR(production->rally_x, 6.0F, 0.05F);
    EXPECT_NEAR(production->rally_z, 4.0F, 0.05F);
  }

  EXPECT_TRUE(home_production->rally_set);
  EXPECT_FLOAT_EQ(home_production->rally_x, -9.0F);
  EXPECT_FLOAT_EQ(home_production->rally_z, 7.5F);
}

TEST_F(ProductionManagerTest, SetRallyAtScreenAlsoMovesATempleRally) {
  auto* temple =
      add_selected_production_building(Game::Units::SpawnType::Temple, -4.0F, 0.0F);
  ASSERT_NE(temple, nullptr);

  ProductionManager manager(&world, &picking_service, &camera);
  QPointF const screen = world_to_screen(QVector3D(6.0F, 0.0F, 4.0F));

  EXPECT_TRUE(manager.set_rally_at_screen(screen.x(), screen.y(), 1, viewport));

  auto* production = temple->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(production, nullptr);
  EXPECT_TRUE(production->rally_set);
  EXPECT_NEAR(production->rally_x, 6.0F, 0.05F);
  EXPECT_NEAR(production->rally_z, 4.0F, 0.05F);
}

TEST_F(ProductionManagerTest, ASelectedBarracksSaysWhenItsReserveIsExhausted) {
  auto* barracks =
      add_selected_production_building(Game::Units::SpawnType::Barracks, 0.0F, 0.0F);
  ASSERT_NE(barracks, nullptr);
  auto* production = barracks->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(production, nullptr);
  production->max_units = 60;
  production->manpower_available = 60;

  QVariantMap state = App::Economy::selected_barracks_state(&world, 1);
  EXPECT_FALSE(state.value("reserve_short").toBool());
  EXPECT_GT(state.value("cheapest_recruit_cost").toInt(), 0);

  production->manpower_available = 0;
  state = App::Economy::selected_barracks_state(&world, 1);
  EXPECT_TRUE(state.value("reserve_short").toBool());
}

TEST_F(ProductionManagerTest, ASelectedTempleReportsItsRecruitmentState) {
  auto* temple =
      add_selected_production_building(Game::Units::SpawnType::Temple, -4.0F, 0.0F);
  ASSERT_NE(temple, nullptr);
  auto* production = temple->get_component<Engine::Core::ProductionComponent>();
  ASSERT_NE(production, nullptr);
  production->max_units = 100;
  production->manpower_available = 80;

  const QVariantMap state = App::Economy::selected_temple_state(&world, 1);
  EXPECT_TRUE(state.value("has_temple").toBool());
  EXPECT_EQ(state.value("manpower_available").toInt(), 80);
  EXPECT_EQ(state.value("max_units").toInt(), 100);

  EXPECT_FALSE(
      App::Economy::selected_barracks_state(&world, 1).value("has_barracks").toBool());
}

TEST_F(ProductionManagerTest, ThePreviewNamesWhatIsInTheWay) {
  ProductionManager manager(&world, &picking_service, &camera);
  auto& resources = Game::Systems::PlayerResourceRegistry::instance();
  for (const auto type : Game::Systems::k_all_resource_types) {
    resources.set(1, type, 900);
  }

  Game::Map::TerrainService::instance().restore_from_serialized(
      64,
      64,
      1.0F,
      std::vector<float>(64U * 64U, 0.0F),
      std::vector<Game::Map::TerrainType>(64U * 64U, Game::Map::TerrainType::Flat),
      {Game::Map::RiverSegment{
          QVector3D(-30.0F, 0.0F, 0.0F), QVector3D(30.0F, 0.0F, 0.0F), 8.0F}},
      {},
      {},
      Game::Map::BiomeSettings{});

  manager.start_building_placement(QStringLiteral("home"), 1);

  const QPointF over_water = world_to_screen(QVector3D(0.0F, 0.0F, 0.0F));
  manager.on_construction_mouse_move(over_water.x(), over_water.y(), viewport);
  EXPECT_FALSE(manager.construction_preview_valid());
  EXPECT_TRUE(manager.construction_preview_reason().contains(QStringLiteral("water")))
      << "the ghost said \'" << manager.construction_preview_reason().toStdString()
      << "\' instead of naming the river";
}

} // namespace
