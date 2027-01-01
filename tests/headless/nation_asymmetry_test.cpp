

#include <QJsonObject>
#include <QVector3D>

#include <cmath>
#include <gtest/gtest.h>
#include <memory>

#include "game/core/component_economy.h"
#include "game/core/component_presentation.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/formation/army_formation_registry.h"
#include "game/map/map_definition.h"
#include "game/map/map_transformer.h"
#include "game/map/terrain_service.h"
#include "game/save/serialization.h"
#include "game/session/session_context.h"
#include "game/session/session_snapshot.h"
#include "game/session/simulation_clock.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/combat_system/attack_stat_modifiers.h"
#include "game/systems/combat_system/damage_application.h"
#include "game/systems/default_content.h"
#include "game/systems/economy/nation_economy_system.h"
#include "game/systems/economy/nation_recruitment.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/systems/troop_count_registry.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"

namespace {

using Engine::Core::EntityID;
using Engine::Core::UnitComponent;
using Game::Session::SessionContext;
using Game::Systems::NationID;
using Game::Systems::ProductionResult;
using Game::Systems::ResourceType;
using Game::Units::SpawnType;
using Game::Units::TroopType;

constexpr int k_map_size = 96;
constexpr int k_rome = 2;
constexpr int k_carthage = 3;

class NationAsymmetryTest : public ::testing::Test {
protected:
  void SetUp() override {
    reset_shared_state();
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);

    m_session = std::make_unique<SessionContext>();
    m_session->world().set_presentation_enabled(false);
    m_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
    Game::Map::MapTransformer::setFactoryRegistry(m_factory);
    Game::Systems::NavGrid::initialize(k_map_size, k_map_size);

    auto& owners = m_session->owners();
    owners.register_owner_with_id(k_rome, Game::Systems::OwnerType::AI, "rome");
    owners.register_owner_with_id(k_carthage, Game::Systems::OwnerType::AI, "carthage");
    owners.set_owner_team(k_rome, 1);
    owners.set_owner_team(k_carthage, 2);

    Game::Systems::initialize_default_content(m_session->nations());
    m_session->nations().set_player_nation(k_rome, NationID::RomanRepublic);
    m_session->nations().set_player_nation(k_carthage, NationID::Carthage);

    Game::Map::MapDefinition map;
    map.grid.width = k_map_size;
    map.grid.height = k_map_size;
    map.grid.tile_size = 1.0F;
    m_session->terrain().initialize(map);
    Game::Systems::register_runtime_systems(m_session->world());

    for (const int owner : {k_rome, k_carthage}) {
      auto& economy = m_session->economy();
      economy.ensure_owner(owner);
      for (const auto type : Game::Systems::k_all_resource_types) {
        economy.set(owner, type, 1000);
      }
    }
  }

  void TearDown() override {
    m_scope.reset();
    m_session.reset();
    Game::Map::MapTransformer::setFactoryRegistry(nullptr);
    reset_shared_state();
  }

  static void reset_shared_state() {
    Engine::Core::EventManager::instance().clear_all_subscriptions();
    Game::Map::TerrainService::instance().clear();
    Game::Formation::ArmyFormationRegistry::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Systems::TroopCountRegistry::instance().clear();
    Game::Systems::PlayerResourceRegistry::instance().clear();
    Game::Systems::FormationCombat::invalidate_layout_cache();
  }

  auto world() -> Engine::Core::World& { return m_session->world(); }

  auto spawn(SpawnType type,
             int owner,
             float x,
             float z,
             std::optional<NationID> nation = std::nullopt) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = Game::Systems::NavGrid::grid_to_world(
        Game::Systems::Point(static_cast<int>(x), static_cast<int>(z)));
    params.player_id = owner;
    params.spawn_type = type;
    params.ai_controlled = false;
    params.is_initial_spawn = true;
    params.max_population = 200;
    params.enables_production = true;
    params.nation_id =
        nation.value_or(m_session->nations().get_nation_for_player(owner)->id);
    auto unit = m_factory->create(type, world(), params);
    return unit ? unit->id() : 0;
  }

  auto unit_of(EntityID id) -> UnitComponent* {
    return world().try_get<UnitComponent>(id);
  }

  void run_for(double seconds) {
    const double step = m_session->clock().tick_seconds();
    for (double elapsed = 0.0; elapsed < seconds; elapsed += step) {
      m_session->clock().advance(step);
      while (m_session->clock().consume_tick()) {
        world().update(static_cast<float>(step));
      }
    }
  }

  auto gold(int owner) -> int {
    return m_session->economy().get(owner, ResourceType::Gold);
  }

  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
  std::unique_ptr<SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
};

