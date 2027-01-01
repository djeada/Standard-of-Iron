#pragma once

#include <gtest/gtest.h>
#include <memory>

#include "core/entity.h"
#include "core/world.h"
#include "map/terrain_service.h"

namespace TestSupport::SerializationCases {

class SerializationTest : public ::testing::Test {
protected:
  void SetUp() override { world = std::make_unique<Engine::Core::World>(); }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    world.reset();
  }

  std::unique_ptr<Engine::Core::World> world;
};

} // namespace TestSupport::SerializationCases
