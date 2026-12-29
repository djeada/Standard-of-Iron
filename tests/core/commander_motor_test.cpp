#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <utility>
#include <vector>

#include "app/commander/commander_control_controller.h"
#include "game/commander/commander_locomotion.h"
#include "game/commander/commander_motor.h"
#include "game/core/component_commander.h"
#include "game/core/death_sequence.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/camera_obstruction.h"
#include "game/systems/ford_system.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/terrain_alignment_system.h"
#include "game/systems/render_effects_frame.h"
#include "game/systems/rigid_bodies.h"
#include "scene/camera.h"

namespace {

struct MotorRun {
  QVector3D final_position;
  float settled_speed{0.0F};
  float peak_speed{0.0F};
  int zero_speed_pulses{0};
  int longest_zero_run{0};
};

class CommanderMotorTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NavGrid::initialize(96, 96);
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
  }

  static auto create_commander(Engine::Core::World& world,
                               float x,
                               float z) -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    if (entity == nullptr) {
      return nullptr;
    }
    entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    entity->add_component<Engine::Core::MovementComponent>();
    auto* commander = entity->add_component<Engine::Core::CommanderComponent>();
    if (unit == nullptr || commander == nullptr) {
      return nullptr;
    }
    unit->health = 100;
    unit->max_health = 100;
    unit->owner_id = 1;
    unit->speed = 3.0F;
    unit->spawn_type = Game::Units::SpawnType::Swordsman;
    commander->fpv_controlled = true;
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

TEST_F(CommanderMotorTest, DiagonalTravelMatchesStraightTravel) {
  const auto straight = drive(1.0F / 60.0F, 3.0F, 1, 0);
  const auto diagonal = drive(1.0F / 60.0F, 3.0F, 1, 1);

  ASSERT_GT(straight.settled_speed, 0.5F);
  float const error = std::abs(diagonal.settled_speed - straight.settled_speed) /
                      straight.settled_speed;
  EXPECT_LE(error, 0.01F) << "diagonal settled at " << diagonal.settled_speed
                          << " m/s against " << straight.settled_speed
                          << " m/s straight ahead";
}

TEST_F(CommanderMotorTest, AnIdleCommanderStepsOutOfANewBuildingPart) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto& at = *commander->get_component<Engine::Core::TransformComponent>();
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  buildings.register_footprint({0.0F, 0.0F, 0.18F, 0.42F, 1, 900U});
  buildings.register_footprint({0.5F, 0.0F, 0.1F, 4.0F, 1, 901U});
  Game::Commander::CommanderMotor motor;
  motor.bind_world(&world);
  for (int tick = 0; tick < 60; ++tick) {
    QVector3D const from(at.position.x, 0.0F, at.position.z);
    auto const step = motor.advance(
        *commander, at, {.from = from, .to = from, .dt = 1.0F / 60.0F});
    EXPECT_LE((step.position - from).length(), 0.021F);
    EXPECT_LT(at.position.x, 0.22F);
  }
  EXPECT_TRUE(motor.is_walkable_at(*commander, at.position.x, at.position.z));
}

TEST_F(CommanderMotorTest, ARigidUnitBodyBlocksTheCommanderAndLiftsTheCamera) {
  using namespace Engine::Core;
  World world;
  auto* commander = create_commander(world, 0.0F, -3.0F);
  ASSERT_NE(commander, nullptr);
  auto& body = *commander->get_component<TransformComponent>();
  auto* wagon = world.create_entity();
  wagon->add_component<TransformComponent>();
  wagon->add_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::SupplyWagon;
  world.spatial_index().rebuild(world);

  Game::Commander::CommanderMotor motor;
  motor.bind_world(&world);
  const QVector3D start(0.0F, 0.0F, -3.0F);
  const QVector3D end(0.0F, 0.0F, 3.0F);
  const auto approach = motor.advance(*commander, body, {.from = start, .to = end});
  EXPECT_TRUE(approach.blocked || approach.slid);
  EXPECT_TRUE(approach.position != end);

  const auto eye_height = QVector3D(0.0F, 1.3F, 0.0F);
  EXPECT_LT(Game::Systems::first_rigid_body_intersection_fraction(
                &world, start + eye_height, end + eye_height, 0.28F),
            0.5F);
  const float lens =
      eye_height.y() +
      Game::Systems::camera_look_over_rise(
          {.world = &world, .radius = 0.28F}, start + eye_height, end + eye_height);
  EXPECT_GT(lens, 1.72F) << "a lens with the wagon in its way must look over it";
  EXPECT_LT(lens, 1.72F + 0.6F);

  body.position = {};
  const auto pushed = motor.advance(*commander, body, {});
  EXPECT_TRUE(pushed.moved);
  EXPECT_GT(std::abs(pushed.position.x()), 0.82F);

  const QVector3D along_side(1.3F, 0.0F, -0.8F);
  const QVector3D diagonal(0.4F, 0.0F, 0.3F);
  const auto slide =
      Game::Systems::slide_along_rigid_bodies(&world, along_side, diagonal, 0.23F);
  EXPECT_GT(slide.x(), 1.05F);
  EXPECT_GT(slide.z(), 0.25F);
  EXPECT_EQ(Game::Systems::first_rigid_body_intersection_fraction(
                &world, slide, slide, 0.23F),
            1.0F);
}

