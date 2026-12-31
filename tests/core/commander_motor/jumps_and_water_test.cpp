#include "game/commander/commander_locomotion.h"
#include "game/commander/commander_motor.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/camera_obstruction.h"
#include "game/systems/ford_system.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/terrain_alignment_system.h"
#include "game/systems/render_effects_frame.h"
#include "game/systems/rigid_bodies.h"
#include "tests/core/commander_motor/fixture.h"

namespace TestSupport::Commander {

void block_row(float z) {
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  for (int offset = -12; offset <= 12; ++offset) {
    auto const cell =
        Game::Systems::NavGrid::world_to_grid(static_cast<float>(offset), z);
    pathfinder->set_obstacle(cell.x, cell.y, true);
  }
}

TEST_F(CommanderMotorTest, AJumpIntoAWallStaysOutsideItAndNeverSnapsBack) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();
  block_row(2.0F);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;
  constexpr float dt = 1.0F / 60.0F;
  controller.input().forward = true;
  for (int tick = 0; tick < 12; ++tick) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, dt));
  }

  controller.request_jump();
  int airborne_ticks = 0;
  for (int tick = 0; tick < 90; ++tick) {
    QVector3D const before(transform->position.x, 0.0F, transform->position.z);
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, dt));
    QVector3D const after(transform->position.x, 0.0F, transform->position.z);
    airborne_ticks += data->jump_active ? 1 : 0;
    auto const& motor = controller.presentation_trace().motor;
    EXPECT_TRUE(Game::Commander::CommanderMotor::is_walkable_at(
        *commander, after.x(), after.z()))
        << "tick " << tick << " left the body inside the wall at z = " << after.z();
    EXPECT_LT(after.z(), 2.0F) << "tick " << tick;
    EXPECT_FLOAT_EQ(motor.snap_back_distance, 0.0F) << "tick " << tick;
    EXPECT_NE(motor.displacement_source,
              Game::Commander::CommanderDisplacementSource::JumpRecovery)
        << "tick " << tick;
    EXPECT_LE((after - before).length(), 7.0F * dt)
        << "tick " << tick << " displaced the body discontinuously";
  }
  EXPECT_GT(airborne_ticks, 30) << "the jump never left the ground";
}

TEST_F(CommanderMotorTest, AirborneMomentumIsCommittedAtTakeoff) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  auto* data = commander->get_component<Engine::Core::CommanderComponent>();

  CommanderControlController controller;
  Render::GL::Camera camera;
  constexpr float dt = 1.0F / 60.0F;
  auto step = [&]() -> QVector3D {
    QVector3D const before(transform->position.x, 0.0F, transform->position.z);
    EXPECT_TRUE(controller.update(world, commander->get_id(), 1, camera, dt));
    return (QVector3D(transform->position.x, 0.0F, transform->position.z) - before) /
           dt;
  };
  auto land = [&]() {
    for (int tick = 0; tick < 120 && data->jump_active; ++tick) {
      static_cast<void>(step());
    }
    ASSERT_FALSE(data->jump_active);
  };

  controller.input().forward = true;
  QVector3D takeoff;
  for (int tick = 0; tick < 60; ++tick) {
    takeoff = step();
  }
  ASSERT_GT(takeoff.z(), 3.0F);

  controller.request_jump();
  static_cast<void>(step());
  ASSERT_TRUE(data->jump_active);
  controller.input().forward = false;
  QVector3D last = takeoff;
  while (data->jump_active) {
    QVector3D const velocity = step();
    if (data->jump_active) {
      last = velocity;
    }
  }
  EXPECT_GE(last.z(), 0.95F * takeoff.z())
      << "releasing input braked the jump from " << takeoff.z() << " to " << last.z()
      << " m/s";
  land();

  controller.input().forward = true;
  for (int tick = 0; tick < 60; ++tick) {
    takeoff = step();
  }
  controller.request_jump();
  static_cast<void>(step());
  ASSERT_TRUE(data->jump_active);
  controller.input().forward = false;
  controller.input().backward = true;
  QVector3D previous = takeoff;
  int airborne = 0;
  while (data->jump_active) {
    QVector3D const velocity = step();
    if (!data->jump_active) {
      break;
    }
    EXPECT_LE((velocity - previous).length(),
              (k_commander_air_acceleration_mps2 * dt) + 1.0e-3F)
        << "airborne tick " << airborne;
    if (airborne < 24) {
      EXPECT_GT(velocity.z(), 0.0F)
          << "airborne tick " << airborne << " already flipped the jump";
    }
    previous = velocity;
    ++airborne;
  }
  EXPECT_GT(airborne, 30);
}

