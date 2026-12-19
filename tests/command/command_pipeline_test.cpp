#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <tuple>
#include <vector>

#include "game/command/command.h"
#include "game/command/command_dispatcher.h"
#include "game/command/command_queue.h"
#include "game/command/command_validator.h"
#include "game/core/component_economy.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/builder_product_types.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/economy/civilian_delivery_system.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/economy/production_system_training.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_queries.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/resource_types.h"
#include "game/systems/structure_placement_service.h"
#include "game/systems/wall_plan_service.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"
#include "game/wildlife/wildlife_species.h"

namespace {

using Engine::Core::EntityID;
using Game::Command::Command;
using Game::Command::CommandQueue;
using Game::Command::Rejection;
using Game::Command::Source;
using Game::Session::ScopedSession;
using Game::Session::SessionContext;

auto bare_biome() -> Game::Map::BiomeSettings {
  Game::Map::BiomeSettings biome;
  biome.procedural_trees_enabled = false;
  biome.procedural_boulders_enabled = false;
  biome.procedural_iron_ore_enabled = false;
  return biome;
}

struct Match {
  Match() {
    scope = std::make_unique<ScopedSession>(session);
    auto& owners = session.owners();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "player");
    owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "enemy");
    owners.set_owner_team(1, 1);
    owners.set_owner_team(2, 2);
  }

  auto spawn_wildlife(Game::Wildlife::Species species,
                      float x,
                      float z,
                      bool hostile) -> EntityID {
    const EntityID id = spawn(Game::Core::NEUTRAL_OWNER_ID, x, z);
    auto* wildlife = session.world()
                         .get_entity(id)
                         ->add_component<Engine::Core::WildlifeComponent>();
    wildlife->species = species;
    wildlife->hostile_timer = hostile ? 4.0F : 0.0F;
    return id;
  }

  auto spawn(int owner_id, float x, float z) -> EntityID {
    auto* entity = session.world().create_entity();
    auto* transform = entity->add_component<Engine::Core::TransformComponent>();
    transform->position.x = x;
    transform->position.z = z;
    auto* unit =
        entity->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 5.0F);
    unit->owner_id = owner_id;
    return entity->get_id();
  }

  auto spawn_typed(int owner_id,
                   float x,
                   float z,
                   Game::Units::SpawnType spawn_type) -> EntityID {
    const EntityID id = spawn(owner_id, x, z);
    session.world()
        .get_entity(id)
        ->get_component<Engine::Core::UnitComponent>()
        ->spawn_type = spawn_type;
    return id;
  }

  SessionContext session;
  std::unique_ptr<ScopedSession> scope;
};

TEST(CommandValidatorTest, RejectsOrdersAddressedToSomeoneElsesUnits) {
  Match match;
  const EntityID enemy = match.spawn(2, 5.0F, 5.0F);

  const Command command{
      .source = Source::LocalPlayer,
      .owner_id = 1,
      .payload = Game::Command::Move{.units = {enemy},
                                     .targets = {QVector3D(1.0F, 0.0F, 1.0F)}}};

  const auto validation = Game::Command::validate(match.session.world(), command);
  EXPECT_FALSE(validation.accepted());
  EXPECT_EQ(validation.rejection, Rejection::NoSubjects);
}

TEST(CommandValidatorTest, JudgesPlayerAndAiOrdersIdentically) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);
  const EntityID theirs = match.spawn(2, 5.0F, 5.0F);

  const Game::Command::Payload payload = Game::Command::Move{
      .units = {mine, theirs},
      .targets = {QVector3D(1.0F, 0.0F, 1.0F), QVector3D(2.0F, 0.0F, 2.0F)}};

  const auto as_player = Game::Command::validate(
      match.session.world(),
      Command{.source = Source::LocalPlayer, .owner_id = 1, .payload = payload});
  const auto as_ai = Game::Command::validate(
      match.session.world(),
      Command{.source = Source::AI, .owner_id = 1, .payload = payload});

  ASSERT_TRUE(as_player.accepted());
  ASSERT_TRUE(as_ai.accepted());

  const auto& player_move = std::get<Game::Command::Move>(as_player.command.payload);
  const auto& ai_move = std::get<Game::Command::Move>(as_ai.command.payload);
  EXPECT_EQ(player_move.units, ai_move.units);
  EXPECT_EQ(player_move.units, std::vector<EntityID>{mine});
}

TEST(CommandValidatorTest, KeepsUnitsAndTargetsAlignedWhenFiltering) {
  Match match;
  const EntityID first = match.spawn(1, 0.0F, 0.0F);
  const EntityID stranger = match.spawn(2, 1.0F, 1.0F);
  const EntityID second = match.spawn(1, 2.0F, 2.0F);

  const Command command{
      .source = Source::LocalPlayer,
      .owner_id = 1,
      .payload = Game::Command::Move{.units = {first, stranger, second},
                                     .targets = {QVector3D(10.0F, 0.0F, 0.0F),
                                                 QVector3D(20.0F, 0.0F, 0.0F),
                                                 QVector3D(30.0F, 0.0F, 0.0F)}}};

  const auto validation = Game::Command::validate(match.session.world(), command);
  ASSERT_TRUE(validation.accepted());

  const auto& move = std::get<Game::Command::Move>(validation.command.payload);
  ASSERT_EQ(move.units.size(), 2U);
  ASSERT_EQ(move.targets.size(), 2U);
  EXPECT_EQ(move.units[0], first);
  EXPECT_FLOAT_EQ(move.targets[0].x(), 10.0F);
  EXPECT_EQ(move.units[1], second);

  EXPECT_FLOAT_EQ(move.targets[1].x(), 30.0F);
}

TEST(CommandValidatorTest, RefusesToAttackAnAlly) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);
  const EntityID friendly = match.spawn(1, 1.0F, 1.0F);

  const auto validation =
      Game::Command::validate(match.session.world(),
                              Command{.source = Source::LocalPlayer,
                                      .owner_id = 1,
                                      .payload = Game::Command::AttackTarget{
                                          .units = {mine}, .target = friendly}});

  EXPECT_FALSE(validation.accepted());
  EXPECT_EQ(validation.rejection, Rejection::FriendlyTarget);
}

TEST(CommandValidatorTest, PlayerMayOrderAnAttackOnAHostileWolf) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);
  const EntityID wolf =
      match.spawn_wildlife(Game::Wildlife::Species::Wolf, 3.0F, 0.0F, true);

  const auto validation = Game::Command::validate(
      match.session.world(),
      Command{.source = Source::LocalPlayer,
              .owner_id = 1,
              .payload = Game::Command::AttackTarget{.units = {mine}, .target = wolf}});

  EXPECT_TRUE(validation.accepted())
      << Game::Command::rejection_name(validation.rejection);
}

TEST(CommandValidatorTest, PlayerMayOrderAHuntOnAPassiveAnimal) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);
  const EntityID sheep =
      match.spawn_wildlife(Game::Wildlife::Species::Sheep, 3.0F, 0.0F, false);

  const auto validation =
      Game::Command::validate(match.session.world(),
                              Command{.source = Source::LocalPlayer,
                                      .owner_id = 1,
                                      .payload = Game::Command::AttackTarget{
                                          .units = {mine}, .target = sheep}});

  EXPECT_TRUE(validation.accepted())
      << Game::Command::rejection_name(validation.rejection);
}

TEST(CommandValidatorTest, AiMayNotOrderAnAttackOnAPassiveAnimal) {
  Match match;
  const EntityID theirs = match.spawn(2, 0.0F, 0.0F);
  const EntityID sheep =
      match.spawn_wildlife(Game::Wildlife::Species::Sheep, 3.0F, 0.0F, false);

  const auto validation =
      Game::Command::validate(match.session.world(),
                              Command{.source = Source::AI,
                                      .owner_id = 2,
                                      .payload = Game::Command::AttackTarget{
                                          .units = {theirs}, .target = sheep}});

  EXPECT_FALSE(validation.accepted());
  EXPECT_EQ(validation.rejection, Rejection::ProtectedTarget);
}