TEST_F(NationAsymmetryTest, ALoadedStudyKeepsItsScholarAndFinishesOnTime) {
  using Game::Session::SessionSnapshot;
  using Game::Systems::ResearchTopic;
  const auto scholar = spawn(SpawnType::Philosopher, k_carthage, 36, 40);
  const auto home = spawn(SpawnType::Home, k_carthage, 45, 40);
  ASSERT_NE(home, 0U);
  auto* economy = world().get_system<Game::Systems::NationEconomySystem>();
  ASSERT_NE(economy, nullptr);
  auto& research = economy->research();
  ASSERT_TRUE(research.start(world(), k_carthage, scholar, ResearchTopic::Housing));
  research.update(world(), 12, false);
  const auto units = Engine::Core::Serialization::serialize_world(&world());
  const auto systems = SessionSnapshot::capture({.world = &world()});

  world().clear();
  ASSERT_FALSE(research.busy(scholar));
  Engine::Core::Serialization::deserialize_world(&world(), units);
  SessionSnapshot::restore({.world = &world()}, systems);
  ASSERT_TRUE(research.busy(scholar));
  ASSERT_NE(unit_of(scholar), nullptr);
  EXPECT_EQ(unit_of(scholar)->spawn_type, SpawnType::Philosopher);
  const auto* production = world().try_get<Engine::Core::ProductionComponent>(home);
  ASSERT_NE(production, nullptr);
  EXPECT_EQ(production->max_units, 6);
  research.update(
      world(), Game::Systems::BuildingResearch::k_study_seconds - 12, false);
  EXPECT_FALSE(research.busy(scholar));
  EXPECT_EQ(production->max_units, 9);
}

TEST_F(NationAsymmetryTest, SkirmishOpponentTrainsAScholarAndStudiesHousing) {
  m_session->set_match_mode(Game::Session::MatchMode::Skirmish);
  const auto temple = spawn(SpawnType::Temple, k_rome, 35, 40);
  const auto home = spawn(SpawnType::Home, k_rome, 45, 40);
  ASSERT_NE(temple, 0U);
  ASSERT_NE(home, 0U);
  world().emplace<Engine::Core::AIControlledComponent>(temple);
  world().emplace<Engine::Core::AIControlledComponent>(home);

  run_for(3.0);
  auto* queue = world().try_get<Engine::Core::ProductionComponent>(temple);
  ASSERT_NE(queue, nullptr);
  ASSERT_TRUE(queue->in_progress);
  ASSERT_EQ(queue->product_type, TroopType::Philosopher);
  queue->time_remaining = 0.01F;
  run_for(3.0);
  const auto* economy = world().get_system<Game::Systems::NationEconomySystem>();
  ASSERT_NE(economy, nullptr);
  const auto study =
      economy->research().project(k_rome, Game::Systems::ResearchTopic::Housing);
  ASSERT_TRUE(study.active());
  ASSERT_NE(unit_of(study.philosopher), nullptr);
  EXPECT_EQ(unit_of(study.philosopher)->spawn_type, SpawnType::Philosopher);
  EXPECT_FALSE(queue->in_progress);
  run_for(Game::Systems::BuildingResearch::k_study_seconds);
  EXPECT_TRUE(unit_of(home)->building_upgraded);
  EXPECT_EQ(world().try_get<Engine::Core::ProductionComponent>(home)->max_units, 9);
}