TEST_F(CommanderMotorTest, WadingWalkAndSprintUseSharedWaterAndChillRules) {
  for (const float hz : {30.0F, 60.0F, 120.0F}) {
    for (const bool sprint : {false, true}) {
      Engine::Core::World world;
      auto* entity = create_commander(world, 0.0F, 0.0F);
      auto* water = entity->add_component<Engine::Core::WadingComponent>();
      water->depth = 0.45F;
      water->speed = 0.55F;
      water->chill = 1.0F;
      auto* transform = entity->get_component<Engine::Core::TransformComponent>();
      CommanderControlController controller;
      Render::GL::Camera camera;
      controller.input().forward = true;
      controller.input().run = sprint;
      const float dt = 1.0F / hz;
      float speed = 0.0F;
      for (int tick = 0; tick < static_cast<int>(hz); ++tick) {
        const float before = transform->position.z;
        ASSERT_TRUE(controller.update(world, entity->get_id(), 1, camera, dt));
        speed = (transform->position.z - before) / dt;
      }
      EXPECT_NEAR(speed, 3.75F * 0.55F * 0.9F, 0.01F);
      auto* stamina = entity->get_component<Engine::Core::StaminaComponent>();
      ASSERT_NE(stamina, nullptr);
      EXPECT_FALSE(stamina->run_requested)
          << "sprint input must not drain stamina in a ford";

      water->depth = 0.0F;
      for (int tick = 0; tick < static_cast<int>(hz); ++tick) {
        const float before = transform->position.z;
        ASSERT_TRUE(controller.update(world, entity->get_id(), 1, camera, dt));
        speed = (transform->position.z - before) / dt;
      }
      const float run_scale =
          sprint ? Engine::Core::StaminaComponent::k_run_speed_multiplier : 1.0F;
      EXPECT_NEAR(speed, 3.75F * 0.9F * run_scale, 0.01F);
      EXPECT_EQ(stamina->run_requested, sprint);
    }
  }
}

TEST_F(CommanderMotorTest, WadingScalesDodgeTravelWithoutChangingItsTimelineOrCost) {
  struct Result {
    float distance;
    float stamina;
    int frames;
  };
  auto dodge = [&](bool wet) {
    Engine::Core::World world;
    auto* entity = create_commander(world, 0.0F, 0.0F);
    if (wet) {
      auto* water = entity->add_component<Engine::Core::WadingComponent>();
      water->depth = 0.45F;
      water->speed = 0.55F;
    }
    auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    CommanderControlController controller;
    Render::GL::Camera camera;
    controller.input().forward = true;
    controller.request_dodge();
    int frames = 0;

    for (int tick = 0; tick < 30; ++tick) {
      EXPECT_TRUE(controller.update(world, entity->get_id(), 1, camera, 1.0F / 60.0F));
      EXPECT_FALSE(
          entity->get_component<Engine::Core::StaminaComponent>()->run_requested);
      if (entity->get_component<Engine::Core::CommanderComponent>()->dodge_active) {
        ++frames;
      }
    }
    return Result{transform->position.z,
                  entity->get_component<Engine::Core::StaminaComponent>()->stamina,
                  frames};
  };
  const auto dry = dodge(false);
  const auto wet = dodge(true);
  ASSERT_GT(dry.distance, 1.0F);
  EXPECT_NEAR(wet.distance, dry.distance * 0.55F, 0.02F);
  EXPECT_FLOAT_EQ(wet.stamina, dry.stamina);
  EXPECT_EQ(wet.frames, dry.frames);
}

