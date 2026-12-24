#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <vector>

#include "core/component_gameplay.h"
#include "core/system.h"
#include "core/world.h"
#include "game/formation/army_formation_registry.h"
#include "game/formation/army_formation_service.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/movement/local_avoidance_system.h"
#include "game/systems/movement/movement_pipeline.h"
#include "game/systems/movement/route_follow_system.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/units/troop_config.h"
#include "render/creature/humanoid/animation/animation_inputs.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/entity/registry.h"
#include "tests/support/movement_test_access.h"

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

  static void wait_for_path_results(
      Engine::Core::World& world,
      const std::vector<Engine::Core::MovementComponent*>& movements) {
    (void)world;
    (void)movements;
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
  MovementTestAccess::set_has_target(*movement, true);
  MovementTestAccess::set_target_x(*movement, 5.0F);
  MovementTestAccess::set_target_y(*movement, 0.0F);
  MovementTestAccess::set_goal_x(*movement, 5.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);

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
  MovementTestAccess::set_has_target(*movement, true);
  MovementTestAccess::set_target_x(*movement, 4.0F);
  MovementTestAccess::set_target_y(*movement, 0.0F);
  MovementTestAccess::set_goal_x(*movement, 4.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);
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
  MovementTestAccess::set_has_target(*movement, true);
  MovementTestAccess::set_target_x(*movement, 0.25F);
  MovementTestAccess::set_target_y(*movement, 0.0F);
  MovementTestAccess::set_goal_x(*movement, 5.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);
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
  EXPECT_FALSE(movement->has_waypoints());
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

  MovementTestAccess::set_has_target(*movement, true);
  MovementTestAccess::set_target_x(*movement, 5.0F);
  MovementTestAccess::set_target_y(*movement, 0.0F);
  MovementTestAccess::set_goal_x(*movement, 5.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);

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

  MovementTestAccess::set_has_target(*movement, true);
  MovementTestAccess::set_target_x(*movement, 4.0F);
  MovementTestAccess::set_target_y(*movement, 0.0F);
  MovementTestAccess::set_goal_x(*movement, 4.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);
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
  MovementTestAccess::set_has_target(*movement, true);
  MovementTestAccess::set_target_x(*movement, 10.0F);
  MovementTestAccess::set_target_y(*movement, 0.0F);
  MovementTestAccess::set_goal_x(*movement, 10.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);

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
  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  MovementTestAccess::set_has_target(*movement, true);
  MovementTestAccess::set_target_x(*movement, 0.0F);
  MovementTestAccess::set_target_y(*movement, -10.0F);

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

TEST_F(CommandServiceTest, ShortMoveNearObstacleKeepsWalkableOrder) {
  Engine::Core::World world;
  auto* entity = create_unit(world, -4.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);
  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const obstacle =
      Game::Systems::NavGrid::world_to_grid(-1.0F, 1.0F);
  pathfinder->set_obstacle(obstacle.x, obstacle.y, true);

  Game::Systems::CommandService::move_unit(
      world, entity->get_id(), QVector3D(2.0F, 0.0F, 0.0F));

  EXPECT_TRUE(movement->get_has_target());
  auto const goal_grid = Game::Systems::NavGrid::world_to_grid(movement->get_goal_x(),
                                                               movement->get_goal_y());
  EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(goal_grid));

  run_movement_for(world, {entity}, 60);
  EXPECT_GT(transform->position.x, 1.0F);
}

TEST_F(CommandServiceTest, MoveToBlockedDestinationStoresWalkableGoal) {
  Engine::Core::World world;
  auto* entity = create_unit(world, -4.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);
  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  QVector3D const requested_target(2.0F, 0.0F, 0.0F);
  Game::Systems::Point const blocked_goal =
      Game::Systems::NavGrid::world_to_grid(requested_target.x(), requested_target.z());
  pathfinder->set_obstacle(blocked_goal.x, blocked_goal.y, true);

  Game::Systems::CommandService::move_unit(world, entity->get_id(), requested_target);

  auto const stored_goal = Game::Systems::NavGrid::world_to_grid(
      movement->get_goal_x(), movement->get_goal_y());
  EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(stored_goal));
  EXPECT_FALSE(stored_goal == blocked_goal);
  EXPECT_TRUE(movement->get_has_target());
}

TEST_F(CommandServiceTest, IdleMovementDoesNotResurrectStaleGoal) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  MovementTestAccess::set_goal_x(*movement, 12.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);

  world.add_system(std::make_unique<Game::Systems::MovementPipeline>());
  world.update(0.1F);

  EXPECT_FALSE(movement->get_has_target());
}

TEST_F(CommandServiceTest, InvalidTileRecoveryStartsMovingImmediatelyWithoutAnOrder) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  auto const blocked = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                             transform->position.z);
  pathfinder->set_obstacle(blocked.x, blocked.y, true);

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.1F);

  EXPECT_FALSE(movement->get_has_target());
  EXPECT_NEAR(std::hypot(transform->position.x, transform->position.z), 0.3F, 1.0e-5F);
  movement_system.update(&world, 0.1F);
  auto const recovered = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                               transform->position.z);
  EXPECT_TRUE(pathfinder->is_walkable(recovered.x, recovered.y));
  EXPECT_FALSE(recovered == blocked);
}

TEST_F(CommandServiceTest, InvalidTileRecoveryKeepsActiveOrder) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  MovementTestAccess::set_has_target(*movement, true);
  MovementTestAccess::set_target_x(*movement, 6.0F);
  MovementTestAccess::set_target_y(*movement, 0.0F);
  MovementTestAccess::set_goal_x(*movement, 6.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  auto const blocked = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                             transform->position.z);
  pathfinder->set_obstacle(blocked.x, blocked.y, true);

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.1F);

  EXPECT_TRUE(movement->get_has_target());
  auto const recovered_goal = Game::Systems::NavGrid::world_to_grid(
      movement->get_goal_x(), movement->get_goal_y());
  EXPECT_TRUE(pathfinder->is_walkable(recovered_goal.x, recovered_goal.y));
}

TEST_F(CommandServiceTest, RepeatedInvalidTileRecoveryKeepsOrder) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  MovementTestAccess::set_has_target(*movement, true);
  MovementTestAccess::set_target_x(*movement, 6.0F);
  MovementTestAccess::set_target_y(*movement, 0.0F);
  MovementTestAccess::set_goal_x(*movement, 6.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  auto const blocked = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                             transform->position.z);
  pathfinder->set_obstacle(blocked.x, blocked.y, true);

  Game::Systems::MovementPipeline movement_system;

  for (int i = 0; i < 10; ++i) {
    transform->position.x = 0.0F;
    transform->position.z = 0.0F;
    movement_system.update(&world, 0.1F);
  }

  EXPECT_TRUE(movement->get_has_target());
}

