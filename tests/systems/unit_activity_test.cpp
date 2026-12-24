#include <gtest/gtest.h>

#include "core/component_economy.h"
#include "core/component_structures.h"
#include "core/world.h"
#include "game/systems/builder_product_types.h"
#include "game/systems/unit_activity.h"
#include "game/units/spawn_type.h"
#include "tests/support/movement_test_access.h"

namespace {

using Game::Systems::ActivityKind;
using Game::Systems::ActivityState;
using Game::Systems::classify_unit_activity;

auto make_unit(Engine::Core::World& world) -> Engine::Core::Entity* {
  auto* entity = world.create_entity();
  entity->add_component<Engine::Core::UnitComponent>();
  entity->add_component<Engine::Core::TransformComponent>();
  return entity;
}

auto builder_at_work(Engine::Core::World& world,
                     std::string_view product) -> Engine::Core::Entity* {
  auto* entity = make_unit(world);
  auto* builder = entity->add_component<Engine::Core::BuilderProductionComponent>();
  builder->product_type = std::string(product);
  builder->has_construction_site = true;
  builder->at_construction_site = true;
  builder->in_progress = true;
  return entity;
}

TEST(UnitActivityTest, AnIdleUnitReportsNothingWorthShowing) {
  Engine::Core::World world;
  auto* entity = make_unit(world);

  const auto activity = classify_unit_activity(*entity);
  EXPECT_EQ(activity.kind, ActivityKind::Idle);
  EXPECT_FALSE(Game::Systems::activity_is_noteworthy(activity));
}

TEST(UnitActivityTest, EachHarvestProductMapsToItsOwnResourceActivity) {
  Engine::Core::World world;

  EXPECT_EQ(classify_unit_activity(
                *builder_at_work(world, Game::Systems::k_builder_product_cut_tree))
                .kind,
            ActivityKind::ChopWood);
  EXPECT_EQ(classify_unit_activity(
                *builder_at_work(world, Game::Systems::k_builder_product_collect_stone))
                .kind,
            ActivityKind::MineStone);
  EXPECT_EQ(
      classify_unit_activity(
          *builder_at_work(world, Game::Systems::k_builder_product_collect_iron_ore))
          .kind,
      ActivityKind::MineIron);
  EXPECT_EQ(classify_unit_activity(
                *builder_at_work(world, Game::Systems::k_builder_product_repair))
                .kind,
            ActivityKind::Repair);
  EXPECT_EQ(classify_unit_activity(
                *builder_at_work(world, Game::Systems::k_builder_product_dismantle))
                .kind,
            ActivityKind::Dismantle);
  EXPECT_EQ(classify_unit_activity(*builder_at_work(world, "barracks")).kind,
            ActivityKind::Construct);
}

TEST(UnitActivityTest, WorkOnlyReadsAsActiveOnceTheBuilderHasArrived) {
  Engine::Core::World world;
  auto* entity = make_unit(world);
  auto* builder = entity->add_component<Engine::Core::BuilderProductionComponent>();
  builder->product_type = std::string(Game::Systems::k_builder_product_cut_tree);
  builder->has_construction_site = true;
  builder->at_construction_site = false;

  auto activity = classify_unit_activity(*entity);
  EXPECT_EQ(activity.kind, ActivityKind::ChopWood);
  EXPECT_EQ(activity.state, ActivityState::Queued);

  builder->at_construction_site = true;
  builder->in_progress = true;
  activity = classify_unit_activity(*entity);
  EXPECT_EQ(activity.state, ActivityState::Active);
}

TEST(UnitActivityTest, AbandonedWorkAndLostTargetsReadDifferently) {
  Engine::Core::World world;

  auto* abandoned = builder_at_work(world, "barracks");
  abandoned->get_component<Engine::Core::BuilderProductionComponent>()->report_fault(
      Engine::Core::BuilderTaskFault::Interrupted);
  EXPECT_EQ(classify_unit_activity(*abandoned).state, ActivityState::Interrupted);

  auto* lost = builder_at_work(world, Game::Systems::k_builder_product_cut_tree);
  lost->get_component<Engine::Core::BuilderProductionComponent>()->report_fault(
      Engine::Core::BuilderTaskFault::TargetLost);
  const auto activity = classify_unit_activity(*lost);
  EXPECT_EQ(activity.state, ActivityState::Unavailable);

  EXPECT_EQ(activity.kind, ActivityKind::ChopWood);
}

TEST(UnitActivityTest, AFaultThatHasTimedOutStopsBeingReported) {
  Engine::Core::World world;
  auto* entity = builder_at_work(world, "barracks");
  auto* builder = entity->get_component<Engine::Core::BuilderProductionComponent>();
  builder->report_fault(Engine::Core::BuilderTaskFault::Interrupted);
  builder->fault_display_remaining = 0.0F;

  EXPECT_EQ(classify_unit_activity(*entity).state, ActivityState::Active);
}

TEST(UnitActivityTest, QueuedWallSitesAreCounted) {
  Engine::Core::World world;
  auto* entity = builder_at_work(world, "wall_segment");
  auto* builder = entity->get_component<Engine::Core::BuilderProductionComponent>();
  builder->queued_construction_site_ids = {11, 12, 13};

  EXPECT_EQ(classify_unit_activity(*entity).queued_orders, 3);
}

TEST(UnitActivityTest, ACivilianCarryingItsLoadReportsDelivery) {
  Engine::Core::World world;
  auto* entity = make_unit(world);
  auto* delivery = entity->add_component<Engine::Core::CivilianDeliveryComponent>();
  delivery->target_barracks_id = 7;

  const auto activity = classify_unit_activity(*entity);
  EXPECT_EQ(activity.kind, ActivityKind::Deliver);
  EXPECT_EQ(activity.state, ActivityState::Queued);
}

TEST(UnitActivityTest, AGathererHaulingItsLoadReportsDelivery) {
  Engine::Core::World world;
  auto* entity = make_unit(world);
  entity->add_component<Engine::Core::BuilderProductionComponent>();
  auto* carry = entity->add_component<Engine::Core::ResourceCarryComponent>();
  carry->amounts.add(Game::Systems::ResourceType::Wood, 40);

  auto activity = classify_unit_activity(*entity);
  EXPECT_EQ(activity.kind, ActivityKind::Deliver);
  EXPECT_EQ(activity.state, ActivityState::Locked);

  auto* movement = entity->add_component<Engine::Core::MovementComponent>();
  MovementTestAccess::walk_to(*entity, 10.0F, 10.0F);

  activity = classify_unit_activity(*entity);
  EXPECT_EQ(activity.kind, ActivityKind::Deliver);
  EXPECT_EQ(activity.state, ActivityState::Locked)
      << "a hauling worker reads as locked in both legs of the trip: the player "
         "cannot interrupt it either way";
}

TEST(UnitActivityTest, AnEmptiedGathererStopsReportingDelivery) {
  Engine::Core::World world;
  auto* entity = make_unit(world);
  entity->add_component<Engine::Core::ResourceCarryComponent>();

  EXPECT_EQ(classify_unit_activity(*entity).kind, ActivityKind::Idle);
}

TEST(UnitActivityTest, StancesAndOrdersAreToldApart) {
  Engine::Core::World world;

  auto* attacker = make_unit(world);
  attacker->add_component<Engine::Core::AttackTargetComponent>();
  EXPECT_EQ(classify_unit_activity(*attacker).kind, ActivityKind::Attack);

  auto* patroller = make_unit(world);
  patroller->add_component<Engine::Core::PatrolComponent>()->patrolling = true;
  EXPECT_EQ(classify_unit_activity(*patroller).kind, ActivityKind::Patrol);

  auto* guard = make_unit(world);
  guard->add_component<Engine::Core::GuardModeComponent>()->active = true;
  EXPECT_EQ(classify_unit_activity(*guard).kind, ActivityKind::Guard);

  auto* holder = make_unit(world);
  holder->add_component<Engine::Core::HoldModeComponent>()->active = true;
  EXPECT_EQ(classify_unit_activity(*holder).kind, ActivityKind::Hold);

  auto* healer = make_unit(world);
  healer->add_component<Engine::Core::HealerComponent>()->is_healing_active = true;
  EXPECT_EQ(classify_unit_activity(*healer).kind, ActivityKind::Heal);

  auto* barracks = make_unit(world);
  barracks->add_component<Engine::Core::ProductionComponent>()->in_progress = true;
  EXPECT_EQ(classify_unit_activity(*barracks).kind, ActivityKind::Train);
}

TEST(UnitActivityTest, ABarracksWavesOnlyWhenItsReserveCannotPayForAnyone) {
  Engine::Core::World world;
  auto* barracks = make_unit(world);
  barracks->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Barracks;
  auto* production = barracks->add_component<Engine::Core::ProductionComponent>();
  production->max_units = 60;
  production->manpower_available = 60;
  EXPECT_EQ(classify_unit_activity(*barracks).kind, ActivityKind::Idle)
      << "a barracks with men in reserve has nothing to complain about";

  production->manpower_available = 0;
  production->reserve_short = true;
  const auto exhausted = classify_unit_activity(*barracks);
  EXPECT_EQ(exhausted.kind, ActivityKind::Blocked);
  EXPECT_EQ(exhausted.state, ActivityState::Unavailable);

  production->in_progress = true;
  EXPECT_EQ(classify_unit_activity(*barracks).kind, ActivityKind::Train)
      << "training outranks the empty reserve";

  auto* home = make_unit(world);
  home->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Home;
  home->add_component<Engine::Core::ProductionComponent>()->manpower_available = 0;
  EXPECT_EQ(classify_unit_activity(*home).kind, ActivityKind::Idle)
      << "a home is not a recruiting building";
}

TEST(UnitActivityTest, AWedgedUnitReportsBlockedRatherThanMoving) {
  Engine::Core::World world;
  auto* entity = make_unit(world);
  auto* movement = entity->add_component<Engine::Core::MovementComponent>();
  MovementTestAccess::walk_to(*entity, 10.0F, 10.0F);
  auto* facts = entity->add_component<Engine::Core::MovementFactsComponent>();

  auto activity = classify_unit_activity(*entity);
  EXPECT_EQ(activity.kind, ActivityKind::Move);
  EXPECT_FALSE(Game::Systems::activity_is_noteworthy(activity))
      << "an ordinary march must not put a marker over every soldier";

  facts->progress.stalled_seconds = 5.0F;
  facts->progress.state = Engine::Core::MovementOrderState::LocallyBlocked;
  facts->progress.stall.rung = Engine::Core::MovementRecoveryRung::Replan;
  activity = classify_unit_activity(*entity);
  EXPECT_EQ(activity.kind, ActivityKind::Move)
      << "a unit that is merely slow, or that replanned once, is still moving";

  facts->progress.stall.rung = Engine::Core::MovementRecoveryRung::Sidestep;
  activity = classify_unit_activity(*entity);
  EXPECT_EQ(activity.kind, ActivityKind::Blocked);
  EXPECT_EQ(activity.state, ActivityState::Unavailable);
  EXPECT_TRUE(Game::Systems::activity_is_noteworthy(activity));

  facts->progress.stalled_seconds = 0.0F;
  activity = classify_unit_activity(*entity);
  EXPECT_EQ(activity.kind, ActivityKind::Move)
      << "it is getting on again, though not yet clear of where it got stuck";
}

TEST(UnitActivityTest, ArrivingShortOfAnUnreachablePointIsNotBlocked) {
  Engine::Core::World world;
  auto* entity = make_unit(world);
  entity->add_component<Engine::Core::MovementComponent>();
  auto* facts = entity->add_component<Engine::Core::MovementFactsComponent>();
  facts->progress.state = Engine::Core::MovementOrderState::Arrived;
  facts->progress.arrived_short = true;

  const auto activity = classify_unit_activity(*entity);
  EXPECT_NE(activity.kind, ActivityKind::Blocked)
      << "walking to the nearest reachable point and stopping is a finished order";
  EXPECT_FALSE(Game::Systems::activity_is_noteworthy(activity));
}

TEST(UnitActivityTest, IdsRoundTripSoQmlAndCppNameTheSameThing) {
  for (const auto kind : {ActivityKind::Idle,
                          ActivityKind::Move,
                          ActivityKind::Attack,
                          ActivityKind::Patrol,
                          ActivityKind::Guard,
                          ActivityKind::Hold,
                          ActivityKind::Construct,
                          ActivityKind::Repair,
                          ActivityKind::Dismantle,
                          ActivityKind::ChopWood,
                          ActivityKind::MineStone,
                          ActivityKind::MineIron,
                          ActivityKind::Deliver,
                          ActivityKind::Heal,
                          ActivityKind::Train,
                          ActivityKind::Blocked,
                          ActivityKind::Ferry}) {
    EXPECT_EQ(
        Game::Systems::activity_kind_from_id(Game::Systems::activity_kind_id(kind)),
        kind);
  }
  for (const auto state : {ActivityState::Active,
                           ActivityState::Queued,
                           ActivityState::Unavailable,
                           ActivityState::Interrupted,
                           ActivityState::Locked}) {
    EXPECT_EQ(
        Game::Systems::activity_state_from_id(Game::Systems::activity_state_id(state)),
        state);
  }
  EXPECT_EQ(Game::Systems::activity_kind_from_id("not_a_thing"), ActivityKind::Idle);
}

} // namespace
