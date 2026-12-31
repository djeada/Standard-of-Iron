#pragma once

#include <gtest/gtest.h>

#include "game/core/component_commander.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/units/spawn_type.h"

namespace TestSupport::Commander {

class CommanderField : public ::testing::Test {
protected:
  explicit CommanderField(int grid_size)
      : grid_size_(grid_size) {}

  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NavGrid::initialize(grid_size_, grid_size_);
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  static auto create_swordsman(Engine::Core::World& world,
                               float x,
                               float z,
                               int owner) -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    if (entity == nullptr) {
      return nullptr;
    }
    auto* transform =
        entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    if (transform == nullptr || unit == nullptr) {
      return nullptr;
    }
    unit->health = 100;
    unit->max_health = 100;
    unit->owner_id = owner;
    unit->speed = 3.0F;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    return entity;
  }

  static auto create_commander(Engine::Core::World& world,
                               float x,
                               float z) -> Engine::Core::Entity* {
    auto* entity = create_swordsman(world, x, z, 1);
    if (entity == nullptr) {
      return nullptr;
    }
    auto* movement = entity->add_component<Engine::Core::MovementComponent>();
    auto* commander = entity->add_component<Engine::Core::CommanderComponent>();
    return movement != nullptr && commander != nullptr ? entity : nullptr;
  }

private:
  const int grid_size_;
};

} // namespace TestSupport::Commander
