#include "game/commander/commander_locomotion.h"
#include "game/commander/commander_motor.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/navigation/led_ground.h"
#include "game/systems/navigation/terrain_alignment_system.h"
#include "game/systems/render_effects_frame.h"
#include "game/systems/rigid_bodies.h"
#include "tests/core/commander_motor/fixture.h"

namespace TestSupport::Commander {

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

} // namespace TestSupport::Commander
