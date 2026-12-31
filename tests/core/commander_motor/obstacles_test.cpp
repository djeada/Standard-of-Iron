#include "game/commander/commander_locomotion.h"
#include "game/commander/commander_motor.h"
#include "game/core/death_sequence.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/camera_obstruction.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/terrain_alignment_system.h"
#include "game/systems/render_effects_frame.h"
#include "game/systems/rigid_bodies.h"
#include "tests/core/commander_motor/fixture.h"

namespace TestSupport::Commander {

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
    auto const step =
        motor.advance(*commander, at, {.from = from, .to = from, .dt = 1.0F / 60.0F});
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

} // namespace TestSupport::Commander