TEST(CommandValidatorTest, AiMayOrderAnAttackOnAWolfThatIsAlreadyFighting) {
  Match match;
  const EntityID theirs = match.spawn(2, 0.0F, 0.0F);
  const EntityID wolf =
      match.spawn_wildlife(Game::Wildlife::Species::Wolf, 3.0F, 0.0F, true);

  const auto validation =
      Game::Command::validate(match.session.world(),
                              Command{.source = Source::AI,
                                      .owner_id = 2,
                                      .payload = Game::Command::AttackTarget{
                                          .units = {theirs}, .target = wolf}});

  EXPECT_TRUE(validation.accepted())
      << Game::Command::rejection_name(validation.rejection);
}

TEST(CommandValidatorTest, AttackOrdersDropSubjectsThatCannotFightWhoeverAsked) {
  Match match;
  const EntityID archer = match.spawn(1, 0.0F, 0.0F);
  const EntityID builder =
      match.spawn_typed(1, 1.0F, 0.0F, Game::Units::SpawnType::Builder);
  const EntityID enemy = match.spawn(2, 5.0F, 5.0F);

  for (const auto source : {Source::LocalPlayer, Source::AI}) {
    auto validation = Game::Command::validate(
        match.session.world(),
        Command{.source = source,
                .owner_id = 1,
                .payload = Game::Command::AttackTarget{.units = {archer, builder},
                                                       .target = enemy}});
    ASSERT_TRUE(validation.accepted())
        << Game::Command::rejection_name(validation.rejection);
    const auto& attack =
        std::get<Game::Command::AttackTarget>(validation.command.payload);
    EXPECT_EQ(attack.units, std::vector<EntityID>{archer});
  }

  const auto builders_only =
      Game::Command::validate(match.session.world(),
                              Command{.source = Source::AI,
                                      .owner_id = 1,
                                      .payload = Game::Command::AttackTarget{
                                          .units = {builder}, .target = enemy}});
  EXPECT_FALSE(builders_only.accepted());
  EXPECT_EQ(builders_only.rejection, Rejection::NoSubjects);
}

TEST(CommandValidatorTest, RefusesToAttackAHandleThatNoLongerResolves) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);
  const EntityID enemy = match.spawn(2, 5.0F, 5.0F);
  match.session.world().destroy_entity(enemy);

  const auto validation =
      Game::Command::validate(match.session.world(),
                              Command{.source = Source::LocalPlayer,
                                      .owner_id = 1,
                                      .payload = Game::Command::AttackTarget{
                                          .units = {mine}, .target = enemy}});

  EXPECT_FALSE(validation.accepted());
  EXPECT_EQ(validation.rejection, Rejection::DeadTarget);
}

TEST(CommandValidatorTest, RejectsAnOrderWithNoIssuer) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);

  const auto validation =
      Game::Command::validate(match.session.world(),
                              Command{.source = Source::Script,
                                      .owner_id = 0,
                                      .payload = Game::Command::Stop{.units = {mine}}});

  EXPECT_FALSE(validation.accepted());
  EXPECT_EQ(validation.rejection, Rejection::NoOwner);
}

TEST(CommandQueueTest, AppliesNothingUntilDrained) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);

  auto& queue = match.session.commands();
  queue.submit(
      Source::LocalPlayer,
      1,
      Game::Command::Move{.units = {mine}, .targets = {QVector3D(9.0F, 0.0F, 9.0F)}});

  EXPECT_EQ(queue.pending(), 1U);
  auto* entity = match.session.world().get_entity(mine);
  ASSERT_NE(entity, nullptr);
  EXPECT_EQ(entity->get_component<Engine::Core::MovementComponent>(), nullptr);

  EXPECT_EQ(queue.drain(match.session.world(), 1), 1U);
  EXPECT_EQ(queue.pending(), 0U);
  EXPECT_NE(entity->get_component<Engine::Core::MovementComponent>(), nullptr);
}

TEST(CommandQueueTest, PreservesSubmissionOrderAcrossSources) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);

  std::vector<Source> executed;
  auto& queue = match.session.commands();
  queue.set_observer(
      [&executed](const Command& command) { executed.push_back(command.source); });

  queue.submit(Source::LocalPlayer, 1, Game::Command::Stop{.units = {mine}});
  queue.submit(Source::AI, 1, Game::Command::Stop{.units = {mine}});
  queue.submit(Source::Replay, 1, Game::Command::Stop{.units = {mine}});
  queue.drain(match.session.world(), 1);

  ASSERT_EQ(executed.size(), 3U);
  EXPECT_EQ(executed[0], Source::LocalPlayer);
  EXPECT_EQ(executed[1], Source::AI);
  EXPECT_EQ(executed[2], Source::Replay);
}

TEST(CommandQueueTest, ObserverSeesEveryAcceptedCommandForReplay) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);
  const EntityID theirs = match.spawn(2, 5.0F, 5.0F);

  std::vector<Command> recorded;
  auto& queue = match.session.commands();
  queue.set_observer(
      [&recorded](const Command& command) { recorded.push_back(command); });

  queue.submit(Source::LocalPlayer, 1, Game::Command::Stop{.units = {mine}});

  queue.submit(Source::LocalPlayer, 1, Game::Command::Stop{.units = {theirs}});
  queue.drain(match.session.world(), 1);

  ASSERT_EQ(recorded.size(), 1U);
  EXPECT_EQ(recorded.front().submitted_tick, 1U);
  EXPECT_EQ(queue.accepted_count(), 1U);
  EXPECT_EQ(queue.rejected_count(), 1U);
}

TEST(CommandQueueTest, ReportsWhyACommandWasThrownOut) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);
  const EntityID friendly = match.spawn(1, 1.0F, 1.0F);

  std::vector<Rejection> rejections;
  auto& queue = match.session.commands();
  queue.set_rejection_observer([&rejections](const Command&, Rejection reason) {
    rejections.push_back(reason);
  });

  queue.submit(
      Source::AI, 1, Game::Command::AttackTarget{.units = {mine}, .target = friendly});
  queue.drain(match.session.world(), 1);

  ASSERT_EQ(rejections.size(), 1U);
  EXPECT_EQ(rejections.front(), Rejection::FriendlyTarget);
}

TEST(CommandQueueTest, SubmittingDuringADrainDefersToTheNextTick) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);

  auto& queue = match.session.commands();
  bool resubmitted = false;
  queue.set_observer([&](const Command&) {
    if (!resubmitted) {
      resubmitted = true;
      queue.submit(Source::Script, 1, Game::Command::Stop{.units = {mine}});
    }
  });

  queue.submit(Source::LocalPlayer, 1, Game::Command::Stop{.units = {mine}});
  EXPECT_EQ(queue.drain(match.session.world(), 1), 1U);

  EXPECT_EQ(queue.pending(), 1U);
  EXPECT_EQ(queue.drain(match.session.world(), 2), 1U);
}

TEST(CommandQueueTest, DelayedCommandsApplyOnlyAtTheirAssignedTick) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);
  auto& queue = match.session.commands();
  queue.log().set_input_delay(2);
  ASSERT_TRUE(
      queue.submit(Source::LocalPlayer, 1, Game::Command::SetHold{.units = {mine}}));
  EXPECT_TRUE(queue.log().entries_at(1).empty());
  EXPECT_EQ(queue.drain(match.session.world(), 1), 0U);
  EXPECT_EQ(queue.drain(match.session.world(), 2), 0U);
  EXPECT_EQ(queue.drain(match.session.world(), 3), 1U);
  EXPECT_EQ(queue.pending(), 0U);
}

TEST(CommandSubmitTest, RoutesThroughTheSessionQueueWhenThereIsOne) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);

  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::Stop{.units = {mine}});

  EXPECT_EQ(match.session.commands().pending(), 1U);
}