TEST_F(CommandServiceTest, NewMoveOrderAssignsFreshTarget) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);
  MovementTestAccess::set_goal_x(*movement, 1.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);

  Game::Systems::CommandService::move_unit(
      world, entity->get_id(), QVector3D(4.0F, 0.0F, 0.0F));

  EXPECT_TRUE(movement->get_has_target());
}

TEST_F(CommandServiceTest, ReverseMoveTravelsWhileItComesAbout) {
  Engine::Core::World world;
  auto* entity = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(entity, nullptr);
  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  transform->rotation.y = 0.0F;

  Game::Systems::CommandService::move_unit(
      world, entity->get_id(), QVector3D(0.0F, 0.0F, -6.0F));
  Game::Systems::MovementPipeline movement_system;
  for (int frame = 0; frame < 3; ++frame) {
    movement_system.update(&world, 0.10F);
  }
  EXPECT_LT(transform->position.z, -0.05F)
      << "the unit waited to come about before setting off";

  for (int frame = 3; frame < 20; ++frame) {
    movement_system.update(&world, 0.10F);
  }
  EXPECT_LT(transform->position.z, -5.0F) << "the unit never walked its reversal";
  EXPECT_GT(std::abs(transform->rotation.y), 90.0F)
      << "the unit never came about onto its route";
}

TEST_F(CommandServiceTest, BlockedSegmentKeepsDirectOrderForRecovery) {
  Engine::Core::World world;
  auto* entity = create_unit(world, -4.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const obstacle =
      Game::Systems::NavGrid::world_to_grid(0.0F, 0.0F);
  pathfinder->set_obstacle(obstacle.x, obstacle.y, true);

  MovementTestAccess::set_has_target(*movement, true);
  MovementTestAccess::set_target_x(*movement, 4.0F);
  MovementTestAccess::set_target_y(*movement, 0.0F);
  MovementTestAccess::set_goal_x(*movement, 4.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);
  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.1F);

  EXPECT_TRUE(movement->get_has_target());
  EXPECT_TRUE(movement->get_path().empty());
}

TEST_F(CommandServiceTest, BlockedSegmentMoveKeepsOrderAndRoutesAroundObstacle) {
  Engine::Core::World world;
  auto* entity = create_unit(world, -4.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(entity, nullptr);

  auto* movement = entity->get_component<Engine::Core::MovementComponent>();
  auto* transform = entity->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const obstacle =
      Game::Systems::NavGrid::world_to_grid(0.0F, 0.0F);
  pathfinder->set_obstacle(obstacle.x, obstacle.y, true);

  Game::Systems::CommandService::move_unit(
      world, entity->get_id(), QVector3D(4.0F, 0.0F, 0.0F));

  EXPECT_TRUE(movement->get_has_target());
  auto const goal_grid = Game::Systems::NavGrid::world_to_grid(movement->get_goal_x(),
                                                               movement->get_goal_y());
  EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(goal_grid));

  run_movement_for(world, {entity}, 90);
  EXPECT_GT(transform->position.x, 2.0F);
}

TEST_F(CommandServiceTest, FpvCommanderMoveIgnoresStaleRtsMeleeLockState) {
  Engine::Core::World world;
  auto* commander =
      create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::RomanFieldCommander);
  ASSERT_NE(commander, nullptr);
  auto* attack = commander->add_component<Engine::Core::AttackComponent>();
  auto* commander_data = commander->add_component<Engine::Core::CommanderComponent>();
  auto* rpg = commander->add_component<Engine::Core::RpgHealthComponent>();
  auto* movement = commander->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(attack, nullptr);
  ASSERT_NE(commander_data, nullptr);
  ASSERT_NE(rpg, nullptr);
  ASSERT_NE(movement, nullptr);

  commander_data->fpv_controlled = true;
  rpg->active = true;
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = 77;

  Game::Systems::CommandService::move_unit(
      world, commander->get_id(), QVector3D(0.4F, 0.0F, 0.4F));

  EXPECT_TRUE(movement->get_has_target());
  EXPECT_FLOAT_EQ(movement->get_target_x(), 0.4F);
  EXPECT_FLOAT_EQ(movement->get_target_y(), 0.4F);
}

TEST_F(CommandServiceTest, MultiUnitMoveRoutesEveryMemberThroughSingleCellGap) {
  Engine::Core::World world;

  auto* left = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto* center_movement = center->get_component<Engine::Core::MovementComponent>();
  auto* right_movement = right->get_component<Engine::Core::MovementComponent>();
  auto* left_transform = left->get_component<Engine::Core::TransformComponent>();
  auto* center_transform = center->get_component<Engine::Core::TransformComponent>();
  auto* right_transform = right->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(center_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  for (int world_z = -15; world_z <= 15; ++world_z) {
    if (world_z == 0) {
      continue;
    }
    Game::Systems::Point const wall_cell =
        Game::Systems::NavGrid::world_to_grid(0.0F, static_cast<float>(world_z));
    pathfinder->set_obstacle(wall_cell.x, wall_cell.y, true);
  }

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {left->get_id(), center->get_id(), right->get_id()},
      {QVector3D(10.0F, 0.0F, -2.0F),
       QVector3D(10.0F, 0.0F, 0.0F),
       QVector3D(10.0F, 0.0F, 2.0F)},
      options);

  wait_for_path_results(world, {left_movement, center_movement, right_movement});

  EXPECT_TRUE(left_movement->get_has_target());
  EXPECT_TRUE(center_movement->get_has_target());
  EXPECT_TRUE(right_movement->get_has_target());

  run_movement_for(world, {left, center, right}, 360);
  EXPECT_GT(left_transform->position.x, 8.0F);
  EXPECT_GT(center_transform->position.x, 8.0F);
  EXPECT_GT(right_transform->position.x, 8.0F);
}