TEST_F(CommanderMotorTest, WalkingStraightAtARigidBodySlipsRoundItsNearerEnd) {
  using namespace Engine::Core;
  World world;
  auto* wagon = world.create_entity();
  wagon->add_component<TransformComponent>();
  wagon->add_component<UnitComponent>()->spawn_type =
      Game::Units::SpawnType::SupplyWagon;
  world.spatial_index().rebuild(world);

  // Square on to the wagon's side, a little towards its front: a head-on step
  // has no motion along the face, so the body must pick the nearer end.
  const QVector3D from(2.0F, 0.0F, 1.5F);
  const QVector3D into(0.0F, 0.0F, 1.5F);
  const auto slide = Game::Systems::slide_along_rigid_bodies(&world, from, into, 0.23F);
  EXPECT_GT(slide.z(), from.z() + 0.1F) << "stopped dead against the wagon";
  EXPECT_GT(slide.x(), 0.82F + 0.23F - 0.05F) << "slid into the wagon";
}

TEST_F(CommanderMotorTest, ASiegeEngineIsSolidToHimButNotToMenInRanks) {
  using namespace Engine::Core;
  for (auto const type : {Game::Units::SpawnType::Catapult,
                          Game::Units::SpawnType::Ballista,
                          Game::Units::SpawnType::Ram,
                          Game::Units::SpawnType::SiegeTower}) {
    World world;
    auto* engine = world.create_entity();
    engine->add_component<TransformComponent>()->scale = {1.2F, 1.2F, 1.2F};
    auto* unit = engine->add_component<UnitComponent>();
    unit->spawn_type = type;
    unit->health = 400;
    world.spatial_index().rebuild(world);

    const QVector3D from(0.0F, 0.0F, 4.0F);
    const QVector3D through(0.0F, 0.0F, -4.0F);
    EXPECT_LT(Game::Systems::first_rigid_body_intersection_fraction(
                  &world, from, through, 0.23F),
              0.45F);
    EXPECT_EQ(Game::Systems::first_rigid_body_intersection_fraction(
                  &world, from, through, 0.23F, engine->get_id()),
              1.0F)
        << "an arrow meant for it still reaches it";
    const auto out = Game::Systems::depenetrate_rigid_bodies(
        &world, QVector3D(0.1F, 0.0F, 0.0F), 0.23F);
    EXPECT_GT(std::hypot(out.x(), out.z()), 0.8F) << "standing inside the machine";
    EXPECT_TRUE(Game::Systems::standing_grounds(world).empty());

    unit->health = 0;
    world.spatial_index().rebuild(world);
    EXPECT_EQ(Game::Systems::first_rigid_body_intersection_fraction(
                  &world, from, through, 0.23F),
              1.0F);
  }
}

TEST_F(CommanderMotorTest, AFallingElephantShovesHimClearOfItsCarcass) {
  using namespace Engine::Core;
  World world;
  auto* beast = world.create_entity();
  auto* at = beast->add_component<TransformComponent>();
  at->scale = {2.0F, 2.0F, 2.0F};
  auto* unit = beast->add_component<UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Elephant;
  unit->health = 400;
  world.spatial_index().rebuild(world);

  QVector3D man(0.5F, 0.0F, 1.0F);
  const QVector3D eye(0.0F, 1.3F, 0.0F);
  const QVector3D behind(0.5F, 0.0F, -5.0F);
  const auto lens_rise = [&] {
    return Game::Systems::camera_look_over_rise(
        {.world = &world, .radius = 0.28F}, man + eye, behind + eye);
  };
  EXPECT_FLOAT_EQ(lens_rise(), 0.0F);

  unit->health = 0;
  auto* death = beast->add_component<DeathAnimationComponent>();
  death->profile = DeathSequenceProfile::Elephant;
  death->state_duration = 1.5F;
  world.spatial_index().rebuild(world);
  float longest_step = 0.0F;
  constexpr float dt = 1.0F / 60.0F;
  while (death->state == DeathSequenceState::Dying) {
    static_cast<void>(advance_death_sequence(*death, dt));
    const auto next = Game::Systems::slide_along_rigid_bodies(&world, man, man, 0.23F);
    longest_step = std::max(longest_step, (next - man).length());
    man = next;
  }
  EXPECT_LT(longest_step, 0.12F) << "shoved, not thrown";
  EXPECT_GT(man.z(), 1.7F) << "still under the carcass";

  EXPECT_GT(eye.y() + lens_rise(), 1.85F) << "the lens must look over it";
  EXPECT_TRUE(Game::Systems::standing_grounds(world).empty())
      << "men in ranks pass it as they pass a stone";

  begin_death_sinking(*death);
  EXPECT_FLOAT_EQ(lens_rise(), 0.0F);
}

TEST_F(CommanderMotorTest, SettledSpeedMatchesTheConfiguredSpeed) {
  const auto run = drive(1.0F / 60.0F, 3.0F, 1, 0);

  constexpr float k_configured = 3.0F * 1.25F;
  float const error = std::abs(run.settled_speed - k_configured) / k_configured;
  EXPECT_LE(error, 0.02F) << "settled at " << run.settled_speed << " m/s against a "
                          << k_configured << " m/s contract";
}