TEST(CommandSubmitTest, AWorldWithNoSessionHasNoQueueToTakeAnOrder) {

  Engine::Core::World world;
  auto* entity = world.create_entity();
  entity->add_component<Engine::Core::TransformComponent>();
  auto* unit = entity->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 5.0F);
  unit->owner_id = 1;

  Game::Command::reset_unqueued_submissions();
  EXPECT_FALSE(Game::Command::submit(
      world,
      Source::Script,
      1,
      Game::Command::Move{.units = {entity->get_id()},
                          .targets = {QVector3D(4.0F, 0.0F, 4.0F)}}));

  EXPECT_EQ(entity->get_component<Engine::Core::MovementComponent>(), nullptr)
      << "an order reached the world without passing the queue";
  EXPECT_EQ(Game::Command::unqueued_submissions(), 1U);
  Game::Command::reset_unqueued_submissions();
}

TEST(CommandSubmitTest, NothingSkipsTheQueueUnlessAFixtureSaidSo) {
  EXPECT_FALSE(Game::Command::immediate_dispatch_allowed())
      << "immediate dispatch is a test seam and must be off unless a fixture opens it";
  {
    const Game::Command::ScopedImmediateDispatch open;
    EXPECT_TRUE(Game::Command::immediate_dispatch_allowed());
  }
  EXPECT_FALSE(Game::Command::immediate_dispatch_allowed())
      << "the seam outlived the scope that opened it";
}

TEST(CommandSubmitTest, SkippingTheQueueHasToBeAskedForByName) {

  Engine::Core::World world;
  auto* entity = world.create_entity();
  entity->add_component<Engine::Core::TransformComponent>();
  auto* unit = entity->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 5.0F);
  unit->owner_id = 1;

  EXPECT_TRUE(Game::Command::dispatch_immediately(
      world,
      Source::Script,
      1,
      Game::Command::Move{.units = {entity->get_id()},
                          .targets = {QVector3D(4.0F, 0.0F, 4.0F)}}));

  EXPECT_NE(entity->get_component<Engine::Core::MovementComponent>(), nullptr);
}

auto drain(Match& match) -> std::size_t {
  auto& clock = match.session.clock();
  clock.advance(clock.tick_seconds());
  EXPECT_TRUE(clock.consume_tick());
  return match.session.commands().drain(match.session.world(), clock.tick());
}

TEST(CommandPipelineTest, HealerSlotsAreSharedByTemplesAndCommandSources) {
  using Game::Command::Produce;
  using Game::Systems::ProductionResult;
  using Game::Systems::ProductionService;
  using Game::Systems::squads_fielded_or_training;
  using Game::Units::SpawnType;
  constexpr auto healer = Game::Units::TroopType::Healer;

  Match match;
  auto& world = match.session.world();
  auto factories = std::make_shared<Game::Units::UnitFactoryRegistry>();
  Game::Units::register_built_in_units(*factories);
  match.session.set_units(factories);
  auto add_temple = [&](int owner, float x) {
    const auto id = match.spawn_typed(owner, x, 0.0F, SpawnType::Temple);
    auto* production = world.emplace<Engine::Core::ProductionComponent>(id);
    production->max_units = production->manpower_available = 20;
    return id;
  };
  const auto temple = add_temple(1, 0.0F);
  const auto other_temple = add_temple(1, 12.0F);
  const auto ai_temple = add_temple(2, 24.0F);
  const auto other_ai_temple = add_temple(2, 36.0F);
  for (const int owner : {1, 2}) {
    for (const auto resource : Game::Systems::k_all_resource_types) {
      match.session.economy().set(owner, resource, 1000);
    }
  }

  const auto plan = ProductionService::plan_batch(world, temple, healer, 5);
  EXPECT_EQ(plan.count, 2);
  EXPECT_EQ(plan.limit, ProductionResult::TypeLimitReached);
  for (const auto& [source, owner, first, second] :
       {std::tuple{Source::LocalPlayer, 1, temple, other_temple},
        std::tuple{Source::AI, 2, ai_temple, other_ai_temple}}) {
    ASSERT_TRUE(Game::Command::submit(
        world,
        source,
        owner,
        Produce{.building = first, .product = healer, .count = 5}));
    ASSERT_TRUE(Game::Command::submit(
        world, source, owner, Produce{.building = second, .product = healer}));
  }
  EXPECT_EQ(drain(match), 4U);
  EXPECT_EQ(squads_fielded_or_training(world, 1, healer), 2);
  EXPECT_EQ(squads_fielded_or_training(world, 2, healer), 2);
  EXPECT_EQ(ProductionService::can_start_production(world, other_temple, healer),
            ProductionResult::TypeLimitReached);
  EXPECT_FALSE(
      world.try_get<Engine::Core::ProductionComponent>(other_temple)->in_progress);
  EXPECT_FALSE(
      world.try_get<Engine::Core::ProductionComponent>(other_ai_temple)->in_progress);

  Game::Units::SpawnParams scripted;
  scripted.player_id = 1;
  scripted.spawn_type = SpawnType::Healer;
  scripted.is_initial_spawn = true;
  EXPECT_EQ(factories->create(SpawnType::Healer, world, scripted), nullptr);

  ASSERT_TRUE(ProductionService::toggle_repeat(world, temple, healer));
  ASSERT_TRUE(Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Produce{.building = temple, .product = healer, .cancel = true}));
  EXPECT_EQ(drain(match), 1U);
  EXPECT_EQ(squads_fielded_or_training(world, 1, healer), 1);
  EXPECT_FALSE(world.try_get<Engine::Core::ProductionComponent>(temple)->repeat_active);
  EXPECT_EQ(ProductionService::start_production(world, other_temple, healer),
            ProductionResult::Success);

  Game::Systems::ProductionTasks::advance_unit_training(world, 60.0F);
  Game::Systems::ProductionTasks::advance_unit_training(world, 60.0F);
  std::vector<EntityID> player_healers;
  int ai_healers = 0;
  for (auto [id, unit] : world.view<Engine::Core::UnitComponent>()) {
    if (unit.spawn_type == SpawnType::Healer && unit.owner_id == 1) {
      player_healers.push_back(id);
    } else if (unit.spawn_type == SpawnType::Healer && unit.owner_id == 2) {
      ++ai_healers;
    }
  }
  ASSERT_EQ(player_healers.size(), 2U);
  EXPECT_EQ(ai_healers, 2);
  EXPECT_EQ(factories->create(SpawnType::Healer, world, scripted), nullptr);

  world.emplace<Engine::Core::PendingRemovalComponent>(player_healers.front());
  EXPECT_EQ(ProductionService::can_start_production(world, other_temple, healer),
            ProductionResult::Success);
  EXPECT_NE(factories->create(SpawnType::Healer, world, scripted), nullptr);
  EXPECT_EQ(ProductionService::can_start_production(world, other_temple, healer),
            ProductionResult::TypeLimitReached);
}