TEST_F(CommandServiceTest, MultiUnitMoveFailureNearBoundaryDoesNotTeleportUnits) {
  Game::Systems::NavGrid::initialize(16, 16);
  Engine::Core::World world;

  auto* left = create_unit(world, -7.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -7.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -7.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* left_transform = left->get_component<Engine::Core::TransformComponent>();
  auto* center_transform = center->get_component<Engine::Core::TransformComponent>();
  auto* right_transform = right->get_component<Engine::Core::TransformComponent>();
  auto* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto* center_movement = center->get_component<Engine::Core::MovementComponent>();
  auto* right_movement = right->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(center_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  for (int world_z = -7; world_z <= 7; ++world_z) {
    Game::Systems::Point const wall_cell =
        Game::Systems::NavGrid::world_to_grid(0.0F, static_cast<float>(world_z));
    pathfinder->set_obstacle(wall_cell.x, wall_cell.y, true);
  }

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {left->get_id(), center->get_id(), right->get_id()},
      {QVector3D(7.0F, 0.0F, -2.0F),
       QVector3D(7.0F, 0.0F, 0.0F),
       QVector3D(7.0F, 0.0F, 2.0F)},
      options);

  wait_for_path_results(world, {left_movement, center_movement, right_movement});

  EXPECT_FLOAT_EQ(left_transform->position.x, -7.0F);
  EXPECT_FLOAT_EQ(left_transform->position.z, -2.0F);
  EXPECT_FLOAT_EQ(center_transform->position.x, -7.0F);
  EXPECT_FLOAT_EQ(center_transform->position.z, 0.0F);
  EXPECT_FLOAT_EQ(right_transform->position.x, -7.0F);
  EXPECT_FLOAT_EQ(right_transform->position.z, 2.0F);
}

TEST_F(CommandServiceTest, MultiUnitMoveCanRouteMembersIndividuallyThroughGap) {
  Engine::Core::World world;

  auto* left = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto* center_movement = center->get_component<Engine::Core::MovementComponent>();
  auto* right_movement = right->get_component<Engine::Core::MovementComponent>();
  auto* left_transform = left->get_component<Engine::Core::TransformComponent>();
  auto* center_transform = center->get_component<Engine::Core::TransformComponent>();
  auto* right_transform = right->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(center_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  for (int world_z = -15; world_z <= 15; ++world_z) {
    if (world_z >= -2 && world_z <= 2) {
      continue;
    }
    Game::Systems::Point const wall_cell =
        Game::Systems::NavGrid::world_to_grid(0.0F, static_cast<float>(world_z));
    pathfinder->set_obstacle(wall_cell.x, wall_cell.y, true);
  }

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {left->get_id(), center->get_id(), right->get_id()},
      {QVector3D(10.0F, 0.0F, -2.0F),
       QVector3D(10.0F, 0.0F, 0.0F),
       QVector3D(10.0F, 0.0F, 2.0F)},
      options);

  wait_for_path_results(world, {left_movement, center_movement, right_movement});

  EXPECT_TRUE(left_movement->get_has_target());
  EXPECT_TRUE(center_movement->get_has_target());
  EXPECT_TRUE(right_movement->get_has_target());

  run_movement_for(world, {left, center, right}, 360);
  EXPECT_GT(left_transform->position.x, 8.0F);
  EXPECT_GT(center_transform->position.x, 8.0F);
  EXPECT_GT(right_transform->position.x, 8.0F);
}

TEST_F(CommandServiceTest, GroupMoveOwnsOneCorridorWithStableMemberLaneOffsets) {
  Engine::Core::World world;
  auto* left = create_unit(world, -10.0F, -3.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 3.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  for (int world_z = -4; world_z <= 4; ++world_z) {
    Game::Systems::Point const wall_cell =
        Game::Systems::NavGrid::world_to_grid(0.0F, static_cast<float>(world_z));
    pathfinder->set_obstacle(wall_cell.x, wall_cell.y, true);
  }

  Game::Systems::CommandService::move_units(
      world,
      std::vector<Game::Systems::CommandService::MoveIntent>{
          {.unit_id = right->get_id(), .target = QVector3D(10.0F, 0.0F, 3.0F)},
          {.unit_id = center->get_id(), .target = QVector3D(10.0F, 0.0F, 0.0F)},
          {.unit_id = left->get_id(), .target = QVector3D(10.0F, 0.0F, -3.0F)}});

  auto const* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto const* center_movement =
      center->get_component<Engine::Core::MovementComponent>();
  auto const* right_movement = right->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);

  std::uint64_t const corridor_id = center_movement->get_route_id();
  EXPECT_NE(corridor_id, 0U);
  EXPECT_EQ(left_movement->get_route_id(), corridor_id);
  EXPECT_EQ(right_movement->get_route_id(), corridor_id);
  EXPECT_NE(left_movement->get_route_lane_offset(),
            center_movement->get_route_lane_offset());
  EXPECT_NE(center_movement->get_route_lane_offset(),
            right_movement->get_route_lane_offset());
  EXPECT_TRUE(left_movement->get_has_target());
  EXPECT_TRUE(center_movement->get_has_target());
  EXPECT_TRUE(right_movement->get_has_target());

  float const left_lane = left_movement->get_route_lane_offset();
  float const center_lane = center_movement->get_route_lane_offset();
  float const right_lane = right_movement->get_route_lane_offset();
  Game::Systems::CommandService::move_units(
      world,
      std::vector<Game::Systems::CommandService::MoveIntent>{
          {.unit_id = left->get_id(), .target = QVector3D(10.0F, 0.0F, -3.0F)},
          {.unit_id = center->get_id(), .target = QVector3D(10.0F, 0.0F, 0.0F)},
          {.unit_id = right->get_id(), .target = QVector3D(10.0F, 0.0F, 3.0F)}});
  EXPECT_EQ(left_movement->get_route_id(), corridor_id);
  EXPECT_EQ(center_movement->get_route_id(), corridor_id);
  EXPECT_EQ(right_movement->get_route_id(), corridor_id);
  EXPECT_FLOAT_EQ(left_movement->get_route_lane_offset(), left_lane);
  EXPECT_FLOAT_EQ(center_movement->get_route_lane_offset(), center_lane);
  EXPECT_FLOAT_EQ(right_movement->get_route_lane_offset(), right_lane);
}

TEST_F(CommandServiceTest, MixedSpeedGroupPublishesAndUsesOneDeclaredPace) {
  Engine::Core::World world;
  auto* slow = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* fast = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(slow, nullptr);
  ASSERT_NE(fast, nullptr);
  slow->get_component<Engine::Core::UnitComponent>()->speed = 2.0F;
  fast->get_component<Engine::Core::UnitComponent>()->speed = 4.0F;

  Game::Systems::CommandService::move_units(
      world,
      std::vector<Game::Systems::CommandService::MoveIntent>{
          {.unit_id = slow->get_id(), .target = QVector3D(10.0F, 0.0F, -2.0F)},
          {.unit_id = fast->get_id(), .target = QVector3D(10.0F, 0.0F, 2.0F)}});
  Game::Systems::RouteFollowSystem route_follower;
  route_follower.update(&world, 0.1F);

  for (auto* member : {slow, fast}) {
    const auto* movement = member->get_component<Engine::Core::MovementComponent>();
    const auto* facts = member->get_component<Engine::Core::MovementFactsComponent>();
    ASSERT_NE(movement, nullptr);
    ASSERT_NE(facts, nullptr);
    EXPECT_FLOAT_EQ(movement->get_declared_group_pace(), 2.0F);
    EXPECT_FLOAT_EQ(facts->route.cohesion_pace, 2.0F);
    EXPECT_NEAR(facts->desired.speed_limit, 2.0F, 0.001F);
  }
}

TEST_F(CommandServiceTest,
       MultiUnitMoveKeepsOrdersWhenTargetsOnlyHaveDiagonalObstacles) {
  Engine::Core::World world;

  auto* left = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto* center_movement = center->get_component<Engine::Core::MovementComponent>();
  auto* right_movement = right->get_component<Engine::Core::MovementComponent>();
  auto* left_transform = left->get_component<Engine::Core::TransformComponent>();
  auto* center_transform = center->get_component<Engine::Core::TransformComponent>();
  auto* right_transform = right->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(center_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const diagonal_block =
      Game::Systems::NavGrid::world_to_grid(11.0F, 1.0F);
  pathfinder->set_obstacle(diagonal_block.x, diagonal_block.y, true);

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {left->get_id(), center->get_id(), right->get_id()},
      {QVector3D(10.0F, 0.0F, -2.0F),
       QVector3D(10.0F, 0.0F, 0.0F),
       QVector3D(10.0F, 0.0F, 2.0F)},
      options);

  EXPECT_TRUE(left_movement->get_has_target());
  EXPECT_TRUE(center_movement->get_has_target());
  EXPECT_TRUE(right_movement->get_has_target());
}

TEST_F(CommandServiceTest, PlannedMoveExpandsSharedDestinationIntoFormationSlots) {
  Engine::Core::World world;

  auto* left = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto* center_movement = center->get_component<Engine::Core::MovementComponent>();
  auto* right_movement = right->get_component<Engine::Core::MovementComponent>();
  auto* left_transform = left->get_component<Engine::Core::TransformComponent>();
  auto* center_transform = center->get_component<Engine::Core::TransformComponent>();
  auto* right_transform = right->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(center_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);

  QVector3D const shared_target(10.0F, 0.0F, 0.0F);
  std::vector<Engine::Core::EntityID> const selected_units = {
      left->get_id(), center->get_id(), right->get_id()};
  auto const plan = Game::Systems::CommandService::plan_ground_move(
      world, selected_units, shared_target);
  Game::Systems::CommandService::issue_ground_move(world, selected_units, plan);

  auto const distinct_goal_count = [=]() {
    std::vector<std::pair<float, float>> goals = {
        {left_movement->get_goal_x(), left_movement->get_goal_y()},
        {center_movement->get_goal_x(), center_movement->get_goal_y()},
        {right_movement->get_goal_x(), right_movement->get_goal_y()}};
    std::sort(goals.begin(), goals.end());
    goals.erase(std::unique(goals.begin(), goals.end()), goals.end());
    return goals.size();
  }();

  EXPECT_EQ(distinct_goal_count, 3U);
}

TEST_F(CommandServiceTest, GroupSlotAssignmentIsStableAcrossSelectionOrder) {
  Engine::Core::World world;
  auto* left = create_unit(world, -10.0F, -3.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -10.0F, 3.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  QVector3D const target(10.0F, 0.0F, 0.0F);
  auto const slots_at = [&](const std::vector<Engine::Core::EntityID>& units,
                            const QVector3D& spot) {
    return Game::Systems::CommandService::plan_ground_move(world, units, spot)
        .member_slots;
  };
  auto const forward =
      slots_at({left->get_id(), center->get_id(), right->get_id()}, target);
  auto const reversed =
      slots_at({right->get_id(), center->get_id(), left->get_id()}, target);
  ASSERT_EQ(forward.size(), 3U);
  ASSERT_EQ(reversed.size(), 3U);

  auto position_for = [](auto const& resolved_slots, Engine::Core::EntityID member) {
    auto const it =
        std::find_if(resolved_slots.begin(),
                     resolved_slots.end(),
                     [&](auto const& slot) { return slot.member == member; });
    EXPECT_NE(it, resolved_slots.end());
    return it != resolved_slots.end() ? it->position : QVector3D{};
  };
  for (auto const member : {left->get_id(), center->get_id(), right->get_id()}) {
    QVector3D const lhs = position_for(forward, member);
    QVector3D const rhs = position_for(reversed, member);
    EXPECT_NEAR(lhs.x(), rhs.x(), 0.001F);
    EXPECT_NEAR(lhs.z(), rhs.z(), 0.001F);
  }
  for (auto const& slot : forward) {
    EXPECT_NEAR(slot.facing_angle, 90.0F, 0.001F);
  }
  for (auto const& slot : reversed) {
    EXPECT_NEAR(slot.facing_angle, 90.0F, 0.001F);
  }

  EXPECT_LT(position_for(forward, left->get_id()).z(),
            position_for(forward, center->get_id()).z());
  EXPECT_LT(position_for(forward, center->get_id()).z(),
            position_for(forward, right->get_id()).z());

  auto const edited = slots_at({left->get_id(), center->get_id(), right->get_id()},
                               target + QVector3D(0.2F, 0.0F, 0.1F));
  ASSERT_EQ(edited.size(), forward.size());
  for (std::size_t index = 0; index < forward.size(); ++index) {
    EXPECT_EQ(edited[index].stable_slot_id, forward[index].stable_slot_id);
  }
}

TEST_F(CommandServiceTest, GroupMovePreservesExistingArmyFormationSlotIdentity) {
  Engine::Core::World world;
  auto* first = create_unit(world, -8.0F, -3.0F, Game::Units::SpawnType::Spearman);
  auto* second = create_unit(world, -8.0F, 0.0F, Game::Units::SpawnType::Spearman);
  auto* third = create_unit(world, -8.0F, 3.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  ASSERT_NE(third, nullptr);

  std::vector<Engine::Core::EntityID> const units = {
      first->get_id(), second->get_id(), third->get_id()};
  Game::Formation::ArmyFormationRequest request;
  request.members = units;
  request.anchor = QVector3D(-8.0F, 0.0F, 0.0F);
  request.facing = 90.0F;
  auto const committed = Game::Formation::ArmyFormationService::commit(world, request);
  ASSERT_TRUE(committed.valid);
  ASSERT_NE(committed.group_id, Game::Formation::k_invalid_group);

  auto const first_plan = Game::Systems::CommandService::plan_ground_move(
      world, units, QVector3D(10.0F, 0.0F, 0.0F));
  auto const edited_plan = Game::Systems::CommandService::plan_ground_move(
      world, units, QVector3D(10.2F, 0.0F, 0.1F));
  ASSERT_EQ(first_plan.member_slots.size(), units.size());
  ASSERT_EQ(edited_plan.member_slots.size(), units.size());

  for (std::size_t index = 0; index < units.size(); ++index) {
    EXPECT_EQ(first_plan.member_slots[index].stable_slot_id,
              committed.stable_slot_ids[index]);
    EXPECT_EQ(edited_plan.member_slots[index].stable_slot_id,
              committed.stable_slot_ids[index]);
  }
}

TEST_F(CommandServiceTest, BlockedGroupSlotsAreDeclaredAndNotIssuedAsSharedGoals) {
  Engine::Core::World world;
  auto* first = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* second = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  for (int z = 0; z < 32; ++z) {
    for (int x = 0; x < 32; ++x) {
      pathfinder->set_obstacle(x, z, true);
    }
  }

  std::vector<Engine::Core::EntityID> const units = {first->get_id(), second->get_id()};
  auto const plan = Game::Systems::CommandService::plan_ground_move(
      world, units, QVector3D(10.0F, 0.0F, 0.0F));
  ASSERT_EQ(plan.member_slots.size(), units.size());
  EXPECT_TRUE(std::all_of(
      plan.member_slots.begin(), plan.member_slots.end(), [](auto const& slot) {
        return slot.placement == Game::Systems::CommandService::SlotPlacement::Blocked;
      }));
  EXPECT_EQ(plan.member_slots[0].position, QVector3D(-10.0F, 0.0F, -2.0F));
  EXPECT_EQ(plan.member_slots[1].position, QVector3D(-10.0F, 0.0F, 2.0F));

  Game::Systems::CommandService::issue_ground_move(world, units, plan);
  EXPECT_FALSE(
      first->get_component<Engine::Core::MovementComponent>()->get_has_target());
  EXPECT_FALSE(
      second->get_component<Engine::Core::MovementComponent>()->get_has_target());
}

TEST_F(CommandServiceTest, GroupSlotsMustBeReachableNotMerelyWalkable) {
  Engine::Core::World world;
  auto* first = create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* second = create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  for (int z = 0; z < 32; ++z) {
    pathfinder->set_obstacle(16, z, true);
  }

  std::vector<Engine::Core::EntityID> const units = {first->get_id(), second->get_id()};
  QVector3D const requested(10.0F, 0.0F, 0.0F);
  auto const plan =
      Game::Systems::CommandService::plan_ground_move(world, units, requested);
  ASSERT_EQ(plan.member_slots.size(), units.size());

  for (auto const& slot : plan.member_slots) {
    EXPECT_LT(slot.position.x(), 16.0F)
        << "a member was sent to a slot on the far side of the wall";
    if (slot.placement != Game::Systems::CommandService::SlotPlacement::Blocked) {
      auto* entity = world.get_entity(slot.member);
      ASSERT_NE(entity, nullptr);
      auto const* transform = entity->get_component<Engine::Core::TransformComponent>();
      ASSERT_NE(transform, nullptr);
      auto const route = pathfinder->find_path(
          Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                transform->position.z),
          Game::Systems::NavGrid::world_to_grid(slot.position.x(), slot.position.z()));
      ASSERT_FALSE(route.empty());
      EXPECT_TRUE(route.back() == Game::Systems::NavGrid::world_to_grid(
                                      slot.position.x(), slot.position.z()))
          << "an issued slot was not actually reachable";
    }
  }
}

TEST_F(CommandServiceTest, FormationMovePreservesCurrentRelativeShape) {
  Engine::Core::World world;
  auto* first = create_unit(world, -8.0F, -3.0F, Game::Units::SpawnType::Spearman);
  auto* second = create_unit(world, -5.0F, -3.0F, Game::Units::SpawnType::Spearman);
  auto* third = create_unit(world, -2.0F, -3.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  ASSERT_NE(third, nullptr);

  std::vector<Engine::Core::EntityID> const units = {
      first->get_id(), second->get_id(), third->get_id()};
  auto const plan = Game::Systems::CommandService::plan_ground_move(
      world,
      units,
      QVector3D(8.0F, 0.0F, 4.0F),
      Game::Systems::CommandService::Standing::AsTheyStand);

  ASSERT_EQ(plan.member_slots.size(), 3U);
  EXPECT_TRUE(plan.preserve_formation_mode);
  EXPECT_LT(plan.member_slots[0].position.x(), plan.member_slots[1].position.x());
  EXPECT_LT(plan.member_slots[1].position.x(), plan.member_slots[2].position.x());
  EXPECT_NEAR(plan.member_slots[1].position.x() - plan.member_slots[0].position.x(),
              3.0F,
              0.01F);
  EXPECT_NEAR(plan.member_slots[2].position.x() - plan.member_slots[1].position.x(),
              3.0F,
              0.01F);
  float const facing = plan.member_slots.front().facing_angle;
  EXPECT_NE(facing, 0.0F);
  for (auto const& slot : plan.member_slots) {
    EXPECT_FLOAT_EQ(slot.facing_angle, facing);
  }
}

TEST_F(CommandServiceTest, PlannedMoveUsesLargeUnitFootprintForSharedDestination) {
  Engine::Core::World world;

  std::vector<Engine::Core::Entity*> units = {
      create_unit(world, -10.0F, -2.0F, Game::Units::SpawnType::Elephant),
      create_unit(world, -10.0F, 0.0F, Game::Units::SpawnType::Spearman),
      create_unit(world, -10.0F, 2.0F, Game::Units::SpawnType::Elephant),
      create_unit(world, -12.0F, -1.0F, Game::Units::SpawnType::Spearman)};
  for (auto* unit : units) {
    ASSERT_NE(unit, nullptr);
  }

  QVector3D const shared_target(10.0F, 0.0F, 0.0F);
  std::vector<Engine::Core::EntityID> const selected_units = {
      units[0]->get_id(), units[1]->get_id(), units[2]->get_id(), units[3]->get_id()};
  auto const plan = Game::Systems::CommandService::plan_ground_move(
      world, selected_units, shared_target);
  Game::Systems::CommandService::issue_ground_move(world, selected_units, plan);

  float min_distance_sq = std::numeric_limits<float>::max();
  for (std::size_t i = 0; i < units.size(); ++i) {
    auto* lhs = units[i]->get_component<Engine::Core::MovementComponent>();
    ASSERT_NE(lhs, nullptr);
    for (std::size_t j = i + 1; j < units.size(); ++j) {
      auto* rhs = units[j]->get_component<Engine::Core::MovementComponent>();
      ASSERT_NE(rhs, nullptr);
      float const dx = lhs->get_goal_x() - rhs->get_goal_x();
      float const dz = lhs->get_goal_y() - rhs->get_goal_y();
      min_distance_sq = std::min(min_distance_sq, dx * dx + dz * dz);
    }
  }

  EXPECT_GT(min_distance_sq, 3.0F);
}

TEST_F(CommandServiceTest, AttackTargetDefersApproachGeometryToCombatSystem) {
  Engine::Core::World world;

  auto* target = create_unit(world, 10.0F, 0.0F, Game::Units::SpawnType::Swordsman);
  ASSERT_NE(target, nullptr);
  auto* target_unit = target->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(target_unit, nullptr);
  target_unit->owner_id = 2;

  std::vector<Engine::Core::Entity*> attackers = {
      create_unit(world, 0.0F, -1.0F, Game::Units::SpawnType::Spearman),
      create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman),
      create_unit(world, 0.0F, 1.0F, Game::Units::SpawnType::Spearman)};
  for (auto* attacker : attackers) {
    ASSERT_NE(attacker, nullptr);
    auto* unit = attacker->get_component<Engine::Core::UnitComponent>();
    ASSERT_NE(unit, nullptr);
    unit->owner_id = 1;
    auto* attack = attacker->add_component<Engine::Core::AttackComponent>();
    ASSERT_NE(attack, nullptr);
    attack->can_melee = true;
    attack->can_ranged = false;
    attack->preferred_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  }

  Game::Systems::CommandService::attack_target(
      world,
      {attackers[0]->get_id(), attackers[1]->get_id(), attackers[2]->get_id()},
      target->get_id(),
      true);

  for (auto* attacker : attackers) {
    auto* movement = attacker->get_component<Engine::Core::MovementComponent>();
    auto* attack_target =
        attacker->get_component<Engine::Core::AttackTargetComponent>();
    ASSERT_NE(movement, nullptr);
    ASSERT_NE(attack_target, nullptr);
    EXPECT_FALSE(movement->get_has_target());
    EXPECT_EQ(attack_target->target_id, target->get_id());
    EXPECT_TRUE(attack_target->should_chase);
  }
}

TEST_F(CommandServiceTest, AttackTargetCannotReplaceALivingMeleeLock) {
  Engine::Core::World world;

  auto* old_target = create_unit(world, 1.0F, 0.0F, Game::Units::SpawnType::Swordsman);
  auto* new_target = create_unit(world, 12.0F, 0.0F, Game::Units::SpawnType::Swordsman);
  auto* attacker = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(old_target, nullptr);
  ASSERT_NE(new_target, nullptr);
  ASSERT_NE(attacker, nullptr);

  old_target->get_component<Engine::Core::UnitComponent>()->owner_id = 2;
  new_target->get_component<Engine::Core::UnitComponent>()->owner_id = 2;
  attacker->get_component<Engine::Core::UnitComponent>()->owner_id = 1;

  auto* attack = attacker->add_component<Engine::Core::AttackComponent>();
  ASSERT_NE(attack, nullptr);
  attack->can_melee = true;
  attack->can_ranged = false;
  attack->preferred_mode = Engine::Core::AttackComponent::CombatMode::Melee;
  attack->in_melee_lock = true;
  attack->melee_lock_target_id = old_target->get_id();

  Game::Systems::CommandService::attack_target(
      world, {attacker->get_id()}, new_target->get_id(), true);

  EXPECT_TRUE(attack->in_melee_lock);
  EXPECT_EQ(attack->melee_lock_target_id, old_target->get_id());
  EXPECT_EQ(attacker->get_component<Engine::Core::AttackTargetComponent>(), nullptr);

  old_target->get_component<Engine::Core::UnitComponent>()->health = 0;
  Game::Systems::CommandService::attack_target(
      world, {attacker->get_id()}, new_target->get_id(), true);

  EXPECT_FALSE(attack->in_melee_lock);
  EXPECT_EQ(attack->melee_lock_target_id, 0U);

  auto* attack_target = attacker->get_component<Engine::Core::AttackTargetComponent>();
  ASSERT_NE(attack_target, nullptr);
  EXPECT_EQ(attack_target->target_id, new_target->get_id());
  EXPECT_TRUE(attack_target->is_player_command);
}

TEST_F(CommandServiceTest, IdleRecoveryAtMapEdgeIgnoresAStaleGoal) {
  Game::Systems::NavGrid::initialize(16, 16);
  Engine::Core::World world;

  auto* unit = create_unit(world, -7.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  auto* transform = unit->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  MovementTestAccess::set_goal_x(*movement, 5.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();
  auto const current_grid = Game::Systems::NavGrid::world_to_grid(
      transform->position.x, transform->position.z);
  pathfinder->set_obstacle(current_grid.x, current_grid.y, true);

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.3F);

  EXPECT_FALSE(movement->get_has_target());
  EXPECT_LE(std::hypot(transform->position.x + 7.0F, transform->position.z), 0.91F);
  auto const recovered = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                               transform->position.z);
  EXPECT_TRUE(pathfinder->is_walkable(recovered.x, recovered.y));
}

TEST_F(CommandServiceTest, InvalidPositionRecoversWithoutDiscardingTheGoal) {
  Game::Systems::NavGrid::initialize(16, 16);
  Engine::Core::World world;

  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  auto* transform = unit->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);
  MovementTestAccess::set_has_target(*movement, true);
  MovementTestAccess::set_target_x(*movement, 6.0F);
  MovementTestAccess::set_target_y(*movement, 0.0F);
  MovementTestAccess::set_goal_x(*movement, 6.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  for (int world_x = 0; world_x <= 3; ++world_x) {
    Game::Systems::Point const blocked =
        Game::Systems::NavGrid::world_to_grid(static_cast<float>(world_x), 0.0F);
    pathfinder->set_obstacle(blocked.x, blocked.y, true);
  }

  world.add_system(std::make_unique<Game::Systems::MovementPipeline>());

  for (int i = 0; i < 8; ++i) {
    world.update(0.1F);
  }

  Game::Systems::Point const current_grid = Game::Systems::NavGrid::world_to_grid(
      transform->position.x, transform->position.z);
  EXPECT_TRUE(pathfinder->is_walkable(current_grid.x, current_grid.y));
  auto const goal_grid = Game::Systems::NavGrid::world_to_grid(movement->get_goal_x(),
                                                               movement->get_goal_y());
  EXPECT_TRUE(pathfinder->is_walkable(goal_grid.x, goal_grid.y));
}

TEST_F(CommandServiceTest, RoutedPathIsPulledTautInsteadOfFollowedCellByCell) {
  Engine::Core::World world;
  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Spearman);
  ASSERT_NE(unit, nullptr);
  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(movement, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  QVector3D const goal(10.0F, 0.0F, 5.0F);
  Game::Systems::Point const blocker =
      Game::Systems::NavGrid::world_to_grid(4.0F, 2.0F);
  pathfinder->set_obstacle(blocker.x, blocker.y, true);
  pathfinder->update_navigation_grid();
  ASSERT_FALSE(pathfinder->is_world_segment_walkable(
      QVector3D(0.0F, 0.0F, 0.0F),
      goal,
      Game::Systems::Pathfinding::Passability::Heavy));

  Game::Systems::CommandService::move_unit(world, unit->get_id(), goal, {});

  ASSERT_TRUE(movement->get_has_target());
  auto const& path = movement->get_path();
  ASSERT_GE(path.size(), 2U);
  EXPECT_LE(path.size(), 4U);

  QVector3D previous(0.0F, 0.0F, 0.0F);
  for (auto const& [x, z] : path) {
    QVector3D const waypoint(x, 0.0F, z);
    EXPECT_TRUE(pathfinder->is_world_segment_walkable(
        previous, waypoint, Game::Systems::Pathfinding::Passability::Heavy));
    previous = waypoint;
  }
  EXPECT_NEAR(path.back().first, goal.x(), 0.6F);
  EXPECT_NEAR(path.back().second, goal.z(), 0.6F);
}

TEST_F(CommandServiceTest, LocalRecoveryDoesNotSpliceBlockedGoalBackIntoPath) {
  Game::Systems::NavGrid::initialize(16, 16);
  Engine::Core::World world;

  auto* unit = create_unit(world, 0.0F, 0.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  auto* transform = unit->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(movement, nullptr);
  ASSERT_NE(transform, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const current_grid = Game::Systems::NavGrid::world_to_grid(
      transform->position.x, transform->position.z);
  QVector3D const requested_goal(6.0F, 0.0F, 0.0F);
  Game::Systems::Point const blocked_goal =
      Game::Systems::NavGrid::world_to_grid(requested_goal.x(), requested_goal.z());
  pathfinder->set_obstacle(current_grid.x, current_grid.y, true);
  pathfinder->set_obstacle(blocked_goal.x, blocked_goal.y, true);
  MovementTestAccess::set_goal_x(*movement, requested_goal.x());
  MovementTestAccess::set_goal_y(*movement, requested_goal.z());

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.3F);

  auto const stored_goal = Game::Systems::NavGrid::world_to_grid(
      movement->get_goal_x(), movement->get_goal_y());
  EXPECT_TRUE(pathfinder->is_walkable(stored_goal.x, stored_goal.y));
  EXPECT_FALSE(stored_goal == blocked_goal);
  for (auto const& [x, z] : movement->get_path()) {
    auto const waypoint_grid = Game::Systems::NavGrid::world_to_grid(x, z);
    EXPECT_TRUE(pathfinder->is_walkable(waypoint_grid.x, waypoint_grid.y));
  }
}

TEST_F(CommandServiceTest, MultiUnitBridgeCrossingUsesWalkableBridgeCells) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 21;
  map_def.grid.height = 21;
  map_def.grid.tile_size = 1.0F;
  map_def.rivers.push_back(
      {QVector3D(0.0F, 0.0F, -10.0F), QVector3D(0.0F, 0.0F, 10.0F), 2.0F});
  map_def.bridges.push_back(
      {QVector3D(-2.0F, 0.0F, 0.0F), QVector3D(2.0F, 0.0F, 0.0F), 2.0F, 0.6F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->mark_navigation_grid_dirty();
  pathfinder->update_navigation_grid();

  Engine::Core::World world;
  auto* left = create_unit(world, -8.0F, -2.0F, Game::Units::SpawnType::Archer);
  auto* center = create_unit(world, -8.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* right = create_unit(world, -8.0F, 2.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(left, nullptr);
  ASSERT_NE(center, nullptr);
  ASSERT_NE(right, nullptr);

  auto* left_movement = left->get_component<Engine::Core::MovementComponent>();
  auto* center_movement = center->get_component<Engine::Core::MovementComponent>();
  auto* right_movement = right->get_component<Engine::Core::MovementComponent>();
  auto* left_transform = left->get_component<Engine::Core::TransformComponent>();
  auto* center_transform = center->get_component<Engine::Core::TransformComponent>();
  auto* right_transform = right->get_component<Engine::Core::TransformComponent>();
  ASSERT_NE(left_movement, nullptr);
  ASSERT_NE(center_movement, nullptr);
  ASSERT_NE(right_movement, nullptr);
  ASSERT_NE(left_transform, nullptr);
  ASSERT_NE(center_transform, nullptr);
  ASSERT_NE(right_transform, nullptr);

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {left->get_id(), center->get_id(), right->get_id()},
      {QVector3D(8.0F, 0.0F, -2.0F),
       QVector3D(8.0F, 0.0F, 0.0F),
       QVector3D(8.0F, 0.0F, 2.0F)},
      options);

  wait_for_path_results(world, {left_movement, center_movement, right_movement});

  std::vector<Engine::Core::Entity*> const units = {left, center, right};
  std::vector<bool> crossed_bridge(units.size(), false);
  Game::Systems::MovementPipeline movement_system;
  auto const* height_map = Game::Map::TerrainService::instance().get_height_map();
  ASSERT_NE(height_map, nullptr);

  for (int step = 0; step < 220; ++step) {
    movement_system.update(&world, 0.1F);
    for (std::size_t idx = 0; idx < units.size(); ++idx) {
      auto* transform = units[idx]->get_component<Engine::Core::TransformComponent>();
      ASSERT_NE(transform, nullptr);
      auto const current_grid = Game::Systems::NavGrid::world_to_grid(
          transform->position.x, transform->position.z);
      EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(current_grid))
          << "unit=" << units[idx]->get_id() << " world=(" << transform->position.x
          << ", " << transform->position.z << ") grid=(" << current_grid.x << ", "
          << current_grid.y << ")";
      crossed_bridge[idx] = crossed_bridge[idx] ||
                            height_map->isBridgeCell(current_grid.x, current_grid.y);
    }
  }

  EXPECT_GT(left_transform->position.x, 6.0F);
  EXPECT_GT(center_transform->position.x, 6.0F);
  EXPECT_GT(right_transform->position.x, 6.0F);
  EXPECT_TRUE(crossed_bridge[0]);
  EXPECT_TRUE(crossed_bridge[1]);
  EXPECT_TRUE(crossed_bridge[2]);
}

TEST_F(CommandServiceTest, MultiUnitMoveKeepsAllUnitsOrderedWhenOnePlannedSlotIsBad) {
  Engine::Core::World world;
  auto* first = create_unit(world, -4.0F, -1.0F, Game::Units::SpawnType::Archer);
  auto* second = create_unit(world, -4.0F, 0.0F, Game::Units::SpawnType::Archer);
  auto* third = create_unit(world, -4.0F, 1.0F, Game::Units::SpawnType::Archer);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  ASSERT_NE(third, nullptr);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->update_navigation_grid();

  Game::Systems::Point const blocked =
      Game::Systems::NavGrid::world_to_grid(4.0F, 0.0F);
  for (int dz = -1; dz <= 1; ++dz) {
    pathfinder->set_obstacle(blocked.x, blocked.y + dz, true);
  }

  Game::Systems::CommandService::MoveOptions const options;

  Game::Systems::CommandService::move_units(
      world,
      {first->get_id(), second->get_id(), third->get_id()},
      {QVector3D(4.0F, 0.0F, -1.0F),
       QVector3D(4.0F, 0.0F, 0.0F),
       QVector3D(4.0F, 0.0F, 1.0F)},
      options);

  auto* first_movement = first->get_component<Engine::Core::MovementComponent>();
  auto* second_movement = second->get_component<Engine::Core::MovementComponent>();
  auto* third_movement = third->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(first_movement, nullptr);
  ASSERT_NE(second_movement, nullptr);
  ASSERT_NE(third_movement, nullptr);

  EXPECT_TRUE(first_movement->get_has_target());
  EXPECT_TRUE(second_movement->get_has_target());
  EXPECT_TRUE(third_movement->get_has_target());
}

TEST_F(CommandServiceTest, RuntimeLocalAvoidanceKeepsBridgeEntrantsOnWalkableCells) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 21;
  map_def.grid.height = 21;
  map_def.grid.tile_size = 1.0F;
  map_def.rivers.push_back(
      {QVector3D(0.0F, 0.0F, -10.0F), QVector3D(0.0F, 0.0F, 10.0F), 2.0F});
  map_def.bridges.push_back(
      {QVector3D(-2.0F, 0.0F, 0.0F), QVector3D(2.0F, 0.0F, 0.0F), 2.0F, 0.6F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);

  Engine::Core::World world;
  std::vector<Engine::Core::Entity*> units;
  for (int i = 0; i < 4; ++i) {
    auto* unit = create_unit(
        world, -3.0F, static_cast<float>(i) * 0.15F, Game::Units::SpawnType::Archer);
    ASSERT_NE(unit, nullptr);
    auto* movement = unit->get_component<Engine::Core::MovementComponent>();
    ASSERT_NE(movement, nullptr);
    MovementTestAccess::set_has_target(*movement, true);
    MovementTestAccess::set_target_x(*movement, 1.5F);
    MovementTestAccess::set_target_y(*movement, 0.0F);
    MovementTestAccess::set_goal_x(*movement, 4.0F);
    MovementTestAccess::set_goal_y(*movement, 0.0F);
    units.push_back(unit);
  }

  Game::Systems::MovementPipeline movement_system;
  Game::Systems::LocalAvoidanceSystem avoidance_system;
  for (int frame = 0; frame < 20; ++frame) {
    movement_system.update(&world, 0.1F);
    avoidance_system.update(&world, 0.1F);
  }

  for (auto* unit : units) {
    auto* transform = unit->get_component<Engine::Core::TransformComponent>();
    auto* movement = unit->get_component<Engine::Core::MovementComponent>();
    ASSERT_NE(transform, nullptr);
    ASSERT_NE(movement, nullptr);
    auto const grid = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                            transform->position.z);
    EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(grid));
  }
}

TEST_F(CommandServiceTest, UnitApproachingBridgeMovesOnWalkableCells) {
  Game::Map::MapDefinition map_def;
  map_def.grid.width = 21;
  map_def.grid.height = 21;
  map_def.grid.tile_size = 1.0F;
  map_def.rivers.push_back(
      {QVector3D(0.0F, 0.0F, -10.0F), QVector3D(0.0F, 0.0F, 10.0F), 2.0F});
  map_def.bridges.push_back(
      {QVector3D(-2.0F, 0.0F, 0.0F), QVector3D(2.0F, 0.0F, 0.0F), 2.0F, 0.6F});
  Game::Map::TerrainService::instance().initialize(map_def);
  Game::Systems::NavGrid::initialize(map_def.grid.width, map_def.grid.height);

  auto* pathfinder = Game::Systems::NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->mark_navigation_grid_dirty();
  pathfinder->update_navigation_grid();

  Engine::Core::World world;
  auto* unit = create_unit(world, -4.0F, 1.25F, Game::Units::SpawnType::Archer);
  ASSERT_NE(unit, nullptr);

  auto* transform = unit->get_component<Engine::Core::TransformComponent>();
  auto* movement = unit->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(movement, nullptr);

  MovementTestAccess::set_target_x(*movement, -1.5F);
  MovementTestAccess::set_target_y(*movement, 0.0F);
  MovementTestAccess::set_goal_x(*movement, 6.0F);
  MovementTestAccess::set_goal_y(*movement, 0.0F);
  MovementTestAccess::set_has_target(*movement, true);

  Game::Systems::MovementPipeline movement_system;
  movement_system.update(&world, 0.1F);

  EXPECT_LT(transform->position.x, -3.0F);
  EXPECT_GT(transform->position.x, -4.1F);
  auto const grid = Game::Systems::NavGrid::world_to_grid(transform->position.x,
                                                          transform->position.z);
  EXPECT_TRUE(Game::Systems::NavGrid::is_grid_walkable(grid));
}

} // namespace