TEST_F(CommanderMotorTest, TheSamePathIsWalkedAtEverySimulationRate) {
  const auto reference = drive(1.0F / 60.0F, 3.0F, 1, 0);

  for (float const hz : {30.0F, 120.0F}) {
    const auto run = drive(1.0F / hz, 3.0F, 1, 0);
    EXPECT_LE((run.final_position - reference.final_position).length(), 0.03F)
        << hz << " Hz ended at " << run.final_position.z() << " against "
        << reference.final_position.z() << " at 60 Hz";
  }
}

TEST_F(CommanderMotorTest, AWallDoesNotResetTheWholeMotor) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  for (int offset = -8; offset <= 8; ++offset) {
    auto const blocked =
        Game::Systems::NavGrid::world_to_grid(static_cast<float>(offset), 3.0F);
    pathfinder->set_obstacle(blocked.x, blocked.y, true);
  }

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.input().forward = true;
  controller.input().right = true;

  bool at_the_wall = false;
  int frames_at_the_wall = 0;
  int frames_moving_along_it = 0;
  float travelled_x = 0.0F;
  for (int frame = 0; frame < 240 && std::abs(transform->position.x) < 7.0F; ++frame) {
    float const before_x = transform->position.x;
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    ASSERT_LT(transform->position.z, 3.0F) << "he walked through the wall";
    auto const& motor = controller.presentation_trace().motor;
    at_the_wall = at_the_wall || motor.blocked || motor.slid;
    if (at_the_wall) {
      float const along = std::abs(transform->position.x - before_x);
      ++frames_at_the_wall;
      frames_moving_along_it += static_cast<int>(along > 1.5F * k_dt);
      travelled_x += along;
    }
  }

  EXPECT_GT(frames_at_the_wall, 30) << "he never met the wall";
  EXPECT_GE(frames_moving_along_it, frames_at_the_wall - 2)
      << "with forward blocked and strafe free the commander must keep sliding "
         "along the wall, not stop dead";
  EXPECT_GT(travelled_x, 1.0F) << "the commander covered only " << travelled_x
                               << " m sideways while pressed against the wall";
}

TEST_F(CommanderMotorTest, WalkingStraightIntoABoulderGlancesAroundIt) {
  lay_out({{.type = Game::Map::WorldProp::Type::Boulder,
            .x = 0.0F,
            .z = 3.0F,
            .scale = 1.1F}});
  EXPECT_GT(walk_forward_from(0.0F, 0.0F, 3.0F).z(), 6.0F)
      << "walking straight at a boulder stopped the commander dead";
}

TEST_F(CommanderMotorTest, TwoTreesWithAGapBetweenThemLetHimThrough) {
  auto const pine = [](float x) {
    return Game::Map::WorldProp{
        .type = Game::Map::WorldProp::Type::PineTree, .x = x, .z = 3.0F, .scale = 1.0F};
  };
  lay_out({pine(-0.7F), pine(0.7F)});
  for (float const lane : {0.0F, 0.2F}) {
    QVector3D const end = walk_forward_from(lane, 0.0F, 3.0F);
    EXPECT_GT(end.z(), 6.5F) << "he caught between two trees " << lane
                             << " m off the middle of the gap";
    EXPECT_LT(std::abs(end.x()), 0.5F) << "he went round them instead";
  }
}

TEST_F(CommanderMotorTest, ASmallStoneIsWalkedOver) {
  lay_out({{.type = Game::Map::WorldProp::Type::Boulder,
            .x = 0.0F,
            .z = 3.0F,
            .scale = 0.4F}});
  QVector3D const end = walk_forward_from(0.0F, 0.0F, 3.0F);
  EXPECT_GT(end.z(), 7.5F) << "a stone below his knee slowed him down";
  EXPECT_NEAR(end.x(), 0.0F, 1.0e-3F);
}

TEST_F(CommanderMotorTest, AStackOfBouldersIsWalkedRoundAtHisOwnPace) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.1F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto const& at =
      commander->get_component<Engine::Core::TransformComponent>()->position;
  QVector3D const stack(0.0F, 0.0F, 3.0F);
  world.render_effects_frame().rockfall_caches.push_back(
      {.position = stack,
       .downhill = QVector3D(0.0F, 0.0F, 1.0F),
       .boulder_radius = 0.6F,
       .boulders_left = 5});
  EXPECT_TRUE(Game::Systems::standing_grounds(world).empty())
      << "a stack on a hill is not a wagon for every troop to look out for";
  EXPECT_EQ(Game::Systems::solid_bodies_near(&world, stack, stack, 1.0F).size(), 1U);

  CommanderControlController controller;
  Render::GL::Camera camera;
  controller.input().forward = true;
  for (int frame = 0; frame < 300; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
    EXPECT_FALSE(std::abs(at.x - stack.x()) < 1.5F && std::abs(at.z - stack.z()) < 0.6F)
        << "he walked through the stones";
  }
  EXPECT_GT(at.z, 5.0F) << "he stood pushing at the stack";
}