TEST(CommandPipelineTest, PhilosopherSlotsArePerPlayerAndIndependentOfHealers) {
  using Game::Command::Produce;
  using Game::Systems::ProductionResult;
  using Game::Systems::ProductionService;
  using Game::Systems::squads_fielded_or_training;
  using Game::Units::SpawnType;
  constexpr auto philosopher = Game::Units::TroopType::Philosopher;
  constexpr auto healer = Game::Units::TroopType::Healer;

  Match match;
  auto& world = match.session.world();
  auto factories = std::make_shared<Game::Units::UnitFactoryRegistry>();
  Game::Units::register_built_in_units(*factories);
  match.session.set_units(factories);
  auto add_temple = [&](int owner, float x) {
    const auto id = match.spawn_typed(owner, x, 0.0F, SpawnType::Temple);
    auto* production = world.emplace<Engine::Core::ProductionComponent>(id);
    production->max_units = production->manpower_available = 20;
    return id;
  };
  const auto temple = add_temple(1, 0.0F);
  const auto other = add_temple(1, 12.0F);
  const auto enemy = add_temple(2, 24.0F);
  for (const int owner : {1, 2}) {
    for (const auto resource : Game::Systems::k_all_resource_types) {
      match.session.economy().set(owner, resource, 1000);
    }
  }

  const auto barracks = match.spawn_typed(1, 36.0F, 0.0F, SpawnType::Barracks);
  EXPECT_EQ(ProductionService::can_start_production(world, barracks, philosopher),
            ProductionResult::WrongBuilding);
  EXPECT_EQ(ProductionService::plan_batch(world, temple, philosopher, 5).count, 2);
  EXPECT_EQ(ProductionService::start_production_batch(world, temple, healer, 2), 2);
  EXPECT_EQ(ProductionService::start_production_batch(world, temple, philosopher, 5),
            2);
  EXPECT_EQ(ProductionService::start_production_batch(world, enemy, philosopher, 5), 2);
  EXPECT_EQ(ProductionService::start_production(world, other, philosopher),
            ProductionResult::TypeLimitReached);
  Game::Units::SpawnParams scripted;
  scripted.player_id = 1;
  scripted.spawn_type = SpawnType::Philosopher;
  EXPECT_EQ(factories->create(SpawnType::Philosopher, world, scripted), nullptr);

  ASSERT_TRUE(ProductionService::toggle_repeat(world, other, philosopher));
  ProductionService::top_up_repeats(world);
  EXPECT_FALSE(world.try_get<Engine::Core::ProductionComponent>(other)->in_progress);
  ASSERT_TRUE(Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Produce{.building = temple, .product = philosopher, .cancel = true}));
  EXPECT_EQ(drain(match), 1U);
  EXPECT_EQ(squads_fielded_or_training(world, 1, healer), 2);
  EXPECT_EQ(squads_fielded_or_training(world, 1, philosopher), 1);
  ProductionService::top_up_repeats(world);
  EXPECT_EQ(squads_fielded_or_training(world, 1, philosopher), 2);
  EXPECT_TRUE(world.try_get<Engine::Core::ProductionComponent>(other)->in_progress);

  for (int i = 0; i < 3; ++i) {
    Game::Systems::ProductionTasks::advance_unit_training(world, 60.0F);
  }
  std::vector<EntityID> philosophers;
  for (auto [id, unit] : world.view<Engine::Core::UnitComponent>()) {
    if (unit.spawn_type == SpawnType::Philosopher && unit.owner_id == 1) {
      philosophers.push_back(id);
    }
  }
  ASSERT_EQ(philosophers.size(), 2U);
  EXPECT_EQ(squads_fielded_or_training(world, 2, philosopher), 2);
  EXPECT_EQ(factories->create(SpawnType::Philosopher, world, scripted), nullptr);
  world.emplace<Engine::Core::PendingRemovalComponent>(philosophers.front());
  EXPECT_EQ(ProductionService::start_production(world, other, philosopher),
            ProductionResult::Success);
  EXPECT_EQ(squads_fielded_or_training(world, 1, philosopher), 2);
}

TEST(CommandPipelineTest, TradeBuysThroughTheOwnersMarketplace) {
  Match match;
  auto* market = match.session.world().create_entity();
  market->add_component<Engine::Core::TransformComponent>();
  market->add_component<Engine::Core::BuildingComponent>();
  auto* unit = market->add_component<Engine::Core::UnitComponent>(100, 100, 0.0F, 0.0F);
  unit->owner_id = 1;
  unit->spawn_type = Game::Units::SpawnType::Marketplace;

  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Gold, 100);
  const int wood_before = economy.get(1, Game::Systems::ResourceType::Wood);

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::Trade{.resource = Game::Systems::ResourceType::Wood,
                           .direction = Game::Command::TradeDirection::Buy});
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), wood_before);

  EXPECT_EQ(drain(match), 1U);
  EXPECT_GT(economy.get(1, Game::Systems::ResourceType::Wood), wood_before);
  EXPECT_LT(economy.get(1, Game::Systems::ResourceType::Gold), 100);
}

TEST(CommandPipelineTest, TradeWithoutAMarketplaceChangesNothing) {
  Match match;
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Gold, 100);

  Game::Command::submit(
      match.session.world(),
      Source::AI,
      1,
      Game::Command::Trade{.resource = Game::Systems::ResourceType::Wood,
                           .direction = Game::Command::TradeDirection::Buy});
  drain(match);

  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Gold), 100);
}

TEST(CommandPipelineTest, CommanderAbilityIsRejectedForAUnitWithoutACommand) {
  Match match;
  const EntityID soldier = match.spawn(1, 0.0F, 0.0F);

  const Command command{
      .source = Source::LocalPlayer,
      .owner_id = 1,
      .payload = Game::Command::UseCommanderAbility{
          .commander = soldier, .ability = Game::Command::CommanderAbility::Rally}};

  EXPECT_FALSE(Game::Command::validate(match.session.world(), command).accepted());
}

TEST(CommandPipelineTest, RallyOrderRaisesTheCommandersRallyRequest) {
  Match match;
  const EntityID commander = match.spawn(1, 0.0F, 0.0F);
  auto* commander_data = match.session.world()
                             .get_entity(commander)
                             ->add_component<Engine::Core::CommanderComponent>();

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::UseCommanderAbility{
          .commander = commander, .ability = Game::Command::CommanderAbility::Rally});
  EXPECT_FALSE(commander_data->rally_requested);

  drain(match);
  EXPECT_TRUE(commander_data->rally_requested);
}

TEST(CommandPipelineTest, FormationModeTogglesOnlyTheIssuersUnits) {
  Match match;
  const EntityID mine = match.spawn(1, 0.0F, 0.0F);
  const EntityID theirs = match.spawn(2, 3.0F, 3.0F);
  auto& world = match.session.world();
  world.get_entity(mine)->add_component<Engine::Core::FormationModeComponent>();
  world.get_entity(theirs)->add_component<Engine::Core::FormationModeComponent>();

  Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Game::Command::SetFormationMode{.units = {mine, theirs}, .active = true});
  drain(match);

  EXPECT_TRUE(world.get_entity(mine)
                  ->get_component<Engine::Core::FormationModeComponent>()
                  ->active);
  EXPECT_FALSE(world.get_entity(theirs)
                   ->get_component<Engine::Core::FormationModeComponent>()
                   ->active);

  Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Game::Command::SetFormationMode{.units = {mine}, .active = false});
  drain(match);
  EXPECT_FALSE(world.get_entity(mine)
                   ->get_component<Engine::Core::FormationModeComponent>()
                   ->active);
}

auto spawn_builder(Match& match, int owner_id)
    -> std::pair<EntityID, Engine::Core::BuilderProductionComponent*> {
  const EntityID id = match.spawn(owner_id, 0.0F, 0.0F);
  auto* entity = match.session.world().get_entity(id);
  entity->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Builder;
  entity->add_component<Engine::Core::MovementComponent>();
  return {id, entity->add_component<Engine::Core::BuilderProductionComponent>()};
}

TEST(CommandPipelineTest, StartConstructionAssignsTheCrewAndChargesOnce) {
  Match match;
  auto [first, first_builder] = spawn_builder(match, 1);
  auto [second, second_builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 100);
  economy.add(1, Game::Systems::ResourceType::Stone, 100);

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::StartConstruction{.units = {first, second},
                                       .construction_type = "defense_tower",
                                       .site = QVector3D(8.0F, 0.0F, 8.0F),
                                       .rotation_y = 0.5F});
  drain(match);

  EXPECT_TRUE(first_builder->has_construction_site);
  EXPECT_TRUE(second_builder->has_construction_site);
  EXPECT_EQ(first_builder->product_type, "defense_tower");
  EXPECT_FLOAT_EQ(first_builder->construction_site_x, 8.0F);
  EXPECT_FLOAT_EQ(first_builder->construction_site_rotation_y, 0.5F);
  EXPECT_GT(first_builder->build_time, 0.0F);
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), 65);
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Stone), 65);
}