TEST_F(NationAsymmetryTest, AGallicBandOwnedByCarthageFightsAndSavesAsGauls) {
  const EntityID band =
      spawn(SpawnType::Swordsman, k_carthage, 40, 40, NationID::Gauls);
  ASSERT_NE(band, 0U);
  const auto* unit = unit_of(band);
  ASSERT_NE(unit, nullptr);
  EXPECT_EQ(unit->owner_id, k_carthage);
  EXPECT_EQ(unit->nation_id, NationID::Gauls);

  const auto& gaul = Game::Systems::TroopProfileService::instance().get_profile_ref(
      NationID::Gauls, TroopType::Swordsman);
  const auto& punic = Game::Systems::TroopProfileService::instance().get_profile_ref(
      NationID::Carthage, TroopType::Swordsman);
  ASSERT_NE(gaul.combat.max_health, punic.combat.max_health)
      << "the spike only proves something if the two profiles differ";
  EXPECT_EQ(unit->max_health, gaul.combat.max_health);
  const auto* renderable = world().try_get<Engine::Core::RenderableComponent>(band);
  ASSERT_NE(renderable, nullptr);
  EXPECT_EQ(renderable->renderer_id, "troops/gauls/swordsman");

  const QJsonObject saved =
      Engine::Core::Serialization::serialize_entity(world().get_entity(band));
  Engine::Core::World restored_world;
  auto* restored = restored_world.create_entity();
  Engine::Core::Serialization::deserialize_entity(restored, saved);
  const auto* restored_unit = restored->get_component<UnitComponent>();
  ASSERT_NE(restored_unit, nullptr);
  EXPECT_EQ(restored_unit->owner_id, k_carthage);
  EXPECT_EQ(restored_unit->nation_id, NationID::Gauls);
}

TEST_F(NationAsymmetryTest, RomanPricesFollowTheRepublicsRoster) {
  const auto cretans = Game::Systems::quote_recruit(world(), k_rome, TroopType::Archer);
  EXPECT_TRUE(cretans.offered);
  EXPECT_EQ(cretans.resources.get(ResourceType::Gold), 40);
  EXPECT_EQ(cretans.resources.get(ResourceType::Iron), 0);

  const auto hastati =
      Game::Systems::quote_recruit(world(), k_rome, TroopType::Swordsman);
  EXPECT_TRUE(hastati.offered);
  EXPECT_EQ(hastati.resources.get(ResourceType::Iron), 20);
  EXPECT_EQ(hastati.building, SpawnType::Barracks);
}

TEST_F(NationAsymmetryTest, RomeRecruitsNoHorseArchersAndFourEquitesAtMost) {
  const EntityID barracks = spawn(SpawnType::Barracks, k_rome, 30, 30);
  ASSERT_NE(barracks, 0U);
  EXPECT_EQ(Game::Systems::ProductionService::can_start_production(
                world(), barracks, TroopType::HorseArcher),
            ProductionResult::NotInRoster);
  EXPECT_NE(spawn(SpawnType::HorseArcher, k_rome, 50, 50), 0U)
      << "a mission may still field a Roman horse archer";

  EXPECT_EQ(Game::Systems::ProductionService::can_start_production(
                world(), barracks, TroopType::MountedSwordsman),
            ProductionResult::Success);
  for (int squad = 0; squad < 4; ++squad) {
    ASSERT_NE(spawn(SpawnType::MountedSwordsman, k_rome, 55 + squad * 3, 60), 0U);
  }
  EXPECT_EQ(Game::Systems::ProductionService::can_start_production(
                world(), barracks, TroopType::MountedSwordsman),
            ProductionResult::TypeLimitReached);
}

TEST_F(NationAsymmetryTest, ACarthaginianCivilianIsWorthFewerMen) {
  EXPECT_EQ(Game::Systems::civilian_reserve_grant(world(), k_rome), 18);
  EXPECT_EQ(Game::Systems::civilian_reserve_grant(world(), k_carthage), 12);
}