// A town laid out on a curve turns nearly every house. Collided with as the
// box around it, a house at 45 degrees grows four invisible corners that stand
// a metre and a half out into the street.
TEST_F(CommanderMotorTest, ATurnedHouseIsOnlyAsWideAsItsWalls) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);

  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  registry.register_building(900, "home", 0.0F, 8.0F, 1, 45.0F);
  auto const* house = registry.find_building(900);
  ASSERT_NE(house, nullptr);
  ASSERT_GT(house->body_width, house->body_half_x * 2.0F + 1.0F)
      << "the bounds of a turned house must be wider than the house";

  float const corner = (house->body_width * 0.5F) - 0.5F;
  EXPECT_TRUE(Game::Commander::CommanderMotor::is_walkable_at(
      *commander, corner, 8.0F + corner))
      << "the empty corner of the box around a turned house is still solid";
  EXPECT_TRUE(Game::Commander::CommanderMotor::is_walkable_at(
      *commander, -corner, 8.0F - corner));

  float const inside = house->body_half_x * 0.7F * 0.70710678F;
  EXPECT_FALSE(Game::Commander::CommanderMotor::is_walkable_at(
      *commander, inside, 8.0F + inside))
      << "the house itself no longer stops him";
  EXPECT_FALSE(Game::Commander::CommanderMotor::is_walkable_at(*commander, 0.0F, 8.0F));
}

TEST_F(CommanderMotorTest, AWallAtAnAngleIsWalkedAlongNotBouncedOff) {
  Engine::Core::World world;
  auto* commander = create_commander(world, -1.2F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  auto& registry = Game::Systems::BuildingCollisionRegistry::instance();
  registry.register_building(901, "home", 0.0F, 8.0F, 1, 45.0F);
  auto const* house = registry.find_building(901);
  ASSERT_NE(house, nullptr);
  auto const body = Game::Systems::walls_of(*house);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;
  controller.input().forward = true;

  int sliding_frames = 0;
  int axis_snapped_frames = 0;
  int stalled_frames = 0;
  for (int frame = 0; frame < 420; ++frame) {
    QVector3D const before(transform->position.x, 0.0F, transform->position.z);
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 1.0F / 60.0F));
    float const step_x = transform->position.x - before.x();
    float const step_z = transform->position.z - before.z();
    ASSERT_LE(body.overlap_depth(transform->position.x,
                                 transform->position.z,
                                 Game::Systems::LedGround::k_body_radius),
              0.0F)
        << "frame " << frame << " put him inside the house";
    auto const& motor = controller.presentation_trace().motor;
    if (!motor.slid) {
      stalled_frames += motor.blocked ? 1 : 0;
      continue;
    }
    ++sliding_frames;
    float const along = std::max(std::abs(step_x), std::abs(step_z));
    float const across = std::min(std::abs(step_x), std::abs(step_z));
    if (along > 1.0e-4F && across < along * 0.5F) {
      ++axis_snapped_frames;
    }
  }

  EXPECT_GT(sliding_frames, 20) << "he never met the wall";
  EXPECT_EQ(stalled_frames, 0) << "a wall at 45 degrees stopped him dead";
  EXPECT_LT(axis_snapped_frames, sliding_frames / 4)
      << "he was shoved north or east " << axis_snapped_frames << " times in "
      << sliding_frames << " frames of sliding along a wall that runs diagonally";
  EXPECT_GT(transform->position.z, 10.0F)
      << "holding forward along the wall must carry him past the house; he ended at ("
      << transform->position.x << ", " << transform->position.z << ")";
}

TEST_F(CommanderMotorTest, NoDisplacementTunnelsThroughAThinWall) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  for (int offset = -12; offset <= 12; ++offset) {
    auto const blocked =
        Game::Systems::NavGrid::world_to_grid(static_cast<float>(offset), 2.0F);
    pathfinder->set_obstacle(blocked.x, blocked.y, true);
  }

  CommanderControlController controller;
  Render::GL::Camera camera;

  controller.input().forward = true;
  controller.request_dodge();

  constexpr float k_long_frame = 0.25F;
  for (int frame = 0; frame < 8; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_long_frame));
    EXPECT_LT(transform->position.z, 2.0F)
        << "a long frame carried the commander through the wall at z = 2 to "
        << transform->position.z;
  }
}

TEST_F(CommanderMotorTest, ADodgeDoesNotTunnelThroughAThinWall) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  for (int offset = -12; offset <= 12; ++offset) {
    auto const blocked =
        Game::Systems::NavGrid::world_to_grid(static_cast<float>(offset), 2.0F);
    pathfinder->set_obstacle(blocked.x, blocked.y, true);
  }

  CommanderControlController controller;
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.input().forward = true;
  for (int frame = 0; frame < 30; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }

  controller.request_dodge();
  for (int frame = 0; frame < 60; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    ASSERT_LT(transform->position.z, 2.0F)
        << "the dodge roll crossed the wall at z = 2 to " << transform->position.z;
  }

  transform->position.z = 1.2F;
  controller.request_dodge();
  for (int frame = 0; frame < 6; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, 0.25F));
    ASSERT_LT(transform->position.z, 2.0F)
        << "a dodge inside one long frame crossed the wall at z = 2 to "
        << transform->position.z;
  }
}