TEST(CommandPipelineTest, WorkOrdersCallACrewOffItsPatrol) {
  Match match;
  auto& world = match.session.world();
  match.session.economy().add(1, Game::Systems::ResourceType::Wood, 500);
  match.session.economy().add(1, Game::Systems::ResourceType::Stone, 500);
  const auto patrolling_builder = [&] {
    const EntityID id = spawn_builder(match, 1).first;
    Game::Command::submit(
        world,
        Source::LocalPlayer,
        1,
        Game::Command::Patrol{.units = {id},
                              .first_waypoint = QVector3D(-6.0F, 0.0F, 0.0F),
                              .second_waypoint = QVector3D(6.0F, 0.0F, 0.0F)});
    drain(match);
    const auto* patrol = world.try_get<Engine::Core::PatrolComponent>(id);
    EXPECT_TRUE(patrol != nullptr && patrol->patrolling);
    return id;
  };
  const auto still_patrols = [&](EntityID id) {
    return world.try_get<Engine::Core::PatrolComponent>(id)->patrolling;
  };
  const EntityID mason = patrolling_builder();
  const EntityID waller = patrolling_builder();
  const EntityID gatherer = patrolling_builder();

  Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Game::Command::StartConstruction{.units = {mason},
                                       .construction_type = "defense_tower",
                                       .site = QVector3D(12.0F, 0.0F, 12.0F)});
  Game::Command::submit(world,
                        Source::LocalPlayer,
                        1,
                        Game::Command::PlaceWallPlan{.units = {waller},
                                                     .anchor_x = 4,
                                                     .anchor_z = 4,
                                                     .target_x = 12,
                                                     .target_z = 4});
  Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Game::Command::SetAutoGather{.units = {gatherer}, .active = true});
  drain(match);

  EXPECT_FALSE(still_patrols(mason));
  EXPECT_FALSE(still_patrols(waller));
  EXPECT_FALSE(still_patrols(gatherer));
}

TEST(CommandPipelineTest, StartConstructionRefusesWhatTheIssuerCannotAfford) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  match.session.economy().add(1, Game::Systems::ResourceType::Wood, 5);

  Game::Command::submit(
      match.session.world(),
      Source::AI,
      1,
      Game::Command::StartConstruction{.units = {builder_id},
                                       .construction_type = "defense_tower",
                                       .site = QVector3D(8.0F, 0.0F, 8.0F)});
  drain(match);

  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_EQ(match.session.economy().get(1, Game::Systems::ResourceType::Wood), 5);
}

TEST(CommandPipelineTest, SiegeOrdersRequireEnoughDistinctLivingOwnedBuilders) {
  using Game::Systems::ResourceType;
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  auto [foreign_id, foreign] = spawn_builder(match, 2);
  auto& world = match.session.world();
  auto* unit = world.try_get<Engine::Core::UnitComponent>(builder_id);
  unit->squad_strength = 4;
  unit->health = 50;
  auto& economy = match.session.economy();
  economy.set(1, ResourceType::Wood, 150);
  economy.set(1, ResourceType::Iron, 60);
  const auto order =
      Game::Command::StartConstruction{.units = {builder_id, builder_id, foreign_id},
                                       .construction_type = "ballista",
                                       .site = QVector3D(8.0F, 0.0F, 8.0F)};
  auto result = Game::Command::validate(
      world, {.source = Source::LocalPlayer, .owner_id = 1, .payload = order});
  EXPECT_EQ(result.rejection, Rejection::InsufficientSiegeCrew);

  Game::Command::submit(world, Source::LocalPlayer, 1, order);
  drain(match);
  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_FALSE(foreign->has_construction_site);
  EXPECT_EQ(economy.get(1, ResourceType::Wood), 150);
  EXPECT_EQ(economy.get(1, ResourceType::Iron), 60);
}

TEST(CommandPipelineTest, StartHarvestNeedsAResourceTheTerrainKnows) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::StartHarvest{.units = {builder_id},
                                  .construction_type = "cut_tree",
                                  .resource_target = 4242,
                                  .site = QVector3D(2.0F, 0.0F, 2.0F)});
  drain(match);

  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_FALSE(builder->has_task_target);
  EXPECT_FALSE(match.session.terrain().is_world_prop_reserved(4242));
}

auto spawn_structure(Match& match,
                     int owner_id,
                     Game::Units::SpawnType type,
                     int health) -> EntityID {
  const EntityID id = match.spawn(owner_id, 20.0F, 20.0F);
  auto* entity = match.session.world().get_entity(id);
  entity->add_component<Engine::Core::BuildingComponent>();
  auto* unit = entity->get_component<Engine::Core::UnitComponent>();
  unit->spawn_type = type;
  unit->health = health;
  return id;
}

TEST(CommandPipelineTest, RepairPutsTheCrewOnTheStructure) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  const EntityID tower =
      spawn_structure(match, 1, Game::Units::SpawnType::DefenseTower, 40);

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::RepairStructure{.units = {builder_id}, .structure = tower});
  drain(match);

  EXPECT_TRUE(builder->has_construction_site);
  EXPECT_EQ(builder->structure_task_entity_id, tower);
  EXPECT_EQ(builder->product_type,
            std::string(Game::Systems::k_builder_product_repair));
}

TEST(CommandPipelineTest, RepairPutsTheCrewOnADamagedSiegeEngine) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  const EntityID ram = match.spawn(1, 20.0F, 20.0F);
  auto* unit = match.session.world()
                   .get_entity(ram)
                   ->get_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Ram;
  unit->health = 40;

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::RepairStructure{.units = {builder_id}, .structure = ram});
  drain(match);

  EXPECT_TRUE(builder->has_construction_site);
  EXPECT_EQ(builder->structure_task_entity_id, ram);
}

TEST(CommandPipelineTest, RepairIsRefusedOnAWoundedSoldier) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  const EntityID soldier = match.spawn(1, 20.0F, 20.0F);
  auto* unit = match.session.world()
                   .get_entity(soldier)
                   ->get_component<Engine::Core::UnitComponent>();
  unit->spawn_type = Game::Units::SpawnType::Swordsman;
  unit->health = 40;

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::RepairStructure{.units = {builder_id}, .structure = soldier});
  drain(match);

  EXPECT_FALSE(builder->has_construction_site) << "builders do not mend men";
}

TEST(CommandPipelineTest, RepairIsRefusedOnSomeoneElsesStructure) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  const EntityID tower =
      spawn_structure(match, 2, Game::Units::SpawnType::DefenseTower, 40);

  const Command command{.source = Source::LocalPlayer,
                        .owner_id = 1,
                        .payload = Game::Command::RepairStructure{.units = {builder_id},
                                                                  .structure = tower}};
  EXPECT_EQ(Game::Command::validate(match.session.world(), command).rejection,
            Rejection::NotOwnedBuilding);
}

TEST(CommandPipelineTest, DeliveryFillsASmallBarracksUpToItsManpowerCeiling) {
  Match match;
  auto& world = match.session.world();
  const EntityID barracks =
      spawn_structure(match, 1, Game::Units::SpawnType::Barracks, 100);
  auto* production =
      world.get_entity(barracks)->add_component<Engine::Core::ProductionComponent>();
  production->max_units = 6;
  production->manpower_ceiling = 44;
  production->manpower_available = 6;

  const EntityID civilian = match.spawn(1, 0.0F, 0.0F);
  world.get_entity(civilian)->get_component<Engine::Core::UnitComponent>()->spawn_type =
      Game::Units::SpawnType::Civilian;

  Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Game::Command::DeliverCivilians{.units = {civilian}, .barracks = barracks});
  drain(match);

  EXPECT_NE(world.get_entity(civilian)
                ->get_component<Engine::Core::CivilianDeliveryComponent>(),
            nullptr)
      << "a hall authored for six could never take the men its dearest recruit costs";
}