TEST_F(NationAsymmetryTest, CarthageHiresAGallicWarbandForGoldAtTheCamp) {
  EXPECT_TRUE(Game::Systems::nation_may_build(world(), k_carthage, "mercenary_camp"));
  EXPECT_FALSE(Game::Systems::nation_may_build(world(), k_rome, "mercenary_camp"));

  const EntityID barracks = spawn(SpawnType::Barracks, k_carthage, 20, 20);
  EXPECT_EQ(Game::Systems::ProductionService::can_start_production(
                world(), barracks, TroopType::Slinger),
            ProductionResult::WrongBuilding)
      << "Carthage hires its Balearic slingers at the camp, it does not levy them";

  const EntityID camp = spawn(SpawnType::MercenaryCamp, k_carthage, 40, 40);
  ASSERT_NE(camp, 0U);
  const int gold_before = gold(k_carthage);
  const int iron_before = m_session->economy().get(k_carthage, ResourceType::Iron);
  ASSERT_EQ(Game::Systems::ProductionService::start_production(
                world(), camp, TroopType::Swordsman, NationID::Gauls),
            ProductionResult::Success);
  const auto* job = world().try_get<Engine::Core::ProductionComponent>(camp);
  ASSERT_NE(job, nullptr);
  EXPECT_EQ(job->villager_cost, 0) << "hired bands consume gold alone";
  EXPECT_EQ(gold(k_carthage), gold_before - 110);
  EXPECT_EQ(m_session->economy().get(k_carthage, ResourceType::Iron), iron_before)
      << "a band costs gold only";
  EXPECT_EQ(Game::Systems::ProductionService::can_start_production(
                world(), camp, TroopType::Slinger, NationID::Carthage),
            ProductionResult::QueueFull)
      << "one contract at a time";

  run_for(9.0);
  int bands = 0;
  for (auto [id, unit] : world().view<UnitComponent>()) {
    if (unit.owner_id != k_carthage || unit.spawn_type != SpawnType::Swordsman) {
      continue;
    }
    EXPECT_EQ(unit.nation_id, NationID::Gauls);
    const auto* contract =
        world().try_get<Engine::Core::MercenaryContractComponent>(id);
    ASSERT_NE(contract, nullptr) << "a hired band carries its contract";
    EXPECT_EQ(contract->upkeep_per_minute, 7);
    ++bands;
  }
  EXPECT_EQ(bands, 1);
  EXPECT_EQ(Game::Systems::NationEconomySystem::upkeep_per_minute(world(), k_carthage),
            7);
}

TEST_F(NationAsymmetryTest, ElephantsComeFromTheStablesForGoldAndFood) {
  const EntityID barracks = spawn(SpawnType::Barracks, k_carthage, 20, 20);
  EXPECT_EQ(Game::Systems::ProductionService::can_start_production(
                world(), barracks, TroopType::Elephant),
            ProductionResult::WrongBuilding);
  const EntityID stables = spawn(SpawnType::ElephantStables, k_carthage, 45, 45);
  ASSERT_NE(stables, 0U);
  const int gold_before = gold(k_carthage);
  const int food_before = m_session->economy().get(k_carthage, ResourceType::Food);
  ASSERT_EQ(Game::Systems::ProductionService::start_production(
                world(), stables, TroopType::Elephant),
            ProductionResult::Success);
  EXPECT_EQ(gold(k_carthage), gold_before - 150);
  EXPECT_EQ(m_session->economy().get(k_carthage, ResourceType::Food), food_before - 90);
}

TEST_F(NationAsymmetryTest, UnpaidBandsFightWorseUntilPaid) {
  const EntityID band =
      spawn(SpawnType::Swordsman, k_carthage, 40, 40, NationID::Gauls);
  const EntityID foe = spawn(SpawnType::Swordsman, k_rome, 42, 40);
  auto* contract = world().emplace<Engine::Core::MercenaryContractComponent>(band);
  ASSERT_NE(contract, nullptr);
  contract->upkeep_per_minute = 6;

  const auto multiplier = [&] {
    return Game::Systems::Combat::calculate_tactical_damage_multiplier(
        world().get_entity(band), world().get_entity(foe), unit_of(band), unit_of(foe));
  };
  const float paid_blow = multiplier();

  m_session->economy().set(k_carthage, ResourceType::Gold, 100);
  Game::Systems::NationEconomySystem::pay_upkeep(world(), k_carthage);
  EXPECT_EQ(gold(k_carthage), 94);
  EXPECT_FALSE(contract->unpaid);

  m_session->economy().set(k_carthage, ResourceType::Gold, 3);
  Game::Systems::NationEconomySystem::pay_upkeep(world(), k_carthage);
  EXPECT_TRUE(contract->unpaid);
  EXPECT_EQ(gold(k_carthage), 3) << "an empty treasury pays nothing";
  EXPECT_LT(multiplier(), paid_blow);
  ASSERT_NE(world().get_entity(band), nullptr) << "unpaid bands do not desert";

  m_session->economy().set(k_carthage, ResourceType::Gold, 50);
  Game::Systems::NationEconomySystem::pay_upkeep(world(), k_carthage);
  EXPECT_FALSE(contract->unpaid);
  EXPECT_FLOAT_EQ(multiplier(), paid_blow);
}

