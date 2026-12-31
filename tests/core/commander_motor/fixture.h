#pragma once

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include "app/commander/commander_control_controller.h"
#include "game/core/component_commander.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "scene/camera.h"
#include "tests/core/commander/commander_field.h"

namespace TestSupport::Commander {

struct MotorRun {
  QVector3D final_position;
  float settled_speed{0.0F};
  float peak_speed{0.0F};
  int zero_speed_pulses{0};
  int longest_zero_run{0};
};

class CommanderMotorTest : public CommanderField {
protected:
  CommanderMotorTest()
      : CommanderField(96) {}

  static auto create_commander(Engine::Core::World& world,
                               float x,
                               float z) -> Engine::Core::Entity* {
    auto* entity = CommanderField::create_commander(world, x, z);
    if (entity != nullptr) {
      entity->get_component<Engine::Core::CommanderComponent>()->fpv_controlled = true;
    }
    return entity;
  }

  static void lay_out(std::vector<Game::Map::WorldProp> props) {
    Game::Map::MapDefinition map;
    map.coordSystem = Game::Map::CoordSystem::World;
    map.grid.width = 96;
    map.grid.height = 96;
    map.grid.tile_size = 1.0F;
    map.biome.procedural_trees_enabled = false;
    map.biome.procedural_boulders_enabled = false;
    map.biome.procedural_iron_ore_enabled = false;
    map.world_props = std::move(props);
    Game::Map::TerrainService::instance().initialize(map);
    auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
    pathfinder->mark_navigation_grid_dirty();
    pathfinder->update_navigation_grid();
  }

  static auto walk_forward_from(float x, float z, float seconds) -> QVector3D {
    Engine::Core::World world;
    auto* commander = create_commander(world, x, z);
    CommanderControlController controller;
    Render::GL::Camera camera;
    controller.input().forward = true;
    int const ticks = static_cast<int>(std::lround(seconds * 60.0F));
    for (int tick = 0; tick < ticks; ++tick) {
      EXPECT_TRUE(
          controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
    }
    auto const& at =
        commander->get_component<Engine::Core::TransformComponent>()->position;
    return {at.x, at.y, at.z};
  }

  static auto drive(float tick_seconds,
                    float seconds,
                    int forward,
                    int right,
                    float view_yaw = 0.0F) -> MotorRun {
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, 0.0F);
    EXPECT_NE(commander, nullptr);
    if (commander == nullptr) {
      return {};
    }
    auto* transform = commander->get_component<Engine::Core::TransformComponent>();

    CommanderControlController controller;
    controller.set_view_yaw(view_yaw);
    controller.set_presentation_trace_enabled(true);
    Render::GL::Camera camera;
    const auto commander_id = commander->get_id();

    auto& input = controller.input();
    input.forward = forward > 0;
    input.backward = forward < 0;
    input.right = right > 0;
    input.left = right < 0;

    MotorRun run;
    std::vector<float> speeds;
    int zero_run = 0;
    const auto ticks = static_cast<int>(std::lround(seconds / tick_seconds));
    for (int tick = 0; tick < ticks; ++tick) {
      QVector3D const before(
          transform->position.x, transform->position.y, transform->position.z);
      EXPECT_TRUE(controller.update(world, commander_id, 1, camera, tick_seconds));
      QVector3D const after(
          transform->position.x, transform->position.y, transform->position.z);
      float const speed = tick_seconds > 0.0F ? std::hypot(after.x() - before.x(),
                                                           after.z() - before.z()) /
                                                    tick_seconds
                                              : 0.0F;
      speeds.push_back(speed);
      run.peak_speed = std::max(run.peak_speed, speed);
      if (speed < 0.05F) {
        ++zero_run;
      } else {
        if (zero_run > 0) {
          ++run.zero_speed_pulses;
          run.longest_zero_run = std::max(run.longest_zero_run, zero_run);
        }
        zero_run = 0;
      }
    }

    run.final_position =
        QVector3D(transform->position.x, transform->position.y, transform->position.z);
    float total = 0.0F;
    int counted = 0;
    for (std::size_t index = speeds.size() / 2; index < speeds.size(); ++index) {
      total += speeds[index];
      ++counted;
    }
    run.settled_speed = counted > 0 ? total / static_cast<float>(counted) : 0.0F;
    return run;
  }
};

} // namespace TestSupport::Commander