TEST(CommandPipelineTest, DeliverySendsOnlyAsManyCiviliansAsTheBarracksCanTake) {
  Match match;
  auto& world = match.session.world();
  const EntityID barracks =
      spawn_structure(match, 1, Game::Units::SpawnType::Barracks, 100);
  auto* production =
      world.get_entity(barracks)->add_component<Engine::Core::ProductionComponent>();
  production->max_units = 100;
  production->manpower_available =
      100 - Game::Systems::k_civilian_delivery_reserve_grant;

  std::vector<EntityID> civilians;
  for (int i = 0; i < 3; ++i) {
    const EntityID id = match.spawn(1, float(i), 0.0F);
    world.get_entity(id)->get_component<Engine::Core::UnitComponent>()->spawn_type =
        Game::Units::SpawnType::Civilian;
    civilians.push_back(id);
  }

  Game::Command::submit(
      world,
      Source::LocalPlayer,
      1,
      Game::Command::DeliverCivilians{.units = civilians, .barracks = barracks});
  drain(match);

  int carrying = 0;
  for (const EntityID id : civilians) {
    if (const auto* delivery =
            world.get_entity(id)
                ->get_component<Engine::Core::CivilianDeliveryComponent>();
        delivery != nullptr && delivery->target_barracks_id == barracks) {
      ++carrying;
    }
  }
  EXPECT_EQ(carrying, 1);
}

TEST(CommandPipelineTest, WallPlanRaisesSitesChargesWoodAndSeatsTheCrew) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 500);

  const auto plan = Game::Systems::WallPlanService::plan(
      match.session.world(),
      Game::Systems::WallPlanRequest{
          .owner_id = 1, .anchor = {4, 4}, .target = {12, 4}});
  ASSERT_GT(plan.valid_count, 0);

  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::PlaceWallPlan{.units = {builder_id},
                                                     .anchor_x = 4,
                                                     .anchor_z = 4,
                                                     .target_x = 12,
                                                     .target_z = 4});
  EXPECT_TRUE(match.session.world()
                  .collect_entities_with<Engine::Core::WallConstructionSiteComponent>()
                  .empty());
  drain(match);

  EXPECT_EQ(
      static_cast<int>(
          match.session.world()
              .collect_entities_with<Engine::Core::WallConstructionSiteComponent>()
              .size()),
      plan.valid_count);
  EXPECT_TRUE(builder->has_construction_site);
  EXPECT_EQ(builder->product_type, "wall_segment");
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), 500 - plan.wood_cost());
}

auto wall_site_count(Match& match) -> int {
  return static_cast<int>(
      match.session.world()
          .collect_entities_with<Engine::Core::WallConstructionSiteComponent>()
          .size());
}

auto order_wall(Match& match, std::vector<EntityID> crew, int grid_z) -> int {
  const auto plan = Game::Systems::WallPlanService::plan(
      match.session.world(),
      Game::Systems::WallPlanRequest{
          .owner_id = 1, .anchor = {4, grid_z}, .target = {12, grid_z}});
  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::PlaceWallPlan{.units = std::move(crew),
                                                     .anchor_x = 4,
                                                     .anchor_z = grid_z,
                                                     .target_x = 12,
                                                     .target_z = grid_z});
  drain(match);
  return plan.valid_count;
}

TEST(CommandPipelineTest, StopCallsOffAStructureAndRefundsIt) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 500);
  economy.add(1, Game::Systems::ResourceType::Stone, 500);
  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::StartConstruction{.units = {builder_id},
                                       .construction_type = "home",
                                       .site = QVector3D(8.0F, 0.0F, 8.0F)});
  drain(match);
  ASSERT_TRUE(builder->has_construction_site);
  ASSERT_LT(economy.get(1, Game::Systems::ResourceType::Wood), 500);

  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::Stop{.units = {builder_id}});
  drain(match);

  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_TRUE(builder->product_type.empty());
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), 500);
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Stone), 500);
}

TEST(CommandPipelineTest, APlayerMoveCallsOffTheBuildJob) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 500);
  economy.add(1, Game::Systems::ResourceType::Stone, 500);
  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::StartConstruction{.units = {builder_id},
                                       .construction_type = "home",
                                       .site = QVector3D(8.0F, 0.0F, 8.0F)});
  drain(match);

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::Move{.units = {builder_id},
                          .targets = {QVector3D(-6.0F, 0.0F, -6.0F)}});
  drain(match);

  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), 500);
}

TEST(CommandPipelineTest, StopTakesDownAnUnbuiltWallAndReturnsItsWood) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 500);
  const int pieces = order_wall(match, {builder_id}, 4);
  ASSERT_GT(pieces, 1);
  ASSERT_EQ(wall_site_count(match), pieces);

  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::Stop{.units = {builder_id}});
  drain(match);

  EXPECT_EQ(wall_site_count(match), 0);
  EXPECT_TRUE(builder->queued_construction_site_ids.empty());
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), 500);
}

TEST(CommandPipelineTest, StoppingOneOfTwoWallersPassesItsPiecesOn) {
  Match match;
  auto [first, first_builder] = spawn_builder(match, 1);
  auto [second, second_builder] = spawn_builder(match, 1);
  auto& economy = match.session.economy();
  economy.add(1, Game::Systems::ResourceType::Wood, 500);
  const int pieces = order_wall(match, {first, second}, 4);
  const int wood_after_order = economy.get(1, Game::Systems::ResourceType::Wood);

  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::Stop{.units = {first}});
  drain(match);

  EXPECT_EQ(wall_site_count(match), pieces);
  EXPECT_FALSE(first_builder->has_construction_site);
  EXPECT_EQ(static_cast<int>(second_builder->queued_construction_site_ids.size()),
            pieces - 1);
  EXPECT_EQ(economy.get(1, Game::Systems::ResourceType::Wood), wood_after_order);
}

TEST(CommandPipelineTest, ASecondWallQueuesBehindTheFirst) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 1);
  match.session.economy().add(1, Game::Systems::ResourceType::Wood, 500);
  const int first = order_wall(match, {builder_id}, 4);
  const auto working_on = builder->construction_site_entity_id;
  const int second = order_wall(match, {builder_id}, 12);

  EXPECT_EQ(wall_site_count(match), first + second);
  EXPECT_EQ(builder->construction_site_entity_id, working_on);
  EXPECT_EQ(static_cast<int>(builder->queued_construction_site_ids.size()),
            first + second - 1);
}

TEST(WallChainTest, ACorneredRunTurnsOnceAndStartsOnTheChosenAxis) {
  using Game::Systems::WallCorner;
  using Game::Systems::WallNetworkService;
  const auto x_first =
      WallNetworkService::build_chain({0, 0}, {6, 4}, WallCorner::XFirst);
  const auto z_first =
      WallNetworkService::build_chain({0, 0}, {6, 4}, WallCorner::ZFirst);
  ASSERT_EQ(x_first.size(), 6U);
  ASSERT_EQ(z_first.size(), 6U);
  EXPECT_EQ(x_first[3].x, 6);
  EXPECT_EQ(x_first[3].z, 0);
  EXPECT_EQ(z_first[2].x, 0);
  EXPECT_EQ(z_first[2].z, 4);
  EXPECT_EQ(x_first.back().x, 6);
  EXPECT_EQ(x_first.back().z, 4);
  EXPECT_EQ(
      WallNetworkService::build_chain({0, 0}, {6, 4}, WallCorner::Straight).size(), 4U);
}

TEST(CommandPipelineTest, WallPlanFromSomeoneElsesBuilderIsIgnored) {
  Match match;
  auto [builder_id, builder] = spawn_builder(match, 2);
  match.session.economy().add(1, Game::Systems::ResourceType::Wood, 500);

  Game::Command::submit(match.session.world(),
                        Source::LocalPlayer,
                        1,
                        Game::Command::PlaceWallPlan{.units = {builder_id},
                                                     .anchor_x = 4,
                                                     .anchor_z = 4,
                                                     .target_x = 12,
                                                     .target_z = 4});
  drain(match);

  EXPECT_TRUE(match.session.world()
                  .collect_entities_with<Engine::Core::WallConstructionSiteComponent>()
                  .empty());
  EXPECT_FALSE(builder->has_construction_site);
  EXPECT_EQ(match.session.economy().get(1, Game::Systems::ResourceType::Wood), 500);
}