TEST_F(NationAsymmetryTest, TheEmporionEarnsGoldForTheFarmsAroundIt) {
  spawn(SpawnType::Marketplace, k_carthage, 40, 40);
  spawn(SpawnType::Farm, k_carthage, 52, 40);
  spawn(SpawnType::Farm, k_carthage, 40, 55);
  spawn(SpawnType::Farm, k_carthage, 90, 90);
  spawn(SpawnType::Marketplace, k_rome, 10, 80);
  EXPECT_EQ(
      Game::Systems::NationEconomySystem::trade_income_per_minute(world(), k_carthage),
      30 + 2 * 5);
  EXPECT_EQ(
      Game::Systems::NationEconomySystem::trade_income_per_minute(world(), k_rome), 0);
  const int before = gold(k_carthage);
  Game::Systems::NationEconomySystem::pay_trade_income(world(), k_carthage);
  EXPECT_EQ(gold(k_carthage), before + 40);
}

TEST_F(NationAsymmetryTest, EveryNationTakesTollsAtItsGates) {
  using Game::Systems::NationEconomySystem;
  EXPECT_EQ(NationEconomySystem::gate_tolls_per_minute(world(), k_rome), 0);
  for (int gate = 0; gate < NationEconomySystem::k_gate_toll_max_gates + 1; ++gate) {
    ASSERT_NE(spawn(SpawnType::WallGate, k_rome, 20.0F + 8.0F * gate, 70), 0U);
  }
  ASSERT_NE(spawn(SpawnType::WallGate, k_carthage, 70, 20), 0U);
  EXPECT_EQ(NationEconomySystem::gate_tolls_per_minute(world(), k_rome),
            NationEconomySystem::k_gate_toll_per_minute *
                NationEconomySystem::k_gate_toll_max_gates)
      << "tolls are counted at a few gates, not at every gap in a long wall";
  EXPECT_EQ(NationEconomySystem::gate_tolls_per_minute(world(), k_carthage),
            NationEconomySystem::k_gate_toll_per_minute);
  const int before = gold(k_rome);
  NationEconomySystem::pay_gate_tolls(world(), k_rome);
  EXPECT_EQ(gold(k_rome),
            before + NationEconomySystem::k_gate_toll_per_minute *
                         NationEconomySystem::k_gate_toll_max_gates);
}

TEST_F(NationAsymmetryTest, TheFabricaCutsIronAndArmsTheTriarii) {
  const EntityID barracks = spawn(SpawnType::Barracks, k_rome, 20, 20);
  EXPECT_EQ(Game::Systems::ProductionService::can_start_production(
                world(), barracks, TroopType::Spearman),
            ProductionResult::NeedsBuilding);
  EXPECT_EQ(Game::Systems::quote_recruit(world(), k_rome, TroopType::Swordsman)
                .resources.get(ResourceType::Iron),
            20);
  ASSERT_NE(spawn(SpawnType::Fabrica, k_rome, 40, 20), 0U);
  EXPECT_EQ(Game::Systems::quote_recruit(world(), k_rome, TroopType::Swordsman)
                .resources.get(ResourceType::Iron),
            13);
  EXPECT_EQ(Game::Systems::ProductionService::can_start_production(
                world(), barracks, TroopType::Spearman),
            ProductionResult::Success);
  EXPECT_FALSE(Game::Systems::nation_may_build(world(), k_carthage, "fabrica"));
}

