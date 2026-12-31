#pragma once

#include <QVector3D>

#include <gtest/gtest.h>
#include <vector>

#include "core/component_gameplay.h"
#include "core/world.h"
#include "game/formation/army_formation_registry.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/movement/movement_pipeline.h"
#include "game/systems/navigation/nav_grid.h"

namespace TestSupport::Movement {

class CommandServiceTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Formation::ArmyFormationRegistry::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NavGrid::initialize(32, 32);
  }

  void TearDown() override {
    Game::Formation::ArmyFormationRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  static auto create_unit(Engine::Core::World& world,
                          float x,
                          float z,
                          Game::Units::SpawnType spawn_type) -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    if (entity == nullptr) {
      return nullptr;
    }
    auto* transform = entity->add_component<Engine::Core::TransformComponent>();
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    auto* movement = entity->add_component<Engine::Core::MovementComponent>();
    if (transform == nullptr || unit == nullptr || movement == nullptr) {
      return nullptr;
    }

    transform->position = {x, 0.0F, z};
    unit->spawn_type = spawn_type;
    unit->speed = 3.0F;
    return entity;
  }

  static void run_movement_for(Engine::Core::World& world,
                               const std::vector<Engine::Core::Entity*>& units,
                               int steps = 180,
                               float delta_time = 0.1F) {
    Game::Systems::MovementPipeline movement_system;
    for (int i = 0; i < steps; ++i) {
      movement_system.update(&world, delta_time);
      for (auto* unit : units) {
        ASSERT_NE(unit, nullptr);
        auto* transform = unit->get_component<Engine::Core::TransformComponent>();
        ASSERT_NE(transform, nullptr);
        auto const current_grid = Game::Systems::NavGrid::world_to_grid(
            transform->position.x, transform->position.z);
        EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(current_grid))
            << "unit=" << unit->get_id() << " world=(" << transform->position.x << ", "
            << transform->position.z << ") grid=(" << current_grid.x << ", "
            << current_grid.y << ")";
      }
    }
  }
};

} // namespace TestSupport::Movement
