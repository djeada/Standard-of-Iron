#include <algorithm>
#include <cmath>
#include <limits>

#include "core/system.h"
#include "game/formation/army_formation_service.h"
#include "game/map/map_definition.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/movement/local_avoidance_system.h"
#include "game/systems/movement/route_follow_system.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/units/troop_config.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/entity/registry.h"
#include "tests/support/movement_test_access.h"
#include "tests/systems/command_service/fixture.h"

namespace TestSupport::Movement {

namespace {

class DirectTransformDisplacementSystem : public Engine::Core::System {
public:
  explicit DirectTransformDisplacementSystem(Engine::Core::EntityID entity_id)
      : m_entity_id(entity_id) {}

  void update(Engine::Core::World* world, float) override {
    auto* entity = (world != nullptr) ? world->get_entity(m_entity_id) : nullptr;
    auto* transform = (entity != nullptr)
                          ? entity->get_component<Engine::Core::TransformComponent>()
                          : nullptr;
    if (transform != nullptr) {
      transform->position.x += 0.5F;
    }
  }

private:
  Engine::Core::EntityID m_entity_id;
};

} // namespace

TEST_F(CommandServiceTest, UnitRadiusEnclosesTheRenderedFormation) {
  Engine::Core::World world;
  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  auto const layout = Game::Systems::FormationCombat::resolve_layout(*unit);
  float expected_radius = std::max(layout.body_radius, 0.5F);
  for (auto const& slot : layout.live_slots) {
    expected_radius = std::max(
        expected_radius, std::hypot(slot.local_x, slot.local_z) + layout.body_radius);
  }

  float const resolved =
      Game::Systems::CommandService::get_unit_radius(world, unit->get_id());
  EXPECT_FLOAT_EQ(resolved, expected_radius);
  EXPECT_GT(resolved,
            Game::Units::TroopConfig::instance().get_selection_ring_size(
                Game::Units::SpawnType::Archer) *
                0.5F);
}

TEST_F(CommandServiceTest, MotionSnapshotCapturesDirectTransformDisplacement) {
  Engine::Core::World world;
  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  world.add_system(std::make_unique<DirectTransformDisplacementSystem>(unit->get_id()));
  world.update(0.1F);

  auto* motion = unit->get_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(motion, nullptr);
  EXPECT_TRUE(motion->snapshot_valid);
  EXPECT_TRUE(motion->has_locomotion());
  EXPECT_EQ(motion->source, Engine::Core::MotionPresentationSource::ForcedDisplacement);
  EXPECT_GT(motion->speed, 0.0F);
}

TEST_F(CommandServiceTest, InfantryMovementPublishesWalkAnimationStateImmediately) {
  Engine::Core::World world;
  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(unit, nullptr);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  MovementTestAccess::walk_to(*unit, 5.0F, 0.0F);

  world.add_system(std::make_unique<Game::Systems::MovementPipeline>());
  world.update(0.1F);

  auto* motion = unit->get_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(motion, nullptr);
  EXPECT_TRUE(motion->has_locomotion());
  EXPECT_TRUE(motion->is_walk_state());

  Render::GL::DrawContext ctx{};
  ctx.entity = unit;
  ctx.world = &world;
  ctx.animation_time = 0.1F;
  auto const anim = Render::GL::sample_anim_state(ctx);

  EXPECT_TRUE(Render::Creature::is_moving_animation(anim.movement_state));
  EXPECT_FALSE(Render::Creature::is_running_animation(anim.movement_state));
}

TEST_F(CommandServiceTest, ContinuousAttackChaseRetargetPreservesVelocity) {
  Engine::Core::World world;
  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(unit, nullptr);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  MovementTestAccess::walk_to(*unit, 4.0F, 0.0F);
  movement->set_manual_velocity(1.25F, -0.5F);

  Game::Systems::CommandService::MoveOptions options;
  options.kind = Game::Systems::MoveOrderKind::AttackChase;
  Game::Systems::CommandService::move_unit(
      world, unit->get_id(), QVector3D(5.0F, 0.0F, 1.0F), options);

  EXPECT_TRUE(movement->get_has_target());
  EXPECT_FLOAT_EQ(movement->get_vx(), 1.25F);
  EXPECT_FLOAT_EQ(movement->get_vz(), -0.5F);
}

TEST_F(CommandServiceTest, PlannerMoveRecallsAChasingUnitWhileScriptedMoveDoesNot) {
  Engine::Core::World world;
  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(unit, nullptr);

  auto* attack_target = unit->add_component<Engine::Core::AttackTargetComponent>();
  attack_target->target_id = 42U;
  attack_target->should_chase = true;

  Game::Systems::CommandService::MoveOptions scripted;
  scripted.kind = Game::Systems::MoveOrderKind::ScriptedMove;
  Game::Systems::CommandService::move_unit(
      world, unit->get_id(), QVector3D(5.0F, 0.0F, 1.0F), scripted);
  EXPECT_NE(unit->get_component<Engine::Core::AttackTargetComponent>(), nullptr);

  Game::Systems::CommandService::MoveOptions planner;
  planner.kind = Game::Systems::MoveOrderKind::PlannerMove;
  Game::Systems::CommandService::move_unit(
      world, unit->get_id(), QVector3D(-5.0F, 0.0F, 1.0F), planner);
  EXPECT_EQ(unit->get_component<Engine::Core::AttackTargetComponent>(), nullptr);
}

TEST_F(CommandServiceTest, ArrivalStopsNavigationWalkAnimationImmediately) {
  Engine::Core::World world;
  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(unit, nullptr);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  MovementTestAccess::walk_to(*unit, 0.25F, 0.0F);
  MovementTestAccess::set_vx(*movement, 1.0F);

  auto* motion = unit->add_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(motion, nullptr);
  motion->set_state(Engine::Core::MotionPresentationState::Walk);
  motion->source = Engine::Core::MotionPresentationSource::Navigation;
  motion->has_navigation_intent = true;
  motion->has_movement_target = true;
  motion->speed = 1.0F;

  world.add_system(std::make_unique<Game::Systems::MovementPipeline>());
  world.update(0.1F);

  EXPECT_FALSE(movement->get_has_target());
  EXPECT_FALSE(motion->has_locomotion());
  EXPECT_TRUE(motion->is_idle_state());
  EXPECT_EQ(motion->source, Engine::Core::MotionPresentationSource::None);

  Render::GL::DrawContext ctx{};
  ctx.entity = unit;
  ctx.world = &world;
  ctx.animation_time = 0.1F;
  auto const anim = Render::GL::sample_anim_state(ctx);

  EXPECT_FALSE(Render::Creature::is_moving_animation(anim.movement_state));
}

TEST_F(CommandServiceTest, StationaryNavigationIntentDoesNotFakeLocomotion) {
  Engine::Core::World world;
  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  auto* target = create_unit(world, 0.75F, 0.0F, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(target, nullptr);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  auto* attack = unit->add_component<Engine::Core::AttackComponent>();
  auto* attack_target = unit->add_component<Engine::Core::AttackTargetComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(attack_target, nullptr);

  MovementTestAccess::walk_to(*unit, 5.0F, 0.0F);

  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->melee_range = 1.5F;
  attack_target->target_id = target->get_id();
  attack_target->should_chase = true;

  world.update(0.1F);

  auto* motion = unit->get_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(motion, nullptr);
  EXPECT_TRUE(motion->attack_target_in_range);
  EXPECT_FALSE(motion->has_locomotion());
  EXPECT_TRUE(motion->is_idle_state());
}

TEST_F(CommandServiceTest, ChasePublishesWalkOnTheFirstAcceptedStep) {
  Engine::Core::World world;
  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  auto* target = create_unit(world, 5.0F, 0.0F, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(target, nullptr);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  auto* attack = unit->add_component<Engine::Core::AttackComponent>();
  auto* attack_target = unit->add_component<Engine::Core::AttackTargetComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(attack_target, nullptr);

  MovementTestAccess::walk_to(*unit, 4.0F, 0.0F);
  movement->set_manual_velocity(0.0F, 0.0F);
  attack->current_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->range = 1.5F;
  attack->melee_range = 1.5F;
  attack_target->target_id = target->get_id();
  attack_target->should_chase = true;

  world.update(0.1F);

  auto const* motion = unit->get_component<Engine::Core::MotionPresentationComponent>();
  ASSERT_NE(motion, nullptr);
  EXPECT_TRUE(motion->has_chase_intent);
  EXPECT_TRUE(motion->has_movement_target);
  EXPECT_FALSE(motion->has_locomotion());

  Render::GL::DrawContext ctx{};
  ctx.entity = unit;
  ctx.world = &world;
  EXPECT_FALSE(Render::Creature::is_moving_animation(
      Render::GL::sample_anim_state(ctx).movement_state));

  world.add_system(std::make_unique<Game::Systems::MovementPipeline>());
  world.update(0.1F);
  ASSERT_GT(unit->get_component<Engine::Core::TransformComponent>()->position.x, 0.0F);
  EXPECT_TRUE(motion->is_walk_state());
}

TEST_F(CommandServiceTest, ASidewaysOrderSetsOffDownTheRouteAndTurnsIntoIt) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(entity, nullptr);
  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);

  transform->rotation.y = 0.0F;
  MovementTestAccess::walk_to(*entity, 10.0F, 0.0F);

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.1F);