TEST_F(NationAsymmetryTest, SnapshotRecruitmentPricesMatchTheLiveFabricaQuote) {
  const auto* nation = Game::Systems::owner_nation(world(), k_rome);
  ASSERT_NE(nation, nullptr);
  const auto* troop = nation->get_troop(TroopType::Swordsman);
  ASSERT_NE(troop, nullptr);
  const auto base = Game::Systems::recruit_resource_costs(*nation, *troop, false);
  EXPECT_EQ(base.get(ResourceType::Iron), 20);
  ASSERT_NE(spawn(SpawnType::Fabrica, k_rome, 40, 20), 0U);
  const auto live = Game::Systems::quote_recruit(world(), k_rome, TroopType::Swordsman);
  const auto discounted = Game::Systems::recruit_resource_costs(*nation, *troop, true);
  EXPECT_EQ(discounted.values, live.resources.values);
  EXPECT_EQ(discounted.get(ResourceType::Wood), base.get(ResourceType::Wood));

  auto stock = base;
  stock.set(ResourceType::Iron, 12);
  EXPECT_FALSE(stock.can_cover(discounted));
  stock.set(ResourceType::Iron, 13);
  EXPECT_TRUE(stock.can_cover(discounted));

  // A snapshot can carry a different roster under the same nation ID.
  auto replacement = *troop;
  replacement.resource_costs = {};
  replacement.resource_costs.set(ResourceType::Wood, 17);
  EXPECT_EQ(Game::Systems::recruit_resource_costs(*nation, replacement, true).values,
            replacement.resource_costs.values);
  EXPECT_EQ(Game::Systems::quote_recruit(world(), k_rome, TroopType::Swordsman)
                .resources.values,
            live.resources.values);

  auto ineligible = *troop;
  ineligible.fabrica_discount = false;
  EXPECT_EQ(Game::Systems::recruit_resource_costs(*nation, ineligible, true).values,
            base.values);
}

TEST_F(NationAsymmetryTest, TheLevyCallsUpMenForEveryHomeNearABarracks) {
  const EntityID barracks = spawn(SpawnType::Barracks, k_rome, 30, 30);
  spawn(SpawnType::Home, k_rome, 38, 30);
  spawn(SpawnType::Home, k_rome, 30, 40);
  spawn(SpawnType::Home, k_rome, 85, 85);
  auto* production = world().try_get<Engine::Core::ProductionComponent>(barracks);
  ASSERT_NE(production, nullptr);
  production->manpower_available = 0;
  EXPECT_EQ(Game::Systems::NationEconomySystem::call_levy(world(), k_rome), 10);
  EXPECT_EQ(production->manpower_available, 10);

  const EntityID punic = spawn(SpawnType::Barracks, k_carthage, 60, 60);
  spawn(SpawnType::Home, k_carthage, 66, 60);
  EXPECT_EQ(Game::Systems::NationEconomySystem::call_levy(world(), k_carthage), 0);
  (void)punic;

  auto* system = world().get_system<Game::Systems::NationEconomySystem>();
  ASSERT_NE(system, nullptr);
  EXPECT_GT(system->seconds_to_next_levy(world(), k_rome), 0.0F);
  EXPECT_LT(system->seconds_to_next_levy(world(), k_carthage), 0.0F);
  production->manpower_available = 0;
  run_for(121.0);
  EXPECT_GE(production->manpower_available, 10) << "the levy comes by itself";
}

TEST_F(NationAsymmetryTest, ASquadLostInTheFieldIsPartlyReplaced) {
  const EntityID barracks = spawn(SpawnType::Barracks, k_rome, 10, 10);
  auto* production = world().try_get<Engine::Core::ProductionComponent>(barracks);
  ASSERT_NE(production, nullptr);
  production->manpower_available = 0;

  const EntityID afield = spawn(SpawnType::Swordsman, k_rome, 80, 80);
  ASSERT_NE(afield, 0U);
  unit_of(afield)->health = 0;
  run_for(0.6);
  EXPECT_EQ(production->manpower_available, 5) << "a quarter of eighteen hastati";

  const EntityID at_home = spawn(SpawnType::Swordsman, k_rome, 14, 10);
  unit_of(at_home)->health = 0;
  run_for(0.6);
  EXPECT_EQ(production->manpower_available, 5) << "no replacement for a loss at home";
}