TEST(CommandPipelineTest, PlaceBuildingRefusesAUnitTypeThatIsNotAStructure) {
  Match match;
  match.session.economy().add(1, Game::Systems::ResourceType::Wood, 500);
  const auto before =
      match.session.world().collect_entities_with<Engine::Core::UnitComponent>().size();

  Game::Command::submit(
      match.session.world(),
      Source::LocalPlayer,
      1,
      Game::Command::PlaceBuilding{.building_type = "archer",
                                   .position = QVector3D(3.0F, 0.0F, 3.0F)});
  drain(match);

  EXPECT_EQ(
      match.session.world().collect_entities_with<Engine::Core::UnitComponent>().size(),
      before);
  EXPECT_EQ(Game::Systems::StructurePlacementService::ruling(
                match.session.world(), 1, "archer", QVector3D(3.0F, 0.0F, 3.0F)),
            Game::Systems::PlacementRuling::UnknownStructure);
}

TEST(CommandPipelineTest, TwoHomesCannotBeRaisedOnTopOfEachOther) {
  Match match;
  auto& collision = match.session.building_collision();
  const auto footprint =
      Game::Systems::BuildingCollisionRegistry::get_building_size(std::string("home"));
  collision.register_building(
      match.spawn(1, 20.0F, 20.0F), std::string("home"), 20.0F, 20.0F, 1, footprint);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 20.0F, 20.0F),
            Game::Systems::GroundVerdict::Occupied);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(),
                                         "home",
                                         20.0F + footprint.width + 3.0F,
                                         20.0F + footprint.depth + 3.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a home clear of its neighbour's footprint is a legal site";
}

TEST(CommandPipelineTest, AWoodcutterDoesNotReserveGroundForABuilding) {
  Match match;
  auto [woodcutter, cutting] = spawn_builder(match, 1);
  static_cast<void>(woodcutter);
  cutting->product_type = std::string(Game::Systems::k_builder_product_cut_tree);
  cutting->has_construction_site = true;
  cutting->construction_site_x = 10.0F;
  cutting->construction_site_z = 10.0F;
  cutting->has_task_target = true;
  cutting->task_target_id = 77U;

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 10.0F, 10.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a worker cutting a tree is not a building site standing in the way";

  auto [mason, raising] = spawn_builder(match, 1);
  static_cast<void>(mason);
  raising->product_type = std::string("home");
  raising->has_construction_site = true;
  raising->construction_site_x = 30.0F;
  raising->construction_site_z = 30.0F;

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 32.0F, 30.0F),
            Game::Systems::GroundVerdict::Occupied)
      << "a home already going up next door still holds its ground";
}

TEST(CommandPipelineTest, NothingIsBuiltOnTheRiver) {
  Match match;
  match.session.terrain().restore_from_serialized(
      64,
      64,
      1.0F,
      std::vector<float>(64U * 64U, 0.0F),
      std::vector<Game::Map::TerrainType>(64U * 64U, Game::Map::TerrainType::Flat),
      {Game::Map::RiverSegment{
          QVector3D(-30.0F, 0.0F, 0.0F), QVector3D(30.0F, 0.0F, 0.0F), 8.0F}},
      {},
      {},
      bare_biome());

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, 0.0F),
            Game::Systems::GroundVerdict::Water)
      << "the middle of a river is not a building site";

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, 22.0F),
            Game::Systems::GroundVerdict::Clear)
      << "dry ground well back from the bank still is";
}

TEST(CommandPipelineTest, NothingIsRaisedOnTheFlankOfAHill) {
  Match match;

  constexpr int k_side = 64;
  std::vector<float> heights(static_cast<std::size_t>(k_side) * k_side, 0.0F);
  for (int gz = 0; gz < k_side; ++gz) {
    for (int gx = 0; gx < k_side; ++gx) {

      const float world_x = static_cast<float>(gx) - (k_side * 0.5F - 0.5F);
      const float world_z = static_cast<float>(gz) - (k_side * 0.5F - 0.5F);
      const float distance = std::hypot(world_x - 12.0F, world_z - 12.0F);
      heights[static_cast<std::size_t>(gz * k_side + gx)] =
          std::max(0.0F, 4.0F - (distance * 0.4F));
    }
  }

  match.session.terrain().restore_from_serialized(
      k_side,
      k_side,
      1.0F,
      heights,
      std::vector<Game::Map::TerrainType>(static_cast<std::size_t>(k_side) * k_side,
                                          Game::Map::TerrainType::Flat),
      {},
      {},
      {},
      bare_biome());

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 6.0F, 6.0F),
            Game::Systems::GroundVerdict::Uneven)
      << "the flank of a hill is not a building site";

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", -20.0F, -20.0F),
            Game::Systems::GroundVerdict::Clear)
      << "the flat ground away from it still is";
}

TEST(CommandPipelineTest, NothingIsRaisedOnTopOfATree) {
  Match match;
  auto& terrain = match.session.terrain();
  terrain.restore_from_serialized(
      64,
      64,
      1.0F,
      std::vector<float>(64U * 64U, 0.0F),
      std::vector<Game::Map::TerrainType>(64U * 64U, Game::Map::TerrainType::Flat),
      {},
      {},
      {},
      bare_biome());
  Game::Map::WorldProp tree;
  tree.type = Game::Map::WorldProp::Type::PineTree;
  tree.scale = 1.0F;
  terrain.add_world_prop_at_world(tree, 10.0F, 10.0F);
  Game::Map::WorldProp boulder;
  boulder.type = Game::Map::WorldProp::Type::Boulder;
  boulder.scale = 1.0F;
  terrain.add_world_prop_at_world(boulder, -10.0F, -10.0F);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 10.0F, 10.0F),
            Game::Systems::GroundVerdict::Impassable)
      << "a tree is not felled to make room for a home";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", -10.0F, -10.0F),
            Game::Systems::GroundVerdict::Impassable)
      << "a boulder is in the way just the same";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 10.0F, -10.0F),
            Game::Systems::GroundVerdict::Clear);
}

TEST(CommandPipelineTest, AFarmIsKeptOffByTreesUnderItNotByTreesAtItsCorners) {
  Match match;
  auto& terrain = match.session.terrain();
  terrain.restore_from_serialized(
      96,
      96,
      1.0F,
      std::vector<float>(96U * 96U, 0.0F),
      std::vector<Game::Map::TerrainType>(96U * 96U, Game::Map::TerrainType::Flat),
      {},
      {},
      {},
      bare_biome());

  Game::Map::WorldProp tree;
  tree.type = Game::Map::WorldProp::Type::PineTree;
  tree.scale = 1.0F;
  terrain.add_world_prop_at_world(tree, 8.6F, 8.6F);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "farm", 0.0F, 0.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a tree beyond the corner of the field refused the farm";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "farm", 4.0F, 4.0F),
            Game::Systems::GroundVerdict::Impassable)
      << "a tree inside the field did not refuse the farm";

  EXPECT_EQ(
      Game::Systems::assess_ground(match.session.world(), "farm", 0.0F, 0.0F, 0, 10.0F),
      Game::Systems::GroundVerdict::Clear);

  auto const site = Game::Systems::find_clear_site(
      match.session.world(), "farm", QVector3D(4.0F, 0.0F, 4.0F), 8.0F);
  ASSERT_TRUE(site.has_value()) << "no legal field within 8 m of a refused spot";
  EXPECT_EQ(
      Game::Systems::assess_ground(match.session.world(), "farm", site->x(), site->z()),
      Game::Systems::GroundVerdict::Clear);
}