TEST_F(CommanderMotorTest, LookingAroundWhileIdleDoesNotSpinTheBody) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  CommanderControlController controller;
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.set_view_yaw(0.0F);
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  float const resting_yaw = transform->rotation.y;

  for (int frame = 0; frame < 10; ++frame) {
    controller.mouse_move(10.0, 0.0);
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  EXPECT_NEAR(transform->rotation.y, resting_yaw, 0.01F)
      << "a glance of " << controller.view_yaw()
      << " degrees moved the body; the commander should stand still and look";

  for (int frame = 0; frame < 20; ++frame) {
    controller.mouse_move(20.0, 0.0);
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }

  EXPECT_GT(std::abs(controller.view_yaw() - resting_yaw), 80.0F);
  EXPECT_NEAR(transform->rotation.y, resting_yaw, 0.01F)
      << "free camera orbit must not rotate the idle body, even after a wide sweep";

  for (int frame = 0; frame < 60; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  EXPECT_NEAR(transform->rotation.y, resting_yaw, 0.01F)
      << "idle facing must remain planted after the camera stops";
}

TEST_F(CommanderMotorTest, AnAttackFacesTheViewImmediately) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  CommanderControlController controller;
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.set_view_yaw(0.0F);
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));

  controller.set_view_yaw(85.0F);
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  ASSERT_NEAR(transform->rotation.y, 0.0F, 0.01F)
      << "the idle body keeps its facing until the attack begins";

  controller.primary_action_down();
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  EXPECT_NEAR(transform->rotation.y, 85.0F, 0.01F)
      << "a swing has to land where the player is looking, not where the body "
         "happened to be resting";
}

TEST_F(CommanderMotorTest, TurningAwayFromAWallStartsAtTheAccelerationLimit) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  for (int offset = -12; offset <= 12; ++offset) {
    auto const blocked =
        Game::Systems::NavGrid::world_to_grid(static_cast<float>(offset), 3.0F);
    pathfinder->set_obstacle(blocked.x, blocked.y, true);
  }

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.input().forward = true;
  int contact_frames = 0;
  for (int frame = 0; frame < 240 && contact_frames < 3; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    if (controller.presentation_trace().motor.blocked) {
      ++contact_frames;
    }
  }
  ASSERT_EQ(contact_frames, 3) << "the commander never reached the wall";
  float const pinned_z = transform->position.z;

  controller.input().forward = false;
  controller.input().right = true;
  float const before_x = transform->position.x;
  ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  float const first_step = std::abs(transform->position.x - before_x) / k_dt;

  ASSERT_NEAR(transform->position.z, pinned_z, 0.05F)
      << "the commander should still be against the wall when he turns away";

  Engine::Core::World open_world;
  auto* open_commander = create_commander(open_world, 0.0F, -20.0F);
  ASSERT_NE(open_commander, nullptr);
  auto* open_transform =
      open_commander->get_component<Engine::Core::TransformComponent>();
  CommanderControlController open_controller;
  Render::GL::Camera open_camera;
  open_controller.input().right = true;
  float const open_before = open_transform->position.x;
  ASSERT_TRUE(open_controller.update(
      open_world, open_commander->get_id(), 1, open_camera, k_dt));
  float const standing_start =
      std::abs(open_transform->position.x - open_before) / k_dt;

  EXPECT_NEAR(first_step, standing_start, 0.02F)
      << "turning away from a wall must start at the same acceleration limit as "
         "a standing start: "
      << first_step << " m/s against " << standing_start << " m/s";
  EXPECT_NEAR(standing_start, k_commander_ground_acceleration_mps2 / 60.0F, 0.02F)
      << "a standing start must spend exactly one tick of the documented "
         "acceleration budget";
}

TEST_F(CommanderMotorTest, AReversalPassesThroughZeroAtTheAccelerationLimit) {
  Engine::Core::World world;
  auto* commander = create_commander(world, 0.0F, -20.0F);
  ASSERT_NE(commander, nullptr);
  auto* transform = commander->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(transform, nullptr);

  CommanderControlController controller;
  controller.set_presentation_trace_enabled(true);
  Render::GL::Camera camera;
  constexpr float k_dt = 1.0F / 60.0F;

  controller.input().forward = true;
  controller.input().run = true;
  for (int frame = 0; frame < 150; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
  }
  float const sprint_speed = controller.presentation_trace().motor.actual_velocity.z();
  ASSERT_GT(sprint_speed, 3.0F) << "the commander has to be sprinting first";

  controller.input().forward = false;
  controller.input().backward = true;

  float previous = sprint_speed;
  float worst_step = 0.0F;
  float most_negative = 0.0F;
  bool crossed_zero_continuously = false;
  for (int frame = 0; frame < 90; ++frame) {
    ASSERT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
    float const now = controller.presentation_trace().motor.actual_velocity.z();
    worst_step = std::max(worst_step, std::abs(now - previous));
    if (previous > 0.0F && now <= 0.0F && std::abs(now - previous) < 1.0F) {
      crossed_zero_continuously = true;
    }
    most_negative = std::min(most_negative, now);
    previous = now;
  }

  EXPECT_TRUE(crossed_zero_continuously)
      << "the reversal has to pass through zero rather than jump across it";
  EXPECT_LT(most_negative, -1.0F) << "the commander must end up backpedalling";

  float const budget = (k_commander_ground_deceleration_mps2 * k_dt) + 0.05F;
  EXPECT_LT(worst_step, budget) << "largest single-tick velocity change " << worst_step
                                << " m/s against a budget of " << budget << " m/s";
}

TEST_F(CommanderMotorTest, TheAccelerationLimitDoesNotDependOnTheTickRate) {
  auto run = [](float tick_seconds, int ticks) {
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, -20.0F);
    EXPECT_NE(commander, nullptr);
    CommanderControlController controller;
    controller.set_presentation_trace_enabled(true);
    Render::GL::Camera camera;
    controller.input().forward = true;
    for (int frame = 0; frame < ticks; ++frame) {
      EXPECT_TRUE(
          controller.update(world, commander->get_id(), 1, camera, tick_seconds));
    }
    return controller.presentation_trace().motor.actual_velocity.length();
  };

  float const at_60 = run(1.0F / 60.0F, 6);
  float const at_120 = run(1.0F / 120.0F, 12);
  float const at_30 = run(1.0F / 30.0F, 3);

  EXPECT_NEAR(at_60, at_120, 0.05F)
      << "the same tenth of a second must build the same speed at 60 and 120 Hz";
  EXPECT_NEAR(at_60, at_30, 0.05F)
      << "the same tenth of a second must build the same speed at 60 and 30 Hz";
}