TEST_F(NationAsymmetryTest, CombatExperienceCountsHealthLostAndPromotesOnce) {
  using Game::Systems::Combat::apply_unit_damage;
  constexpr int threshold = UnitComponent::k_veteran_xp;
  EXPECT_EQ(threshold, 5'000);
  const auto archer = spawn(SpawnType::Archer, k_carthage, 20, 20);
  const auto wounded = spawn(SpawnType::Spearman, k_rome, 30, 20);
  const auto fresh = spawn(SpawnType::Swordsman, k_rome, 30, 30);
  auto* unit = unit_of(archer);
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(unit_of(wounded), nullptr);
  ASSERT_NE(unit_of(fresh), nullptr);
  // Give the target enough health for hits on both sides of the threshold.
  unit_of(fresh)->health = unit_of(fresh)->max_health = 2 * threshold + 10;
  const int base_health = unit->max_health;
  unit->health = base_health / 2;
  unit_of(wounded)->health = 15;
  apply_unit_damage(&world(), world().get_entity(wounded), threshold, archer);
  EXPECT_EQ(unit->combat_xp, 15);
  EXPECT_FALSE(unit->is_veteran());

  auto* target = world().get_entity(fresh);
  apply_unit_damage(&world(), target, 500, archer);
  EXPECT_EQ(unit->combat_xp, 515);
  EXPECT_FALSE(unit->is_veteran());
  const auto save =
      Engine::Core::Serialization::serialize_entity(world().get_entity(archer));
  Engine::Core::World restored_world;
  auto* restored = restored_world.create_entity();
  Engine::Core::Serialization::deserialize_entity(restored, save);
  ASSERT_NE(restored->get_component<UnitComponent>(), nullptr);
  EXPECT_EQ(restored->get_component<UnitComponent>()->combat_xp, 515);

  world().set_presentation_enabled(true);
  apply_unit_damage(&world(), target, threshold - unit->combat_xp - 1, archer);
  EXPECT_FALSE(world().has<Engine::Core::ProductionCompletionComponent>(archer));
  EXPECT_EQ(unit->combat_xp, threshold - 1);
  EXPECT_EQ(unit->max_health, base_health);
  apply_unit_damage(&world(), target, 8, archer);
  auto* reveal = world().try_get<Engine::Core::ProductionCompletionComponent>(archer);
  ASSERT_NE(reveal, nullptr);
  EXPECT_EQ(reveal->style, Engine::Core::SpawnFlareStyle::Upgrade);
  reveal->remaining = 0.25F;
  EXPECT_TRUE(unit->is_veteran());
  EXPECT_EQ(unit->combat_xp, threshold);
  EXPECT_EQ(unit->max_health, std::lround(base_health * 1.15F));
  EXPECT_EQ(unit->health, std::lround((base_health / 2) * 1.15F));
  EXPECT_FLOAT_EQ(Game::Systems::Combat::calculate_tactical_damage_multiplier(
                      world().get_entity(archer), target, unit, unit_of(fresh)),
                  1.1F);

  apply_unit_damage(&world(), target, threshold, archer);
  EXPECT_FLOAT_EQ(reveal->remaining, 0.25F);
  EXPECT_EQ(unit->rank, 1);
  EXPECT_EQ(unit->max_health, std::lround(base_health * 1.15F));
  EXPECT_EQ(unit->combat_xp, threshold);

  auto* hold = world().try_get<Engine::Core::HoldModeComponent>(archer);
  if (hold == nullptr) {
    hold = world().emplace<Engine::Core::HoldModeComponent>(archer);
  }
  ASSERT_NE(hold, nullptr);
  hold->active = true;
  float range = 1.0F;
  int damage = 10;
  Game::Systems::Combat::apply_hold_mode_bonuses(
      world().get_entity(archer), unit, range, damage);
  EXPECT_NEAR(unit->max_health, base_health * 1.15 * 1.2, 1.0);
}

TEST_F(NationAsymmetryTest, AnOrdinaryVolleyCanMakeArchersVeterans) {
  const auto archers = spawn(SpawnType::Archer, k_rome, 40, 40);
  const auto enemy = spawn(SpawnType::Swordsman, k_carthage, 46, 40);
  ASSERT_NE(unit_of(archers), nullptr);
  ASSERT_NE(unit_of(enemy), nullptr);
  world().remove<Engine::Core::MovementComponent>(enemy);
  unit_of(archers)->combat_xp = UnitComponent::k_veteran_xp - 1;
  run_for(5.0);
  ASSERT_NE(unit_of(archers), nullptr);
  EXPECT_TRUE(unit_of(archers)->is_veteran());
}

TEST_F(NationAsymmetryTest, OnlyLivingTroopsFightingEnemyCombatantsGainExperience) {
  using Game::Systems::Combat::apply_unit_damage;
  const auto spear = spawn(SpawnType::Spearman, k_rome, 20, 20);
  const auto ally = spawn(SpawnType::Archer, k_rome, 30, 20);
  const auto healer = spawn(SpawnType::Healer, k_carthage, 30, 30);
  const auto home = spawn(SpawnType::Home, k_carthage, 40, 30);
  const auto enemy = spawn(SpawnType::Swordsman, k_carthage, 40, 40);
  const auto commander = spawn(SpawnType::RomanVeteranConsul, k_rome, 20, 30);
  ASSERT_NE(unit_of(spear), nullptr);
  for (const auto id : {ally, healer, home}) {
    ASSERT_NE(unit_of(id), nullptr);
    apply_unit_damage(&world(), world().get_entity(id), 20, spear);
  }
  ASSERT_NE(unit_of(enemy), nullptr);
  ASSERT_NE(unit_of(commander), nullptr);
  auto* target = world().get_entity(enemy);
  apply_unit_damage(&world(), target, 20, commander);
  EXPECT_EQ(unit_of(commander)->combat_xp, 0);
  apply_unit_damage(
      &world(), target, 20, spear, {.reaction = Engine::Core::HitReactionKind::Block});
  EXPECT_EQ(unit_of(spear)->combat_xp, 0);
  unit_of(spear)->health = 0;
  apply_unit_damage(&world(), target, UnitComponent::k_veteran_xp, spear);
  EXPECT_EQ(unit_of(spear)->combat_xp, 0);
  EXPECT_EQ(unit_of(spear)->health, 0);
}

TEST_F(NationAsymmetryTest, HastatiEarnRanksAfterTwentyAndFortyBattles) {
  const EntityID hastati = spawn(SpawnType::Swordsman, k_rome, 40, 40);
  auto* unit = unit_of(hastati);
  ASSERT_NE(unit, nullptr);
  const int base_health = unit->max_health;
  run_for(1.2);
  auto survive_battle = [&] {
    unit->health -= 1;
    run_for(1.2);
    run_for(Game::Systems::NationEconomySystem::k_battle_over_seconds + 1.5);
  };
  survive_battle();
  EXPECT_EQ(unit->battles_survived, 1);
  EXPECT_EQ(unit->rank, 0);
  unit->battles_survived = 18;
  survive_battle();
  EXPECT_EQ(unit->battles_survived, 19);
  EXPECT_EQ(unit->rank, 0);
  survive_battle();
  EXPECT_EQ(unit->battles_survived, 20);
  EXPECT_EQ(unit->rank, 1);
  EXPECT_EQ(unit->max_health, static_cast<int>(std::lround(base_health * 1.15F)));

  const QJsonObject saved =
      Engine::Core::Serialization::serialize_entity(world().get_entity(hastati));
  Engine::Core::World restored_world;
  auto* restored = restored_world.create_entity();
  Engine::Core::Serialization::deserialize_entity(restored, saved);
  EXPECT_EQ(restored->get_component<UnitComponent>()->rank, 1);
  EXPECT_EQ(restored->get_component<UnitComponent>()->battles_survived, 20);
  unit->battles_survived = 38;
  survive_battle();
  EXPECT_EQ(unit->battles_survived, 39);
  EXPECT_EQ(unit->rank, 1);
  survive_battle();
  EXPECT_EQ(unit->battles_survived, 40);
  EXPECT_EQ(unit->rank, 2);
}

TEST_F(NationAsymmetryTest, ALoadKnowsTheBattlesOfItsSaveAndNoOthers) {
  constexpr double k_until_over =
      Game::Systems::NationEconomySystem::k_battle_over_seconds + 2.5;
  auto* economy = world().get_system<Game::Systems::NationEconomySystem>();
  const EntityID hastati = spawn(SpawnType::Swordsman, k_rome, 40, 40);
  auto* unit = unit_of(hastati);
  ASSERT_NE(unit, nullptr);
  run_for(1.2);
  const int unhurt = unit->health;
  const QJsonObject before_the_battle = economy->serialize_state();
  unit->health -= 10;
  run_for(1.2);
  const QJsonObject in_the_battle = economy->serialize_state();

  unit->health = unhurt;
  economy->restore_state(before_the_battle);
  EXPECT_EQ(economy->serialize_state(), before_the_battle);
  run_for(k_until_over);
  EXPECT_EQ(unit->battles_survived, 0);

  unit->health = unhurt - 10;
  economy->restore_state(in_the_battle);
  EXPECT_EQ(economy->serialize_state(), in_the_battle);
  run_for(k_until_over);
  EXPECT_EQ(unit->battles_survived, 1);
}

} // namespace
