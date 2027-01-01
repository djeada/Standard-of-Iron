#include <tuple>
#include <vector>

#include "game/command/command_validator.h"
#include "game/systems/builder_product_types.h"
#include "game/systems/economy/civilian_delivery_system.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/economy/production_system_training.h"
#include "game/systems/owner_queries.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/resource_types.h"
#include "game/units/factory.h"
#include "tests/command/command_pipeline/match.h"

namespace TestSupport::Commands {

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

} // namespace TestSupport::Commands