TEST_F(CommanderMotorTest, CrowdSeparationIsBoundedAndRepeatable) {
  auto run_once = [](std::vector<QVector3D>* path) {
    Engine::Core::World world;
    auto* commander = create_commander(world, 0.0F, 0.0F);
    EXPECT_NE(commander, nullptr);
    if (commander == nullptr) {
      return;
    }
    auto* transform = commander->get_component<Engine::Core::TransformComponent>();

    for (int index = 0; index < 8; ++index) {
      auto* crowd = world.create_entity();
      if (crowd == nullptr) {
        continue;
      }
      float const angle = static_cast<float>(index) * 0.785F;
      crowd->add_component<Engine::Core::TransformComponent>(
          std::cos(angle) * 0.35F, 0.0F, std::sin(angle) * 0.35F);
      auto* unit = crowd->add_component<Engine::Core::UnitComponent>();
      if (unit != nullptr) {
        unit->health = 100;
        unit->max_health = 100;
        unit->owner_id = 1;
        unit->speed = 3.0F;
        unit->spawn_type = Game::Units::SpawnType::Swordsman;
      }
    }

    CommanderControlController controller;
    Render::GL::Camera camera;
    constexpr float k_dt = 1.0F / 60.0F;
    for (int frame = 0; frame < 60; ++frame) {
      EXPECT_TRUE(controller.update(world, commander->get_id(), 1, camera, k_dt));
      path->emplace_back(
          transform->position.x, transform->position.y, transform->position.z);
    }
  };

  std::vector<QVector3D> first;
  std::vector<QVector3D> second;
  run_once(&first);
  run_once(&second);

  ASSERT_EQ(first.size(), second.size());
  ASSERT_FALSE(first.empty());
  for (std::size_t index = 0; index < first.size(); ++index) {
    EXPECT_EQ(first[index], second[index])
        << "separation frame " << index
        << " differs between two identical runs; the solve is not deterministic";
  }

  constexpr float k_dt = 1.0F / 60.0F;
  constexpr float k_max_push_per_second = 2.4F;
  float largest = 0.0F;
  for (std::size_t index = 1; index < first.size(); ++index) {
    largest = std::max(largest, (first[index] - first[index - 1]).length());
  }
  EXPECT_LE(largest, (k_max_push_per_second * k_dt) + 1.0e-4F)
      << "a crowd shoved the commander " << largest << " m in one tick against a "
      << (k_max_push_per_second * k_dt) << " m budget";
}

auto locomotion_handles(Engine::Core::Entity& entity)
    -> Game::Commander::CommanderHandles {
  return {entity,
          *entity.get_component<Engine::Core::TransformComponent>(),
          *entity.get_component<Engine::Core::UnitComponent>(),
          entity.get_component<Engine::Core::CommanderComponent>(),
          entity.get_component<Engine::Core::MovementComponent>()};
}

TEST_F(CommanderMotorTest, LockingOnPreservesLeftAndRightAtEveryHeading) {
  Engine::Core::TransformComponent transform;
  for (float yaw : {0.0F, 45.0F, 90.0F, 180.0F, 270.0F, 359.0F}) {
    auto const front = Game::Commander::CommanderLocomotion::move_basis(
                           yaw, 1, 0, transform, std::nullopt)
                           .forward;
    for (int forward : {-1, 0, 1}) {
      for (int right : {-1, 0, 1}) {
        auto const free = Game::Commander::CommanderLocomotion::move_basis(
            yaw, forward, right, transform, std::nullopt);
        auto const locked = Game::Commander::CommanderLocomotion::move_basis(
            yaw, forward, right, transform, front * 4.0F);
        EXPECT_LT((free.move - locked.move).length(), 1.0e-5F)
            << "yaw=" << yaw << " forward=" << forward << " right=" << right;
      }
    }
  }
}

TEST_F(CommanderMotorTest, CrossingALockedBodyKeepsThePlayersAxes) {
  Engine::Core::TransformComponent transform;
  for (float lateral : {-0.25F, 0.0F, 0.25F}) {
    auto const basis = Game::Commander::CommanderLocomotion::move_basis(
        0.0F, 0, 1, transform, QVector3D(lateral, 0.0F, -0.01F));
    EXPECT_FLOAT_EQ(basis.move.x(), -1.0F);
    EXPECT_FLOAT_EQ(basis.forward.z(), 1.0F);
  }
}