TEST(CommandPipelineTest, ABuildingMayNotCloseThePassItStandsIn) {
  Match match;

  // A mountain ridge across the whole map with one gap in it, so the fields on
  // either side meet only through the gap.
  constexpr int k_side = 96;
  const auto terrain = [&](const auto& mountain) {
    std::vector<Game::Map::TerrainType> types(static_cast<std::size_t>(k_side) * k_side,
                                              Game::Map::TerrainType::Flat);
    for (int gz = 0; gz < k_side; ++gz) {
      for (int gx = 0; gx < k_side; ++gx) {
        const float world_x = static_cast<float>(gx) - (k_side * 0.5F - 0.5F);
        const float world_z = static_cast<float>(gz) - (k_side * 0.5F - 0.5F);
        if (mountain(world_x, world_z)) {
          types[static_cast<std::size_t>(gz * k_side + gx)] =
              Game::Map::TerrainType::Mountain;
        }
      }
    }
    match.session.terrain().restore_from_serialized(
        k_side,
        k_side,
        1.0F,
        std::vector<float>(static_cast<std::size_t>(k_side) * k_side, 0.0F),
        types,
        {},
        {},
        {},
        bare_biome());
    Game::Systems::NavGrid::initialize(k_side, k_side);
  };
  const auto ridge_with_gap = [&](float gap_half_width) {
    terrain([gap_half_width](float x, float z) {
      return std::abs(z) <= 6.0F && std::abs(x) > gap_half_width;
    });
  };

  ridge_with_gap(3.0F);
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, 0.0F),
            Game::Systems::GroundVerdict::BlocksPassage)
      << "a home filling the only gap in the ridge was allowed to seal it";
  EXPECT_EQ(Game::Systems::StructurePlacementService::ruling_for(
                Game::Systems::GroundVerdict::BlocksPassage),
            Game::Systems::PlacementRuling::BlocksPassage);
  EXPECT_NE(
      Game::Systems::assess_ground(match.session.world(), "wall_segment", 0.0F, 0.0F),
      Game::Systems::GroundVerdict::BlocksPassage)
      << "closing a pass is what a wall is for";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, 20.0F),
            Game::Systems::GroundVerdict::Clear)
      << "open field beyond the ridge is still fine to build on";

  ridge_with_gap(6.0F);
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", -3.0F, 0.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a home against one side of a wider gap leaves a lane and should stand";

  // A small walled yard opening south; closing its mouth strands nothing.
  terrain([](float x, float z) {
    const bool in_wall = std::abs(x) <= 9.0F && z >= -3.0F && z <= 15.0F;
    const bool in_yard = std::abs(x) <= 3.0F && z <= 12.0F;
    return in_wall && !in_yard;
  });
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, -1.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a home may close off a small yard; only open country counts as a pass";
}

TEST(CommandPipelineTest, HillSlopesRefuseBuildingsButTheCrownDoesNot) {
  Match match;

  constexpr int k_side = 64;
  const auto index = [](int gx, int gz) {
    return static_cast<std::size_t>(gz * k_side + gx);
  };
  std::vector<float> heights(static_cast<std::size_t>(k_side) * k_side, 0.0F);
  std::vector<Game::Map::TerrainType> types(heights.size(),
                                            Game::Map::TerrainType::Flat);
  Game::Map::HillNavigation hills;
  hills.walkable.assign(heights.size(), 1U);
  hills.entrances.assign(heights.size(), 0U);
  constexpr int k_centre = k_side / 2;
  for (int gz = 0; gz < k_side; ++gz) {
    for (int gx = 0; gx < k_side; ++gx) {
      const int ring = std::max(std::abs(gx - k_centre), std::abs(gz - k_centre));
      if (ring > 12) {
        continue;
      }
      types[index(gx, gz)] = Game::Map::TerrainType::Hill;
      heights[index(gx, gz)] = 3.0F;

      hills.walkable[index(gx, gz)] = ring <= 8 ? 1U : 0U;
    }
  }
  match.session.terrain().restore_from_serialized(k_side,
                                                  k_side,
                                                  1.0F,
                                                  heights,
                                                  types,
                                                  {},
                                                  {},
                                                  {},
                                                  bare_biome(),
                                                  {},
                                                  {},
                                                  {},
                                                  hills);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 0.0F, 0.0F),
            Game::Systems::GroundVerdict::Clear)
      << "the level crown of a hill is a building site";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 10.0F, 0.0F),
            Game::Systems::GroundVerdict::Uneven)
      << "its slope is not, however level the heights look";
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(), "home", 24.0F, 24.0F),
            Game::Systems::GroundVerdict::Clear);
}

TEST(CommandPipelineTest, PlacementRulingHonoursTheFacing) {
  Match match;
  auto& collision = match.session.building_collision();
  const auto footprint = Game::Systems::BuildingCollisionRegistry::get_building_size(
      std::string("temple"));
  ASSERT_GT(footprint.width, footprint.depth + 1.0F)
      << "this test needs an oblong footprint to tell the facings apart";

  const float wall_z = 20.0F + (footprint.depth * 0.5F) + 1.5F;
  collision.register_building(match.spawn(1, 20.0F, wall_z),
                              std::string("wall_segment"),
                              20.0F,
                              wall_z,
                              1,
                              0.0F);

  EXPECT_EQ(Game::Systems::StructurePlacementService::ground_ruling(
                match.session.world(), "temple", 20.0F, 20.0F, 0.0F),
            Game::Systems::PlacementRuling::Ok)
      << "facing along x the short side stays clear of the wall";
  EXPECT_EQ(Game::Systems::StructurePlacementService::ground_ruling(
                match.session.world(), "temple", 20.0F, 20.0F, 90.0F),
            Game::Systems::PlacementRuling::BlockedByStructure)
      << "turned a quarter, the long side runs into it";
}

TEST(CommandPipelineTest, TowersAndWallsChainButDoNotStack) {
  Match match;
  auto& collision = match.session.building_collision();
  collision.register_building(
      match.spawn(1, 20.0F, 20.0F), std::string("wall_segment"), 20.0F, 20.0F, 1, 0.0F);

  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(),
                                         "defense_tower",
                                         20.0F + Game::Systems::k_wall_link_spacing,
                                         20.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a tower on the next socket joins the wall";
  EXPECT_EQ(Game::Systems::assess_ground(
                match.session.world(), "defense_tower", 20.5F, 20.0F),
            Game::Systems::GroundVerdict::Occupied)
      << "a tower cannot be raised on the link itself";

  collision.register_building(match.spawn(1, 40.0F, 40.0F),
                              std::string("defense_tower"),
                              40.0F,
                              40.0F,
                              1,
                              0.0F);
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(),
                                         "wall_segment",
                                         40.0F + Game::Systems::k_wall_link_spacing,
                                         40.0F),
            Game::Systems::GroundVerdict::Clear)
      << "a wall link on the next socket joins the tower";
  EXPECT_EQ(Game::Systems::assess_ground(
                match.session.world(), "defense_tower", 41.0F, 40.0F),
            Game::Systems::GroundVerdict::Occupied)
      << "two towers still cannot share ground";
}

} // namespace

TEST(CommandPipelineTest, WallLinksChainTwoMetresApartAlongAnyBearing) {
  Match match;
  auto& collision = match.session.building_collision();
  constexpr float k_yaw = 45.0F;
  collision.register_building(match.spawn(1, 20.0F, 20.0F),
                              std::string("wall_segment"),
                              20.0F,
                              20.0F,
                              1,
                              k_yaw);

  const float along = Game::Systems::k_wall_link_spacing * 0.70710678F;
  EXPECT_EQ(Game::Systems::assess_ground(match.session.world(),
                                         "wall_segment",
                                         20.0F + along,
                                         20.0F - along,
                                         0,
                                         k_yaw),
            Game::Systems::GroundVerdict::Clear)
      << "the next link of a diagonal wall stands one link spacing away";

  EXPECT_EQ(Game::Systems::assess_ground(
                match.session.world(), "wall_segment", 20.5F, 20.0F, 0, k_yaw),
            Game::Systems::GroundVerdict::Occupied)
      << "a link cannot be raised on top of another";

  EXPECT_EQ(Game::Systems::assess_ground(
                match.session.world(), "home", 20.0F + along, 20.0F - along),
            Game::Systems::GroundVerdict::Occupied)
      << "other structures still respect the wall's footprint";
}