TEST_F(CommanderMotorTest, FordBridgeAndDeepWaterKeepTheirSharedTraversalRules) {
  Game::Map::MapDefinition map;
  map.coordSystem = Game::Map::CoordSystem::World;
  map.grid.width = 96;
  map.grid.height = 96;
  map.grid.tile_size = 1.0F;
  map.biome.procedural_trees_enabled = false;
  map.biome.procedural_boulders_enabled = false;
  map.biome.procedural_iron_ore_enabled = false;
  map.rivers.push_back(
      {QVector3D(-48.0F, 0.0F, 0.0F), QVector3D(48.0F, 0.0F, 0.0F), 8.0F});
  map.fords.push_back({QStringLiteral("ford"),
                       QVector3D(0.0F, 0.0F, 0.0F),
                       14.0F,
                       {.depth = 0.45F, .speed = 0.55F}});
  map.bridges.push_back(
      {QVector3D(24.0F, 0.0F, -11.0F), QVector3D(24.0F, 0.0F, 11.0F), 8.0F, 0.5F});
  auto& terrain = Game::Map::TerrainService::instance();
  terrain.initialize(map);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  pathfinder->mark_navigation_grid_dirty();
  pathfinder->update_navigation_grid();

  for (const float hz : {30.0F, 60.0F, 120.0F}) {
    for (const float lane_x : {-24.0F, 0.0F, 24.0F}) {
      Engine::Core::World world;
      auto* entity = create_commander(world, lane_x, -14.0F);
      auto* transform = entity->get_component<Engine::Core::TransformComponent>();
      world.add_system(std::make_unique<Game::Systems::TerrainAlignmentSystem>());
      Game::Systems::FordSystem ford({.terrain = terrain});
      CommanderControlController controller;
      Render::GL::Camera camera;
      controller.input().forward = true;
      controller.input().run = true;
      const float dt = 1.0F / hz;
      int wet_ticks = 0;
      bool exited_water = false;
      bool crossed_deck = false;
      for (int tick = 0; tick < static_cast<int>(hz * 14.0F); ++tick) {
        ford.update(&world, dt);
        const auto* water = entity->get_component<Engine::Core::WadingComponent>();
        const bool wet = water != nullptr && water->in_water();
        ASSERT_TRUE(controller.update(world, entity->get_id(), 1, camera, dt));
        if (wet) {
          ++wet_ticks;
          EXPECT_FALSE(
              entity->get_component<Engine::Core::StaminaComponent>()->run_requested);
        } else if (wet_ticks > 0) {
          exited_water = true;
        }
        world.update(dt);
        EXPECT_NEAR(transform->position.y,
                    terrain.resolve_surface_world_y(transform->position.x,
                                                    transform->position.z),
                    0.001F);
        crossed_deck |= lane_x == 24.0F && std::abs(transform->position.z) < 1.0F &&
                        transform->position.y > 0.1F;
        if (transform->position.z >= 14.0F) {
          break;
        }
      }
      if (lane_x == -24.0F) {
        EXPECT_LT(transform->position.z, -3.0F)
            << "deep water must block direct control";
        EXPECT_EQ(wet_ticks, 0);
      } else {
        EXPECT_GE(transform->position.z, 14.0F)
            << "crossing stalled at " << hz << " Hz";
        if (lane_x == 0.0F) {
          EXPECT_GT(wet_ticks, static_cast<int>(hz));
          EXPECT_TRUE(exited_water);
        } else {
          EXPECT_EQ(wet_ticks, 0) << "the bridge deck must remain dry";
          EXPECT_TRUE(crossed_deck);
        }
      }
    }
  }
}

TEST_F(CommanderMotorTest, ALeapKeepsItsDistanceAcrossTickRatesAndHitches) {
  for (const auto& steps :
       std::vector<std::vector<float>>{{1.0F / 30.0F},
                                       {1.0F / 60.0F},
                                       {1.0F / 120.0F},
                                       {1.0F / 120.0F, 0.033F, 0.05F, 0.1F}}) {
    for (const bool wet : {false, true}) {
      Engine::Core::World world;
      auto* entity = create_commander(world, 0.0F, 0.0F);
      if (wet) {
        auto* water = entity->add_component<Engine::Core::WadingComponent>();
        water->depth = 0.45F;
        water->speed = 0.55F;
      }
      auto* transform = entity->get_component<Engine::Core::TransformComponent>();
      const auto* data = entity->get_component<Engine::Core::CommanderComponent>();
      CommanderControlController controller;
      Render::GL::Camera camera;
      controller.request_dodge();
      float first_speed = 0.0F;
      float final_speed = 0.0F;
      float landed_at = 0.0F;
      int roll_ticks = 0;
      for (int tick = 0; tick < 100; ++tick) {
        const float dt = steps[tick % steps.size()];
        const float before = transform->position.z;
        ASSERT_TRUE(controller.update(world, entity->get_id(), 1, camera, dt));
        if (!data->dodge_active) {
          break;
        }
        landed_at = transform->position.z;
        final_speed = (landed_at - before) / dt;
        if (roll_ticks++ == 0) {
          first_speed = final_speed;
        }
      }
      ASSERT_GT(roll_ticks, 0);
      EXPECT_FALSE(data->dodge_active);
      EXPECT_NEAR(landed_at, 2.5F * (wet ? 0.55F : 1.0F), 0.001F);
      EXPECT_GT(first_speed, final_speed * 1.3F)
          << "he must leave the ground faster than he comes down on it";
    }
  }
}