TEST_F(CommanderMotorTest, JumpRequiresItsFullStaminaCostAndConsumesOnlyOnce) {
  Engine::Core::World world;
  auto* entity = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(entity, nullptr);
  auto body = locomotion_handles(*entity);
  auto* stamina = entity->add_component<Engine::Core::StaminaComponent>();
  constexpr float cost = Engine::Core::CombatStateComponent::k_stamina_cost_jump;
  for (float available : {0.0F, cost - 0.01F, cost, cost + 1.0F}) {
    Game::Commander::CommanderLocomotion locomotion;
    stamina->stamina = available;
    stamina->regen_delay_remaining = 0.0F;
    auto const result = locomotion.advance_jump(body, {.jump_pressed = true});
    bool const accepted = available >= cost;
    EXPECT_EQ(result.active, accepted);
    EXPECT_EQ(result.edge,
              accepted ? Game::Commander::EdgeOutcome::Consumed
                       : Game::Commander::EdgeOutcome::Exhausted);
    EXPECT_FLOAT_EQ(stamina->stamina, accepted ? available - cost : available);
    if (!accepted) {
      EXPECT_FLOAT_EQ(stamina->regen_delay_remaining, 0.0F);
      EXPECT_FALSE(body.commander_data->jump_active);
    } else {
      auto const again = locomotion.advance_jump(body, {.jump_pressed = true});
      EXPECT_EQ(again.edge, Game::Commander::EdgeOutcome::Refused);
      EXPECT_FLOAT_EQ(stamina->stamina, available - cost);
    }
    body.commander_data->jump_active = false;
  }
}

TEST_F(CommanderMotorTest, ExhaustedDodgeCannotGrantInvulnerabilityOrCancelAnAction) {
  Engine::Core::World world;
  auto* entity = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(entity, nullptr);
  auto body = locomotion_handles(*entity);
  auto* stamina = entity->add_component<Engine::Core::StaminaComponent>();
  auto* health = entity->add_component<Engine::Core::RpgHealthComponent>();
  auto* action = entity->add_component<Engine::Core::RpgCommanderActionComponent>();
  constexpr float cost = Engine::Core::CombatStateComponent::k_stamina_cost_dodge;
  for (float available : {0.0F, cost - 0.01F, cost, cost + 1.0F}) {
    Game::Commander::CommanderLocomotion locomotion;
    stamina->stamina = available;
    stamina->regen_delay_remaining = 0.0F;
    health->dodge_grace_remaining = 0.0F;
    action->action_running = true;
    auto const edge = locomotion.try_start_dodge(body, {.pressed = true}, nullptr);
    bool const accepted = available >= cost;
    EXPECT_EQ(edge,
              accepted ? Game::Commander::EdgeOutcome::Consumed
                       : Game::Commander::EdgeOutcome::Exhausted);
    EXPECT_FLOAT_EQ(stamina->stamina, accepted ? available - cost : available);
    if (!accepted) {
      EXPECT_EQ(locomotion.dodge_state(), DodgeState::None);
      EXPECT_FLOAT_EQ(health->dodge_grace_remaining, 0.0F);
      EXPECT_FLOAT_EQ(stamina->regen_delay_remaining, 0.0F);
      EXPECT_TRUE(action->action_running);
    } else {
      EXPECT_GT(health->dodge_grace_remaining, 0.0F);
      EXPECT_EQ(locomotion.try_start_dodge(body, {.pressed = true}, nullptr),
                Game::Commander::EdgeOutcome::Refused);
      EXPECT_FLOAT_EQ(stamina->stamina, available - cost);
    }
  }
}

TEST_F(CommanderMotorTest, AStaggeredBodyCannotRollOrJumpOutOfTheHit) {
  Engine::Core::World world;
  auto* entity = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(entity, nullptr);
  auto body = locomotion_handles(*entity);
  auto* stamina = entity->add_component<Engine::Core::StaminaComponent>();
  auto* health = entity->add_component<Engine::Core::RpgHealthComponent>();
  float const before = stamina->stamina;

  Game::Commander::CommanderLocomotion locomotion;
  EXPECT_EQ(
      locomotion.try_start_dodge(body, {.pressed = true, .staggered = true}, nullptr),
      Game::Commander::EdgeOutcome::Refused);
  EXPECT_EQ(locomotion.dodge_state(), DodgeState::None);
  EXPECT_FLOAT_EQ(health->dodge_grace_remaining, 0.0F)
      << "a stagger must not be escaped into invulnerability";

  auto const jump =
      locomotion.advance_jump(body, {.jump_pressed = true, .staggered = true});
  EXPECT_EQ(jump.edge, Game::Commander::EdgeOutcome::Refused);
  EXPECT_FALSE(jump.active);
  EXPECT_FLOAT_EQ(stamina->stamina, before) << "a refused action costs nothing";
}

namespace {

// Ticks his feet over ground at `ground` with something to stand on at
// `support`, and returns the height of his feet after each tick.
auto settle_for(Game::Commander::CommanderHandles& body,
                float feet,
                float ground,
                float support,
                int ticks,
                float travelled = 0.0F) -> std::vector<float> {
  std::vector<float> heights;
  for (int tick = 0; tick < ticks; ++tick) {
    Game::Commander::CommanderLocomotion::settle_feet(body,
                                                      {.feet_before = feet,
                                                       .ground = ground,
                                                       .support = support,
                                                       .travelled = travelled,
                                                       .dt = 1.0F / 60.0F});
    feet = ground + body.commander_data->jump_height_offset;
    heights.push_back(feet);
  }
  return heights;
}

} // namespace