  EXPECT_GT(transform->position.x, 0.0F) << "the block did not set off down its route";
  EXPECT_GT(transform->rotation.y, 0.0F) << "the block did not turn into its route";
  EXPECT_LT(transform->rotation.y, 90.0F)
      << "the turn is rate limited, not snapped onto the route";

  movement_system.update(&world, 0.1F);
  EXPECT_GT(transform->position.x, 0.0F);
  EXPECT_GT(std::hypot(movement->get_vx(), movement->get_vz()), 0.0F);
}

TEST_F(CommandServiceTest, AnOrderedUnitMarchesAtItsOwnPace) {

  Engine::Core::World world;
  auto* entity = create_unit(world, -12.0F, 0.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(entity, nullptr);
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  transform->rotation.y = 90.0F;
  Game::Systems::CommandService::move_unit(
      world, entity->get_id(), QVector3D(14.0F, 0.0F, 0.0F));

  Game::Systems::MovementPipeline movement_system;
  constexpr float k_step = 1.0F / 60.0F;
  float peak_speed = 0.0F;
  float desired_speed = 0.0F;
  for (int frame = 0; frame < 120; ++frame) {
    movement_system.update(&world, k_step);
    const auto* facts = entity->get_component<Engine::Core::MovementFactsComponent>();
    ASSERT_NE(facts, nullptr);
    if (facts->desired.valid) {
      desired_speed =
          std::max(desired_speed,
                   std::hypot(facts->desired.velocity_x, facts->desired.velocity_z));
    }
    peak_speed = std::max(
        peak_speed, std::hypot(facts->motor.accepted_vx, facts->motor.accepted_vz));
  }
  ASSERT_GT(desired_speed, 0.5F);
  EXPECT_GE(peak_speed, desired_speed * 0.95F)
      << "two seconds into a march across open ground the unit made " << peak_speed
      << " m/s of the " << desired_speed << " m/s its route asked for";
}

TEST_F(CommandServiceTest, FormationFacesItsRouteAroundAnObstacleInsteadOfTheGoal) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  entity->get_component<Engine::Core::UnitComponent>()
      ->render_individuals_per_unit_override = 8;
  ASSERT_TRUE(Game::Systems::FormationCombat::has_formation_slots(*entity));
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  MovementTestAccess::walk_to(*entity, 0.0F, -10.0F);

  auto* facts = entity->add_component<Engine::Core::MovementFactsComponent>();
  facts->desired.valid = true;
  facts->desired.velocity_x = 2.0F;
  facts->desired.velocity_z = 0.0F;
  Game::Systems::MovementSystem motor;
  motor.update(&world, 1.0F / 60.0F);
  EXPECT_GT(transform->rotation.y, 0.0F);
  EXPECT_LT(transform->rotation.y, 90.0F);
}

TEST_F(CommandServiceTest, MoveOptionsControlFormationModePersistence) {
  Engine::Core::World world;
  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  auto* formation = unit->add_component<Engine::Core::FormationModeComponent>();
  ASSERT_NE(formation, nullptr);
  formation->active = true;

  Game::Systems::CommandService::MoveOptions preserve_options;
  preserve_options.preserve_formation_mode = true;
  Game::Systems::CommandService::move_unit(
      world, unit->get_id(), QVector3D(4.0F, 0.0F, 4.0F), preserve_options);
  EXPECT_TRUE(formation->active);

  Game::Systems::CommandService::move_unit(
      world, unit->get_id(), QVector3D(6.0F, 0.0F, 6.0F));
  EXPECT_FALSE(formation->active);
}

} // namespace TestSupport::Movement