TEST_F(CommanderMotorTest, HisLegsAreHisOwnTheMomentHeLands) {
  constexpr float k_dt = 1.0F / 60.0F;
  constexpr int k_landing_ticks = 24;
  for (const bool keeps_going : {true, false}) {
    Engine::Core::World world;
    auto* entity = create_commander(world, 0.0F, 0.0F);
    auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    const auto* data = entity->get_component<Engine::Core::CommanderComponent>();
    CommanderControlController controller;
    Render::GL::Camera camera;
    controller.input().forward = keeps_going;
    controller.request_dodge();
    float speed = 0.0F;
    auto step = [&] {
      float const before = transform->position.z;
      EXPECT_TRUE(controller.update(world, entity->get_id(), 1, camera, k_dt));
      speed = (transform->position.z - before) / k_dt;
    };
    do {
      step();
    } while (data->dodge_active);

    float const landing_speed = speed;
    float slowest = speed;
    for (int tick = 0; tick < k_landing_ticks; ++tick) {
      float const before = speed;
      step();
      slowest = std::min(slowest, speed);
      EXPECT_LT(std::abs(speed - before), 0.8F)
          << "tick " << tick << " after the landing jolts him";
    }
    ASSERT_GT(landing_speed, 1.0F);
    if (keeps_going) {
      EXPECT_GT(slowest, landing_speed * 0.8F)
          << "a leap that lands in a walk never stops in between";
    } else {
      EXPECT_FLOAT_EQ(speed, 0.0F);
      EXPECT_GE(slowest, 0.0F) << "coming to rest never carries him back";
    }
  }
}

TEST_F(CommanderMotorTest, BackwardRollKeepsTakeoffFacingWhileTheCameraTurns) {
  Engine::Core::World world;
  auto* entity = create_commander(world, 0.0F, 0.0F);
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  auto* data = entity->get_component<Engine::Core::CommanderComponent>();
  CommanderControlController controller;
  Render::GL::Camera camera;
  ASSERT_TRUE(controller.update(world, entity->get_id(), 1, camera, 1.0F / 60.0F));
  controller.request_dodge(QVector3D(0.0F, 0.0F, -1.0F));
  for (int tick = 0; tick < 29; ++tick) {
    controller.set_view_yaw(static_cast<float>(tick) * 4.0F);
    ASSERT_TRUE(controller.update(world, entity->get_id(), 1, camera, 1.0F / 60.0F));
    ASSERT_TRUE(data->dodge_active);
    EXPECT_NEAR(transform->rotation.y, 0.0F, 0.01F)
        << "body yaw must not twist the rendered somersault";
  }
  EXPECT_LT(transform->position.z, -2.2F);
}

TEST_F(CommanderMotorTest, ARunningStartLeapsFurtherAndCostsMoreBreath) {
  struct Leap {
    float distance{0.0F};
    float spent{0.0F};
    float seconds{0.0F};
  };
  auto leap = [&](bool running, float stamina_left) {
    Engine::Core::World world;
    auto* entity = create_commander(world, 0.0F, 0.0F);
    auto* stamina = entity->add_component<Engine::Core::StaminaComponent>();
    auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    const auto* data = entity->get_component<Engine::Core::CommanderComponent>();
    CommanderControlController controller;
    Render::GL::Camera camera;
    constexpr float k_dt = 1.0F / 60.0F;
    controller.key_down(Qt::Key_W);
    if (running) {
      controller.key_down(Qt::Key_Shift);
    }
    for (int tick = 0; tick < 45; ++tick) {
      EXPECT_TRUE(controller.update(world, entity->get_id(), 1, camera, k_dt));
    }
    Leap result;
    float const from = transform->position.z;
    stamina->stamina = stamina_left;
    float const before = stamina->stamina;
    controller.request_dodge();
    for (int tick = 0; tick < 120; ++tick) {
      EXPECT_TRUE(controller.update(world, entity->get_id(), 1, camera, k_dt));
      if (tick == 0) {
        result.spent = before - stamina->stamina;
      }
      if (!data->dodge_active) {
        break;
      }
      result.seconds += k_dt;
      result.distance = std::abs(transform->position.z - from);
    }
    return result;
  };

  const Leap walking = leap(false, 100.0F);
  const Leap running = leap(true, 100.0F);
  const Leap winded = leap(true, 20.0F);

  EXPECT_NEAR(walking.distance, 2.5F, 0.05F);
  EXPECT_GT(running.distance, walking.distance * 1.4F)
      << "a run-up has to carry the leap further";
  EXPECT_GT(running.seconds, walking.seconds) << "the longer leap is longer in the air";
  EXPECT_GT(running.spent, walking.spent + 5.0F)
      << "the extra ground has to be paid for in stamina";
  EXPECT_NEAR(winded.distance, walking.distance, 0.6F)
      << "without breath for the long leap he still gets the short one";
}

} // namespace TestSupport::Commander