TEST_F(CommanderMotorTest, AJumpRisesAndLandsWhereTheGroundIs) {
  Engine::Core::World world;
  auto* entity = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(entity, nullptr);
  auto body = locomotion_handles(*entity);
  entity->add_component<Engine::Core::StaminaComponent>();
  Game::Commander::CommanderLocomotion locomotion;
  ASSERT_TRUE(locomotion.advance_jump(body, {.jump_pressed = true}).active);

  auto const heights = settle_for(body, 0.0F, 0.0F, 0.0F, 90);
  float const peak = *std::max_element(heights.begin(), heights.end());
  EXPECT_NEAR(peak, k_commander_jump_height, 0.02F);
  auto const landed = std::find_if(
      heights.begin(), heights.end(), [](float height) { return height <= 0.0F; });
  ASSERT_NE(landed, heights.end());
  EXPECT_NEAR(static_cast<float>(landed - heights.begin()) / 60.0F,
              k_commander_jump_seconds,
              0.04F);
  EXPECT_FALSE(body.commander_data->jump_active);
  EXPECT_FLOAT_EQ(body.commander_data->air_clearance, 0.0F);
  EXPECT_GT(body.commander_data->landing_left, 0.0F) << "his knees take the landing";
}

TEST_F(CommanderMotorTest, LandingOnRaisedGroundStopsAtTheSurfaceOnTheFirstTick) {
  Engine::Core::World world;
  auto* entity = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(entity, nullptr);
  auto body = locomotion_handles(*entity);
  body.commander_data->jump_active = true;
  body.commander_data->airborne_velocity = -2.0F;
  auto const heights = settle_for(body, 1.61F, 1.2F, 1.6F, 2);
  EXPECT_FALSE(body.commander_data->jump_active);
  EXPECT_FLOAT_EQ(heights.front(), 1.6F);
  EXPECT_FLOAT_EQ(heights.back(), heights.front());
}

TEST_F(CommanderMotorTest, AJumpFromALedgeFallsToTheGroundBelowAndDoesNotSnap) {
  Engine::Core::World world;
  auto* entity = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(entity, nullptr);
  auto body = locomotion_handles(*entity);
  auto const heights = settle_for(body, 3.0F, 0.0F, 0.0F, 180, 0.04F);
  EXPECT_GT(heights[5], 2.8F) << "walking off the ledge snapped him to the ground";
  constexpr float k_ledge = 3.0F;
  float const landing_speed = std::sqrt(2.0F * k_commander_fall_gravity_mps2 * k_ledge);
  float previous = k_ledge;
  for (float const height : heights) {
    EXPECT_LE(height, previous + 1.0e-4F);
    EXPECT_LT(previous - height, landing_speed / 60.0F)
        << "he fell faster than gravity takes him";
    previous = height;
  }
  EXPECT_FLOAT_EQ(previous, 0.0F);
  EXPECT_FALSE(body.commander_data->jump_active);
}

TEST_F(CommanderMotorTest, AStoneUnderfootLiftsHimAndDoesNotThrowHim) {
  Engine::Core::World world;
  auto* entity = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(entity, nullptr);
  auto body = locomotion_handles(*entity);
  auto const up = settle_for(body, 0.0F, 0.0F, 0.3F, 30, 0.05F);
  EXPECT_LT(up.front(), 0.15F) << "he was put on top of the stone in one tick";
  EXPECT_NEAR(up.back(), 0.3F, 1.0e-3F);
  EXPECT_FALSE(body.commander_data->jump_active);
  auto const down = settle_for(body, up.back(), 0.0F, 0.2F, 30, 0.05F);
  EXPECT_FALSE(body.commander_data->jump_active)
      << "coming down the far side of a stone is walking, not falling";
  EXPECT_NEAR(down.back(), 0.2F, 1.0e-3F);
}

TEST_F(CommanderMotorTest, DodgePublishesAcceptedVelocityWhenItHitsAWall) {
  Engine::Core::World world;
  auto* entity = create_commander(world, 0.0F, 0.0F);
  ASSERT_NE(entity, nullptr);
  auto body = locomotion_handles(*entity);
  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  for (int offset = -12; offset <= 12; ++offset) {
    auto const cell =
        Game::Systems::NavGrid::world_to_grid(static_cast<float>(offset), 1.0F);
    pathfinder->set_obstacle(cell.x, cell.y, true);
  }
  Game::Commander::CommanderLocomotion locomotion;
  Game::Commander::CommanderMotor motor;
  motor.bind_world(&world);
  ASSERT_EQ(locomotion.try_start_dodge(body, {.pressed = true}, nullptr),
            Game::Commander::EdgeOutcome::Consumed);
  bool hit_wall = false;
  constexpr float dt = 1.0F / 60.0F;
  for (int tick = 0; tick < 20; ++tick) {
    QVector3D const before(body.transform.position.x, 0.0F, body.transform.position.z);
    auto const report = locomotion.advance_motion(body, motor, {.dt = dt});
    QVector3D const after(body.transform.position.x, 0.0F, body.transform.position.z);
    auto const accepted = (after - before) / dt;
    if (report.dodge_pose_active) {
      EXPECT_NEAR(report.actual_speed, accepted.length(), 1.0e-4F);
      EXPECT_NEAR(locomotion.planar_speed(), accepted.length(), 1.0e-4F);
      EXPECT_NEAR(body.movement->get_vx(), accepted.x(), 1.0e-4F);
      EXPECT_NEAR(body.movement->get_vz(), accepted.z(), 1.0e-4F);
      hit_wall |= report.blocked;
    }
  }
  EXPECT_TRUE(hit_wall);
}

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

} // namespace
