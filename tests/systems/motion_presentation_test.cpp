#include <gtest/gtest.h>
#include <memory>

#include "animation/clip_manifest.h"
#include "core/component_core.h"
#include "core/system.h"
#include "core/world.h"
#include "game/core/commander_climb.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_presentation.h"
#include "game/systems/movement/route_follow_system.h"
#include "game/units/spawn_type.h"
#include "tests/support/movement_test_access.h"

namespace {

constexpr float k_step = 1.0F / 30.0F;

class ScriptedGlide : public Engine::Core::System {
public:
  float speed{0.0F};

  void update(Engine::Core::World* world, float delta_time) override {
    if (world == nullptr || speed == 0.0F) {
      return;
    }
    for (auto [id, transform] : world->view<Engine::Core::TransformComponent>()) {
      (void)id;
      transform.position.x += speed * delta_time;
    }
  }
};

auto add_walker(Engine::Core::World& world) -> Engine::Core::Entity* {
  auto* walker = world.create_entity();
  auto* transform = walker->add_component<Engine::Core::TransformComponent>();
  transform->position = {0.0F, 0.0F, 0.0F};
  auto* unit = walker->add_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Civilian;
  unit->owner_id = 1;
  unit->health = 35;
  unit->max_health = 35;
  unit->speed = 2.3F;
  walker->add_component<Engine::Core::MovementComponent>();
  return walker;
}

auto motion_state(Engine::Core::Entity& entity)
    -> Engine::Core::MotionPresentationState {
  return entity.get_component<Engine::Core::MotionPresentationComponent>()->state;
}

TEST(MotionPresentationTest, AUnitThatCannotAdvanceStopsPresentingAWalk) {
  Engine::Core::World world;
  auto* walker = add_walker(world);
  auto* movement = walker->get_component<Engine::Core::MovementComponent>();
  movement->engage_manual_move(40.0F, 0.0F);
  movement->set_manual_velocity(1.7F, 0.0F);

  world.update(k_step);
  EXPECT_EQ(motion_state(*walker), Engine::Core::MotionPresentationState::Idle);

  for (int tick = 0; tick < 30; ++tick) {
    movement->set_manual_velocity(1.7F, 0.0F);
    world.update(k_step);
  }

  EXPECT_EQ(motion_state(*walker), Engine::Core::MotionPresentationState::Idle);
}

TEST(MotionPresentationTest, AUnitThatKeepsMovingKeepsWalking) {
  Engine::Core::World world;
  auto glide = std::make_unique<ScriptedGlide>();
  auto* glide_ref = glide.get();
  world.add_system(std::move(glide));
  auto* walker = add_walker(world);
  auto* movement = walker->get_component<Engine::Core::MovementComponent>();
  movement->engage_manual_move(40.0F, 0.0F);
  glide_ref->speed = 1.7F;

  for (int tick = 0; tick < 30; ++tick) {
    movement->set_manual_velocity(1.7F, 0.0F);
    world.update(k_step);
  }

  EXPECT_EQ(motion_state(*walker),
            Engine::Core::MotionPresentationState::ForcedDisplacement);
}

TEST(MotionPresentationTest, AcceptedMotorFactsOwnPresentedVelocityAndDisplacement) {
  Engine::Core::World world;
  auto glide = std::make_unique<ScriptedGlide>();
  auto* glide_ref = glide.get();
  world.add_system(std::move(glide));
  auto* walker = add_walker(world);
  auto* facts = walker->add_component<Engine::Core::MovementFactsComponent>();
  glide_ref->speed = 1.7F;
  facts->motor.valid = true;
  facts->motor.accepted_dx = glide_ref->speed * k_step;
  facts->motor.accepted_vx = glide_ref->speed;

  world.update(k_step);

  auto const* motion =
      walker->get_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(motion, nullptr);
  EXPECT_EQ(motion->state, Engine::Core::MotionPresentationState::Walk);
  EXPECT_FLOAT_EQ(motion->displacement_x, facts->motor.accepted_dx);
  EXPECT_FLOAT_EQ(motion->velocity_x, facts->motor.accepted_vx);
  EXPECT_FLOAT_EQ(motion->speed, facts->motor.accepted_vx);
  EXPECT_EQ(facts->direction_source,
            Engine::Core::MovementDirectionSource::AcceptedVelocity);
}

TEST(MotionPresentationTest, RevertedStepsStopTheRunUntilTheBodyAdvancesAgain) {
  Engine::Core::World world;
  auto glide = std::make_unique<ScriptedGlide>();
  auto* glide_ref = glide.get();
  world.add_system(std::move(glide));
  auto* walker = add_walker(world);
  auto* movement = walker->get_component<Engine::Core::MovementComponent>();
  movement->engage_manual_move(40.0F, 0.0F);
  auto* facts = walker->add_component<Engine::Core::MovementFactsComponent>();
  auto* stamina = walker->add_component<Engine::Core::StaminaComponent>();
  stamina->is_running = true;
  facts->motor.valid = true;
  facts->motor.accepted_dx = 3.0F * k_step;
  facts->motor.accepted_vx = 3.0F;
  glide_ref->speed = 3.0F;
  world.update(k_step);
  auto const* motion =
      walker->get_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_TRUE(motion->is_run_state());

  // A later correction cancelled the motor's translation.
  glide_ref->speed = 0.0F;
  facts->progress.state = Engine::Core::MovementOrderState::LocallyBlocked;
  world.update(k_step);
  EXPECT_EQ(motion->state, Engine::Core::MotionPresentationState::Yielding);
  EXPECT_TRUE(motion->has_movement_target);
  EXPECT_FALSE(motion->has_velocity);
  EXPECT_FLOAT_EQ(motion->speed, 0.0F);

  // A recovery snap moves the root without an accepted stride.
  glide_ref->speed = 120.0F;
  facts->motor.accepted_dx = 0.0F;
  facts->progress.state = Engine::Core::MovementOrderState::Recovering;
  world.update(k_step);
  EXPECT_EQ(motion->state, Engine::Core::MotionPresentationState::Recovering);
  EXPECT_FALSE(motion->has_locomotion());
  EXPECT_FLOAT_EQ(motion->velocity_x, 0.0F);

  glide_ref->speed = 3.0F;
  facts->motor.accepted_dx = 3.0F * k_step;
  facts->progress.state = Engine::Core::MovementOrderState::Following;
  world.update(k_step);
  EXPECT_TRUE(motion->is_run_state());
}

TEST(MotionPresentationTest, BuilderBypassNeedsAnAcceptedStep) {
  Engine::Core::World world;
  auto* walker = add_walker(world);
  auto* builder = walker->add_component<Engine::Core::BuilderProductionComponent>();
  builder->bypass_movement_active = true;
  builder->bypass_target_x = 5.0F;
  world.update(k_step);
  auto const* motion =
      walker->get_component<Engine::Core::MotionPresentationComponent>();
  EXPECT_TRUE(motion->has_movement_target);
  EXPECT_FALSE(motion->has_locomotion());
  EXPECT_EQ(motion->source, Engine::Core::MotionPresentationSource::BuilderBypass);
}

TEST(MotionPresentationTest, CommanderGaitUsesItsOwnMotorInsteadOfRequestedInput) {
  Engine::Core::World world;
  auto* walker = add_walker(world);
  auto* commander = walker->add_component<Engine::Core::CommanderComponent>();
  commander->fpv_controlled = true;
  commander->fpv_motion_requested = true;
  world.update(k_step);
  auto const* motion =
      walker->get_component<Engine::Core::MotionPresentationComponent>();
  EXPECT_FALSE(motion->has_locomotion());

  commander->fpv_motion_vx = 1.5F;
  world.update(k_step);
  EXPECT_EQ(motion->source, Engine::Core::MotionPresentationSource::DirectControl);
  EXPECT_TRUE(motion->is_walk_state());
  EXPECT_FLOAT_EQ(motion->velocity_x, commander->fpv_motion_vx);
}

TEST(MotionPresentationTest, AClimbIsSeenInTheMoveItIsInAndNeverWalking) {
  using namespace Engine::Core;
  using Animation::TraversalMove;
  World world;
  auto* walker = add_walker(world);
  walker->get_component<TransformComponent>()->scale = {0.62F, 0.62F, 0.62F};
  auto* commander = walker->add_component<CommanderComponent>();
  commander->fpv_controlled = true;
  commander->jump_active = true;
  // Whatever his legs were doing before he took hold of it.
  commander->fpv_motion_vz = 3.6F;
  auto* climb = walker->add_component<CommanderClimbComponent>();
  climb->from = {0.0F, 0.0F, 0.0F};
  climb->arrival = {0.0F, 0.0F, 3.6F};
  climb->lip = {0.0F, 4.0F, 0.6F};
  climb->to = {0.0F, 4.0F, 0.9F};

  std::vector<TraversalMove> moves;
  for (; climb_moment(*climb, 0.62F).seconds_left > 0.0F; climb->elapsed += k_step) {
    auto const now = climb_moment(*climb, 0.62F);
    world.update(k_step);
    auto const* pose = walker->get_component<CreaturePresentationComponent>();
    ASSERT_NE(pose, nullptr);
    EXPECT_EQ(pose->traversal, now.move);
    EXPECT_FLOAT_EQ(pose->traversal_phase, now.phase);
    EXPECT_FALSE(pose->is_constructing);
    EXPECT_TRUE(pose->weapons_slung);
    if (moves.empty() || moves.back() != now.move) {
      moves.push_back(now.move);
    }
  }
  EXPECT_EQ(moves,
            (std::vector{
                TraversalMove::WallRun, TraversalMove::Climb, TraversalMove::Mantle}));
}

TEST(MotionPresentationTest, AVaultKeepsHisWeaponsInHand) {
  using namespace Engine::Core;
  World world;
  auto* walker = add_walker(world);
  walker->get_component<TransformComponent>()->scale = {0.62F, 0.62F, 0.62F};
  auto* commander = walker->add_component<CommanderComponent>();
  commander->fpv_controlled = true;
  commander->jump_active = true;
  auto* climb = walker->add_component<CommanderClimbComponent>();
  climb->lip = {0.0F, 0.6F, 0.6F};
  climb->to = {0.0F, 0.0F, 1.5F};
  ASSERT_TRUE(climb->is_vault());
  climb->elapsed = 0.2F;
  world.update(k_step);
  auto const* pose = walker->get_component<CreaturePresentationComponent>();
  ASSERT_NE(pose, nullptr);
  EXPECT_EQ(pose->traversal, Animation::TraversalMove::Vault);
  EXPECT_FALSE(pose->weapons_slung);
}

TEST(MotionPresentationTest, HisWeaponsStayOnHisBackUntilHeNeedsThem) {
  using namespace Engine::Core;
  World world;
  auto* walker = add_walker(world);
  auto* commander = walker->add_component<CommanderComponent>();
  commander->fpv_controlled = true;
  auto* breath = walker->add_component<StaminaComponent>();
  auto const slung = [&] {
    world.update(k_step);
    return walker->get_component<CreaturePresentationComponent>()->weapons_slung;
  };
  auto const climbs = [&] {
    auto* climb = walker->add_component<CommanderClimbComponent>();
    climb->lip = {0.0F, 4.0F, 0.6F};
    climb->to = {0.0F, 4.0F, 0.9F};
    EXPECT_TRUE(slung());
    world.remove<CommanderClimbComponent>(walker->get_id());
  };
  EXPECT_FALSE(slung());
  climbs();
  breath->is_running = true;
  EXPECT_TRUE(slung()) << "he would draw for a step between two walls";
  walker->add_component<CommanderGuardComponent>()->active = true;
  EXPECT_FALSE(slung()) << "a shield on his back stops nothing";
  walker->get_component<CommanderGuardComponent>()->active = false;
  EXPECT_FALSE(slung()) << "it is in his hand now";
  climbs();
  breath->is_running = false;
  EXPECT_FALSE(slung()) << "he has slowed down";
}

TEST(MotionPresentationTest, AFlightReadsAsHopLeapFallAndLanding) {
  using namespace Engine::Core;
  using Animation::TraversalMove;
  World world;
  auto* walker = add_walker(world);
  auto* commander = walker->add_component<CommanderComponent>();
  commander->fpv_controlled = true;
  commander->jump_active = true;
  commander->airborne_velocity = 2.0F;
  auto const shown = [&] {
    world.update(k_step);
    return walker->get_component<CreaturePresentationComponent>()->traversal;
  };
  EXPECT_EQ(shown(), TraversalMove::Hop);
  commander->fpv_motion_vz = 3.4F;
  EXPECT_EQ(shown(), TraversalMove::Leap);
  commander->airborne_velocity = -6.0F;
  commander->air_clearance = 1.0F;
  EXPECT_EQ(shown(), TraversalMove::Fall);
  commander->jump_active = false;
  commander->landing_left = 0.2F;
  EXPECT_EQ(shown(), TraversalMove::Land);
  commander->tumbling = true;
  EXPECT_EQ(shown(), TraversalMove::Tumble);
  commander->tumbling = false;
  commander->landing_left = 0.0F;
  EXPECT_EQ(shown(), TraversalMove::None);
}

TEST(MotionPresentationTest, NonTranslatingOrderStatesRemainDistinct) {
  Engine::Core::World world;
  auto* walker = add_walker(world);
  auto* facts = walker->add_component<Engine::Core::MovementFactsComponent>();
  facts->motor.valid = true;
  facts->desired.valid = true;
  facts->desired.tangent_x = 1.0F;
  facts->desired.tangent_z = 0.0F;

  facts->progress.state = Engine::Core::MovementOrderState::Turning;
  world.update(k_step);
  auto const* motion =
      walker->get_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(motion, nullptr);
  EXPECT_EQ(motion->state, Engine::Core::MotionPresentationState::Turning);
  EXPECT_FLOAT_EQ(motion->direction_x, 1.0F);
  EXPECT_EQ(facts->direction_source,
            Engine::Core::MovementDirectionSource::RouteTangent);

  facts->progress.state = Engine::Core::MovementOrderState::Yielding;
  world.update(k_step);
  EXPECT_EQ(motion->state, Engine::Core::MotionPresentationState::Yielding);
  EXPECT_FALSE(motion->has_locomotion());

  facts->progress.state = Engine::Core::MovementOrderState::Recovering;
  world.update(k_step);
  EXPECT_EQ(motion->state, Engine::Core::MotionPresentationState::Recovering);
  EXPECT_FALSE(motion->has_locomotion());
}

TEST(MotionPresentationTest, AStalledUnitWalksAgainOnceItIsFreed) {
  Engine::Core::World world;
  auto glide = std::make_unique<ScriptedGlide>();
  auto* glide_ref = glide.get();
  world.add_system(std::move(glide));
  auto* walker = add_walker(world);
  auto* movement = walker->get_component<Engine::Core::MovementComponent>();
  movement->engage_manual_move(40.0F, 0.0F);

  for (int tick = 0; tick < 30; ++tick) {
    movement->set_manual_velocity(1.7F, 0.0F);
    world.update(k_step);
  }
  ASSERT_EQ(motion_state(*walker), Engine::Core::MotionPresentationState::Idle);

  glide_ref->speed = 1.7F;
  for (int tick = 0; tick < 4; ++tick) {
    movement->set_manual_velocity(1.7F, 0.0F);
    world.update(k_step);
  }

  EXPECT_EQ(motion_state(*walker),
            Engine::Core::MotionPresentationState::ForcedDisplacement);
}

TEST(MotionPresentationTest, OneStillTickUnderOrdersIsNotAStop) {
  Engine::Core::World world;
  auto glide = std::make_unique<ScriptedGlide>();
  auto* glide_ref = glide.get();
  world.add_system(std::move(glide));
  auto* walker = add_walker(world);
  walker->get_component<Engine::Core::MovementComponent>()->engage_manual_move(40.0F,
                                                                               0.0F);
  auto* facts = walker->add_component<Engine::Core::MovementFactsComponent>();
  facts->motor.valid = true;
  auto const step = [&](float speed) {
    glide_ref->speed = speed;
    facts->motor.accepted_dx = speed * k_step;
    world.update(k_step);
    return motion_state(*walker);
  };
  ASSERT_EQ(step(1.7F), Engine::Core::MotionPresentationState::Walk);
  EXPECT_EQ(step(0.0F), Engine::Core::MotionPresentationState::Walk)
      << "turning back on himself reads as a halt";
  EXPECT_EQ(step(-1.7F), Engine::Core::MotionPresentationState::Walk);
  EXPECT_EQ(step(0.0F), Engine::Core::MotionPresentationState::Walk);
  EXPECT_EQ(step(0.0F), Engine::Core::MotionPresentationState::Idle)
      << "a man who has really stopped must not walk on the spot";
}

TEST(MotionPresentationTest, AZeroLengthTickKeepsTheGaitItFound) {
  Engine::Core::World world;
  auto glide = std::make_unique<ScriptedGlide>();
  auto* glide_ref = glide.get();
  world.add_system(std::move(glide));
  auto* runner = add_walker(world);
  auto* facts = runner->add_component<Engine::Core::MovementFactsComponent>();
  auto* stamina = runner->add_component<Engine::Core::StaminaComponent>();
  stamina->run_requested = true;
  stamina->is_running = true;
  glide_ref->speed = 4.6F;
  facts->motor.valid = true;
  facts->motor.accepted_dx = glide_ref->speed * k_step;
  facts->motor.accepted_vx = glide_ref->speed;

  world.update(k_step);
  ASSERT_EQ(motion_state(*runner), Engine::Core::MotionPresentationState::Run);

  facts->motor.accepted_dx = 0.0F;
  facts->motor.accepted_vx = 0.0F;
  world.update(0.0F);
  EXPECT_EQ(motion_state(*runner), Engine::Core::MotionPresentationState::Run);
  auto const* motion =
      runner->get_component<Engine::Core::MotionPresentationComponent>();
  EXPECT_FALSE(motion->state_changed);
}

TEST(MotionPresentationTest, RunningOutpacesTheDeclaredWalkingPace) {
  Engine::Core::World world;
  auto* runner = add_walker(world);
  auto* unit = runner->get_component<Engine::Core::UnitComponent>();
  auto* movement = runner->get_component<Engine::Core::MovementComponent>();
  auto* stamina = runner->add_component<Engine::Core::StaminaComponent>();

  MovementTestAccess::set_declared_group_pace(*movement, unit->speed);
  float const walking =
      Game::Systems::formation_navigation_speed(*runner, *unit, stamina);
  stamina->is_running = true;
  float const running =
      Game::Systems::formation_navigation_speed(*runner, *unit, stamina);

  EXPECT_FLOAT_EQ(walking, unit->speed);
  EXPECT_FLOAT_EQ(running,
                  unit->speed * Engine::Core::StaminaComponent::k_run_speed_multiplier);

  MovementTestAccess::set_declared_group_pace(*movement, 1.5F);
  EXPECT_FLOAT_EQ(Game::Systems::formation_navigation_speed(*runner, *unit, stamina),
                  1.5F * Engine::Core::StaminaComponent::k_run_speed_multiplier);
}

} // namespace
