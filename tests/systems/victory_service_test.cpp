#include <QHash>
#include <QSet>

#include <gtest/gtest.h>
#include <initializer_list>

#include "core/component_commander.h"
#include "core/event_manager.h"
#include "core/world.h"
#include "game/map/map_definition.h"
#include "game/session/session_context.h"
#include "game/systems/default_content.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/victory_service.h"

namespace {

auto victory_services() -> Game::Systems::VictoryService::Services {
  auto& session = Game::Session::SessionContext::active();
  return {.stats = session.stats(),
          .owners = session.owners(),
          .nations = session.nations(),
          .economy = session.economy()};
}

auto survive_for(float duration) -> Game::Systems::VictoryRule {
  return Game::Systems::SurviveTimeVictoryRule{duration};
}

auto capture_structures(std::initializer_list<QString> structure_types,
                        int required_count) -> Game::Systems::VictoryRule {
  return Game::Systems::CaptureStructuresVictoryRule{
      Game::Systems::StructureRequirement{std::vector<QString>(structure_types),
                                          required_count}};
}

auto lose_structures(std::initializer_list<QString> structure_types)
    -> Game::Systems::DefeatRule {
  return Game::Systems::NoKeyStructuresDefeatRule{
      std::vector<QString>(structure_types)};
}

class StubUndeadZoneQuery : public Game::Systems::UndeadZoneQuery {
public:
  QSet<QString> cleared_zones;
  QSet<QString> purified_shrines;
  QHash<QString, int> completed_waves;
  int converted_outposts = 0;

  [[nodiscard]] auto converted_outpost_count() const -> int override {
    return converted_outposts;
  }
  [[nodiscard]] auto has_zone(const QString& zone_id) const -> bool override {
    return cleared_zones.contains(zone_id) || purified_shrines.contains(zone_id) ||
           completed_waves.contains(zone_id);
  }
  [[nodiscard]] auto is_zone_cleared(const QString& zone_id) const -> bool override {
    return cleared_zones.contains(zone_id);
  }
  [[nodiscard]] auto is_shrine_purified(const QString& zone_id) const -> bool override {
    return purified_shrines.contains(zone_id);
  }
  [[nodiscard]] auto
  completed_wave_count(const QString& zone_id) const -> int override {
    return completed_waves.value(zone_id, 0);
  }
};

class StubMissionWaveQuery : public Game::Systems::MissionWaveQuery {
public:
  int total = 0;
  int cleared = 0;
  bool unlimited = false;

  [[nodiscard]] auto endless() const -> bool override { return unlimited; }
  [[nodiscard]] auto total_wave_count() const -> int override { return total; }
  [[nodiscard]] auto cleared_wave_count() const -> int override { return cleared; }
};

class StubEvacuationQuery : public Game::Systems::EvacuationQuery {
public:
  bool standing = true;
  [[nodiscard]] auto gate_stands() const -> bool override { return standing; }
  [[nodiscard]] auto civilian_count() const -> int override { return standing ? 0 : 6; }
  [[nodiscard]] auto safe_count() const -> int override { return 0; }
  [[nodiscard]] auto bonus() const -> int override { return 0; }
};

class VictoryServiceTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& owner_registry = Game::Systems::OwnerRegistry::instance();
    owner_registry.clear();
    owner_registry.register_owner_with_id(
        1, Game::Systems::OwnerType::Player, "Player");
    owner_registry.register_owner_with_id(2, Game::Systems::OwnerType::AI, "Enemy");
    owner_registry.register_owner_with_id(3, Game::Systems::OwnerType::AI, "Ally");
    owner_registry.set_owner_team(1, 1);
    owner_registry.set_owner_team(2, 2);
    owner_registry.set_owner_team(3, 1);
    owner_registry.set_local_player_id(1);

    auto& nation_registry = Game::Systems::NationRegistry::instance();
    nation_registry.clear();
    Game::Systems::initialize_default_content(nation_registry);
    nation_registry.set_player_nation(1, Game::Systems::NationID::RomanRepublic);
    nation_registry.set_player_nation(2, Game::Systems::NationID::Carthage);
    nation_registry.set_player_nation(3, Game::Systems::NationID::RomanRepublic);

    Game::Systems::GlobalStatsRegistry::instance().clear();
    m_service = std::make_unique<Game::Systems::VictoryService>(victory_services());
  }

  void TearDown() override {
    m_service.reset();
    Game::Systems::GlobalStatsRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }

  static auto
  create_unit(Engine::Core::World& world,
              int owner_id,
              Game::Units::SpawnType spawn_type,
              Game::Systems::NationID original_nation_id =
                  Game::Systems::NationID::RomanRepublic) -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    if (entity == nullptr) {
      return nullptr;
    }

    auto* unit = entity->add_component<Engine::Core::UnitComponent>();
    if (unit == nullptr) {
      return nullptr;
    }
    unit->owner_id = owner_id;
    unit->nation_id = original_nation_id;
    unit->spawn_type = spawn_type;
    unit->health = 100;
    unit->max_health = 100;

    const auto troop_type = Game::Units::spawn_typeToTroopType(spawn_type);
    if (troop_type.has_value() && Game::Units::is_commander_troop(*troop_type)) {
      if (entity->add_component<Engine::Core::CommanderComponent>() == nullptr) {
        return nullptr;
      }
    }

    if (spawn_type == Game::Units::SpawnType::Barracks ||
        spawn_type == Game::Units::SpawnType::DefenseTower ||
        spawn_type == Game::Units::SpawnType::Home) {
      auto* building = entity->add_component<Engine::Core::BuildingComponent>();
      if (building == nullptr) {
        return nullptr;
      }
      building->original_nation_id = original_nation_id;
    }

    return entity;
  }

  void advance_past_startup_delay(Engine::Core::World& world) {
    m_service->update(world, 0.4F);
  }

  std::unique_ptr<Game::Systems::VictoryService> m_service;
};

TEST_F(VictoryServiceTest, EliminationReportsTheTeamOutcomeForAllParticipants) {
  using namespace Game::Systems;
  auto& owners = OwnerRegistry::instance();
  owners.register_owner_with_id(4, OwnerType::AI, "Independent");
  owners.set_owner_team(2, 4);
  owners.set_local_player_id(0);

  Engine::Core::World world;
  const auto type = Game::Units::SpawnType::Archer;
  ASSERT_NE(create_unit(world, 3, type), nullptr);
  auto* opponent = create_unit(world, 2, type);
  auto* independent = create_unit(world, 4, type);
  ASSERT_NE(opponent, nullptr);
  ASSERT_NE(independent, nullptr);

  auto outcomes = team_elimination_outcomes(world, owners);
  ASSERT_EQ(outcomes.size(), 3U);
  EXPECT_EQ(outcomes[0].team, (CompetingTeam{.unteamed_owner = 4}));
  EXPECT_EQ(outcomes[1].team, (CompetingTeam{.team_id = 1}));
  EXPECT_EQ(outcomes[2].team, (CompetingTeam{.team_id = 4}));
  for (const auto& result : outcomes) {
    EXPECT_EQ(result.outcome, EliminationOutcome::Playing);
  }

  independent->get_component<Engine::Core::UnitComponent>()->health = 0;
  opponent->get_component<Engine::Core::UnitComponent>()->health = 0;
  outcomes = team_elimination_outcomes(world, owners);
  ASSERT_EQ(outcomes.size(), 3U);
  EXPECT_EQ(outcomes[0].outcome, EliminationOutcome::Defeat);
  EXPECT_EQ(outcomes[1].outcome, EliminationOutcome::Victory);
  EXPECT_EQ(outcomes[2].outcome, EliminationOutcome::Defeat);
}

TEST_F(VictoryServiceTest, ASpectatedMatchIsNotLostByTheEmptySeatTheCameraSitsIn) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world, 2, Game::Units::SpawnType::Barracks), nullptr);
  ASSERT_NE(create_unit(world, 3, Game::Units::SpawnType::Barracks), nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 1));
  rules.defeat_rules.push_back(lose_structures({QStringLiteral("barracks")}));
  rules.defeat_rules.emplace_back(Game::Systems::NoUnitsDefeatRule{});

  m_service->configure(rules, 1);
  m_service->set_spectator_mode(true);
  advance_past_startup_delay(world);

  EXPECT_FALSE(m_service->is_game_over())
      << "the spectator's empty seat ended the match as "
      << m_service->get_victory_state().toStdString();
}

TEST_F(VictoryServiceTest, ASpectatedMatchEndsWhenOneSideIsLeftStanding) {
  Engine::Core::World world;
  auto* losing_barracks = create_unit(world, 2, Game::Units::SpawnType::Barracks);
  ASSERT_NE(losing_barracks, nullptr);
  ASSERT_NE(create_unit(world, 3, Game::Units::SpawnType::Barracks), nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 1));
  rules.defeat_rules.push_back(lose_structures({QStringLiteral("barracks")}));

  m_service->configure(rules, 1);
  m_service->set_spectator_mode(true);
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());

  losing_barracks->get_component<Engine::Core::UnitComponent>()->health = 0;
  m_service->update(world, 0.6F);

  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("spectator"));
}

TEST_F(VictoryServiceTest, ASpectatedMatchDoesNotEndBeforeTwoSidesHaveTakenTheField) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world, 2, Game::Units::SpawnType::Barracks), nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 1));

  m_service->configure(rules, 1);
  m_service->set_spectator_mode(true);
  advance_past_startup_delay(world);

  EXPECT_FALSE(m_service->is_game_over())
      << "a match with one side on the field was declared over before it began";
}

TEST_F(VictoryServiceTest, ASpectatedMatchIgnoresAmbientFactions) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world, 2, Game::Units::SpawnType::Barracks), nullptr);
  auto* contender = create_unit(world, 3, Game::Units::SpawnType::Barracks);
  ASSERT_NE(contender, nullptr);

  auto& owner_registry = Game::Systems::OwnerRegistry::instance();
  owner_registry.register_owner_with_id(
      99, Game::Systems::OwnerType::AI, "Iron Sepulcher tomb_1");
  owner_registry.set_owner_team(99, 9);
  Game::Systems::NationRegistry::instance().set_player_nation(
      99, Game::Systems::NationID::IronSepulcher);
  auto* tomb = create_unit(world,
                           99,
                           Game::Units::SpawnType::Barracks,
                           Game::Systems::NationID::IronSepulcher);
  ASSERT_NE(tomb, nullptr);
  tomb->get_component<Engine::Core::UnitComponent>()->nation_id =
      Game::Systems::NationID::IronSepulcher;

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 1));

  m_service->configure(rules, 1);
  m_service->set_spectator_mode(true);
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());

  contender->get_component<Engine::Core::UnitComponent>()->health = 0;
  m_service->update(world, 0.6F);

  EXPECT_TRUE(m_service->is_game_over())
      << "an ambient faction kept a decided battle running";
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("spectator"));
}

TEST_F(VictoryServiceTest, LeavingSpectatorModeRestoresThePlayerCentricRules) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world, 2, Game::Units::SpawnType::Barracks), nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 1));
  rules.defeat_rules.push_back(lose_structures({QStringLiteral("barracks")}));

  m_service->configure(rules, 1);
  m_service->set_spectator_mode(true);
  EXPECT_TRUE(m_service->is_spectator_mode());

  m_service->configure(rules, 1);
  EXPECT_FALSE(m_service->is_spectator_mode())
      << "a spectated match leaked its rules into the next one";

  advance_past_startup_delay(world);
  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
}

TEST_F(VictoryServiceTest, CaptureVictoryDoesNotCountHomeStructuresAsCaptured) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 1));
  rules.defeat_rules.push_back(lose_structures({QStringLiteral("barracks")}));

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);

  EXPECT_FALSE(m_service->is_game_over());
}

TEST_F(VictoryServiceTest, MultipleVictoryRulesUseAnySatisfiedRule) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 2));
  rules.victory_rules.push_back(survive_for(0.2F));

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);

  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("victory"));
}

TEST_F(VictoryServiceTest, APurifiedShrineIsNoCamp) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::IronSepulcher),
            nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.include_ambient_undead = true;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 1));
  rules.defeat_rules.push_back(lose_structures({QStringLiteral("barracks")}));

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);

  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
}

TEST_F(VictoryServiceTest, NoUnitsDefeatIgnoresAlliedUnits) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        3,
                        Game::Units::SpawnType::Spearman,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(survive_for(999.0F));
  rules.defeat_rules.emplace_back(Game::Systems::NoUnitsDefeatRule{});

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);

  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
}

TEST_F(VictoryServiceTest, BarrackCaptureEventTriggersImmediateReevaluation) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  auto* captured_barracks = create_unit(
      world, 2, Game::Units::SpawnType::Barracks, Game::Systems::NationID::Carthage);
  ASSERT_NE(captured_barracks, nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 1));

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());

  auto* unit = captured_barracks->get_component<Engine::Core::UnitComponent>();
  auto* building = captured_barracks->get_component<Engine::Core::BuildingComponent>();
  ASSERT_NE(unit, nullptr);
  ASSERT_NE(building, nullptr);
  unit->owner_id = 1;
  building->original_nation_id = Game::Systems::NationID::Carthage;

  Engine::Core::EventManager::instance().publish(
      Engine::Core::BarrackCapturedEvent(captured_barracks->get_id(), 2, 1));

  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("victory"));
}

TEST_F(VictoryServiceTest, AssassinationIgnoresCampsAndSurvivesRestore) {
  using Game::Units::SpawnType;
  Engine::Core::World world;
  ASSERT_NE(create_unit(world, 1, SpawnType::RomanFieldCommander), nullptr);
  auto* enemy = create_unit(world, 2, SpawnType::CarthageSwordCommander);
  ASSERT_NE(enemy, nullptr);
  Game::Map::VictoryConfig config;
  config.victory_type = QStringLiteral("elimination");
  config.defeat_conditions = {QStringLiteral("no_key_structures")};
  m_service->configure(config, 1);
  m_service->use_commander_assassination();
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());
  const auto saved = m_service->serialize_state();
  m_service->configure(config, 1);
  m_service->restore_state(saved);
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());
  enemy->get_component<Engine::Core::UnitComponent>()->health = 0;
  Engine::Core::EventManager::instance().publish(Engine::Core::UnitDiedEvent(
      enemy->get_id(), 2, SpawnType::CarthageSwordCommander));
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("victory"));
}

TEST_F(VictoryServiceTest, CommanderDeathTriggersDefeatEvenWithArmyRemaining) {
  Engine::Core::World world;
  auto* commander = create_unit(world,
                                1,
                                Game::Units::SpawnType::RomanFieldCommander,
                                Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Spearman,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(survive_for(999.0F));
  rules.defeat_rules.emplace_back(Game::Systems::NoCommanderDefeatRule{});

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());

  auto* commander_unit = commander->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(commander_unit, nullptr);
  commander_unit->health = 0;
  Engine::Core::EventManager::instance().publish(Engine::Core::UnitDiedEvent(
      commander->get_id(), 1, Game::Units::SpawnType::RomanFieldCommander));

  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
}

TEST_F(VictoryServiceTest, MapSpecificDefeatConditionsCannotDisableCommanderLoss) {
  Engine::Core::World world;
  auto* commander = create_unit(world,
                                1,
                                Game::Units::SpawnType::RomanFieldCommander,
                                Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(commander, nullptr);
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Spearman,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  Game::Map::VictoryConfig config;
  config.victory_type = QStringLiteral("survive_time");
  config.survive_time_duration = 999.0F;
  config.defeat_conditions = {QStringLiteral("no_units")};

  m_service->configure(config, 1);
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());

  auto* commander_unit = commander->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(commander_unit, nullptr);
  commander_unit->health = 0;
  Engine::Core::EventManager::instance().publish(Engine::Core::UnitDiedEvent(
      commander->get_id(), 1, Game::Units::SpawnType::RomanFieldCommander));

  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
}

TEST_F(VictoryServiceTest, ATimedMissionCountsDownAndSaysWhyItWasLost) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::RomanFieldCommander,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  ASSERT_NE(create_unit(world, 2, Game::Units::SpawnType::Barracks), nullptr);

  const QString reason =
      QStringLiteral("The column came back through and the carts were still empty.");

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.emplace_back(capture_structures({QStringLiteral("barracks")}, 1),
                                   QStringLiteral("take_the_yard"),
                                   QStringLiteral("Take the yard"));
  rules.defeat_rules.emplace_back(Game::Systems::TimeLimitDefeatRule{30.0F}, reason);
  m_service->configure(rules, 1);

  advance_past_startup_delay(world);
  EXPECT_NEAR(m_service->seconds_until_deadline(), 29.6F, 0.05F);

  m_service->update(world, 20.0F);
  ASSERT_FALSE(m_service->is_game_over());
  EXPECT_NEAR(m_service->seconds_until_deadline(), 9.6F, 0.05F);

  m_service->update(world, 10.0F);
  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
  EXPECT_EQ(m_service->get_defeat_description(), reason)
      << "the outcome screen has nothing to tell the player without this";
  EXPECT_FLOAT_EQ(m_service->seconds_until_deadline(), 0.0F);
}

TEST_F(VictoryServiceTest, AMissionWithNoClockReportsNoDeadline) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world, 1, Game::Units::SpawnType::Barracks), nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.defeat_rules.emplace_back(lose_structures({QStringLiteral("barracks")}),
                                  QStringLiteral("The yard is gone"));
  m_service->configure(rules, 1);

  advance_past_startup_delay(world);
  EXPECT_LT(m_service->seconds_until_deadline(), 0.0F);
}

TEST_F(VictoryServiceTest, CommanderAloneWithoutBarracksTriggersDefeat) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::RomanFieldCommander,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Spearman,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(survive_for(999.0F));
  rules.defeat_rules.emplace_back(
      Game::Systems::OnlyCommanderRemainingDefeatRule{{QStringLiteral("barracks")}});

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());

  for (auto* entity : world.collect_entities_with<Engine::Core::UnitComponent>()) {
    auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    if (unit == nullptr ||
        entity->get_component<Engine::Core::CommanderComponent>() != nullptr) {
      continue;
    }
    unit->health = 0;
    Engine::Core::EventManager::instance().publish(
        Engine::Core::UnitDiedEvent(entity->get_id(), 1, unit->spawn_type));
  }

  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
}

TEST_F(VictoryServiceTest,
       DefaultMapFallbackDoesNotTreatMissingBarracksAsImmediateDefeat) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::RomanFieldCommander,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  auto* spearman = create_unit(world,
                               1,
                               Game::Units::SpawnType::Spearman,
                               Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(spearman, nullptr);

  Game::Map::VictoryConfig config;
  config.victory_type = QStringLiteral("survive_time");
  config.survive_time_duration = 999.0F;
  config.defeat_conditions.clear();

  m_service->configure(config, 1);
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());

  auto* unit = spearman->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(unit, nullptr);
  unit->health = 0;
  Engine::Core::EventManager::instance().publish(
      Engine::Core::UnitDiedEvent(spearman->get_id(), 1, unit->spawn_type));

  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
}

TEST_F(VictoryServiceTest, OnlyCommanderRemainingArmsAfterPlayerHadArmyOrBarracks) {
  Engine::Core::World world;
  auto* commander = create_unit(world,
                                1,
                                Game::Units::SpawnType::RomanFieldCommander,
                                Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(commander, nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(survive_for(999.0F));
  rules.defeat_rules.emplace_back(
      Game::Systems::OnlyCommanderRemainingDefeatRule{{QStringLiteral("barracks")}});

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());

  auto* spearman = create_unit(world,
                               1,
                               Game::Units::SpawnType::Spearman,
                               Game::Systems::NationID::RomanRepublic);
  ASSERT_NE(spearman, nullptr);
  Engine::Core::EventManager::instance().publish(Engine::Core::UnitSpawnedEvent(
      spearman->get_id(), 1, Game::Units::SpawnType::Spearman, false));
  ASSERT_FALSE(m_service->is_game_over());

  auto* unit = spearman->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(unit, nullptr);
  unit->health = 0;
  Engine::Core::EventManager::instance().publish(
      Engine::Core::UnitDiedEvent(spearman->get_id(), 1, unit->spawn_type));

  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
}

TEST_F(VictoryServiceTest, AmbientSepulcherStructuresAreIgnoredByDefault) {
  auto& owner_registry = Game::Systems::OwnerRegistry::instance();
  owner_registry.register_owner_with_id(99, Game::Systems::OwnerType::AI, "Sepulcher");
  owner_registry.set_owner_team(99, 99);
  Game::Systems::NationRegistry::instance().set_player_nation(
      99, Game::Systems::NationID::IronSepulcher);

  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  ASSERT_NE(create_unit(world,
                        99,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::IronSepulcher),
            nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.emplace_back(
      Game::Systems::EliminationVictoryRule{{QStringLiteral("barracks")}});

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);

  EXPECT_TRUE(m_service->is_game_over());
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("victory"));
}

TEST_F(VictoryServiceTest, AmbientSepulcherStructuresCanBeCountedWhenMissionOptsIn) {
  auto& owner_registry = Game::Systems::OwnerRegistry::instance();
  owner_registry.register_owner_with_id(99, Game::Systems::OwnerType::AI, "Sepulcher");
  owner_registry.set_owner_team(99, 99);
  Game::Systems::NationRegistry::instance().set_player_nation(
      99, Game::Systems::NationID::IronSepulcher);

  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  ASSERT_NE(create_unit(world,
                        99,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::IronSepulcher),
            nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.include_ambient_undead = true;
  rules.victory_rules.emplace_back(
      Game::Systems::EliminationVictoryRule{{QStringLiteral("barracks")}});

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);

  EXPECT_FALSE(m_service->is_game_over());
}

TEST_F(VictoryServiceTest, MapUndeadObjectivesDriveSkirmishVictory) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::RomanFieldCommander,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  StubUndeadZoneQuery zones;
  zones.cleared_zones.insert(QStringLiteral("ruins_guard"));

  Game::Map::VictoryConfig config;
  config.victory_type = QStringLiteral("undead_zones");
  config.undead_objectives = {
      {QStringLiteral("purify_shrine"), QStringLiteral("shrine_sentinels"), 1}};

  m_service->configure(config, 1);
  m_service->set_undead_zone_query(&zones);
  advance_past_startup_delay(world);
  EXPECT_FALSE(m_service->is_game_over());

  auto* guardian = create_unit(world,
                               2,
                               Game::Units::SpawnType::SkeletonSwordsman,
                               Game::Systems::NationID::IronSepulcher);
  ASSERT_NE(guardian, nullptr);
  zones.purified_shrines.insert(QStringLiteral("shrine_sentinels"));
  Engine::Core::EventManager::instance().publish(Engine::Core::UnitDiedEvent(
      guardian->get_id(), 2, Game::Units::SpawnType::SkeletonSwordsman));

  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("victory"));
}

TEST_F(VictoryServiceTest, UndeadZonesVictoryTypeWithoutObjectivesFallsBackSafely) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::RomanFieldCommander,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  ASSERT_NE(create_unit(world,
                        2,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::Carthage),
            nullptr);

  Game::Map::VictoryConfig config;
  config.victory_type = QStringLiteral("undead_zones");

  m_service->configure(config, 1);
  advance_past_startup_delay(world);

  EXPECT_FALSE(m_service->is_game_over());
}

TEST_F(VictoryServiceTest, SurviveUndeadWaveObjectiveCountsCompletedWaves) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::RomanFieldCommander,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  StubUndeadZoneQuery zones;
  zones.completed_waves.insert(QStringLiteral("ruins_guard"), 1);

  Game::Map::VictoryConfig config;
  config.victory_type = QStringLiteral("undead_zones");
  config.undead_objectives = {
      {QStringLiteral("survive_undead_wave"), QStringLiteral("ruins_guard"), 2}};
  config.defeat_conditions.clear();

  m_service->configure(config, 1);
  m_service->set_undead_zone_query(&zones);
  advance_past_startup_delay(world);
  EXPECT_FALSE(m_service->is_game_over());

  auto* guardian = create_unit(world,
                               2,
                               Game::Units::SpawnType::SkeletonArcher,
                               Game::Systems::NationID::IronSepulcher);
  ASSERT_NE(guardian, nullptr);
  zones.completed_waves.insert(QStringLiteral("ruins_guard"), 2);
  Engine::Core::EventManager::instance().publish(Engine::Core::UnitDiedEvent(
      guardian->get_id(), 2, Game::Units::SpawnType::SkeletonArcher));

  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("victory"));
}

TEST_F(VictoryServiceTest, VictoryModeAllRequiresEverySatisfiedRule) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  StubUndeadZoneQuery zones;

  Game::Systems::VictoryRuleSet rules;
  rules.require_all_victory_rules = true;
  rules.victory_rules.push_back(survive_for(0.2F));
  rules.victory_rules.emplace_back(
      Game::Systems::SurviveUndeadWaveVictoryRule{QStringLiteral("vanguard"), 2});

  m_service->configure(rules, 1);
  m_service->set_undead_zone_query(&zones);

  advance_past_startup_delay(world);
  EXPECT_FALSE(m_service->is_game_over());

  zones.completed_waves.insert(QStringLiteral("vanguard"), 2);
  m_service->update(world, 0.1F);

  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("victory"));
}

TEST_F(VictoryServiceTest, TimeLimitDefeatRuleEndsMissionAtDeadline) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 4));
  rules.defeat_rules.emplace_back(Game::Systems::TimeLimitDefeatRule{1.0F});

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);
  EXPECT_FALSE(m_service->is_game_over());

  m_service->update(world, 0.5F);
  EXPECT_FALSE(m_service->is_game_over());

  m_service->update(world, 0.6F);
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
}

TEST_F(VictoryServiceTest, SepulcherOverrunEndsTheMissionOnceEnoughStrongholdsFall) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  StubUndeadZoneQuery zones;
  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 4));
  rules.defeat_rules.emplace_back(Game::Systems::SepulcherOverrunDefeatRule{3});

  m_service->configure(rules, 1);
  m_service->set_undead_zone_query(&zones);
  advance_past_startup_delay(world);
  zones.converted_outposts = 2;
  m_service->update(world, 0.5F);
  EXPECT_FALSE(m_service->is_game_over());
  EXPECT_EQ(m_service->overrun_status().lost, 2);
  EXPECT_EQ(m_service->overrun_status().limit, 3);

  zones.converted_outposts = 3;
  m_service->update(world, 0.5F);
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
}

TEST_F(VictoryServiceTest, AccumulateResourcesReadsLifetimeHarvestNotCurrentBalance) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  auto& resources = Game::Systems::PlayerResourceRegistry::instance();
  resources.clear();

  Game::Systems::ResourceAmounts required;
  required.set(Game::Systems::ResourceType::Wood, 80);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.emplace_back(
      Game::Systems::AccumulateResourcesVictoryRule{required});

  m_service->configure(rules, 1);
  advance_past_startup_delay(world);
  EXPECT_FALSE(m_service->is_game_over());

  resources.add(1, Game::Systems::ResourceType::Wood, 500);
  m_service->update(world, 0.1F);
  EXPECT_FALSE(m_service->is_game_over());

  resources.add_harvested(1, Game::Systems::ResourceType::Wood, 40);
  m_service->update(world, 0.1F);
  EXPECT_FALSE(m_service->is_game_over());

  resources.add_harvested(1, Game::Systems::ResourceType::Wood, 40);

  resources.spend(1, required);
  m_service->update(world, 0.1F);

  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("victory"));
  resources.clear();
}

TEST_F(VictoryServiceTest, HarvestProgressRepublishesTheObjectivesBeforeTheyComplete) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  auto& resources = Game::Systems::PlayerResourceRegistry::instance();
  resources.clear();

  Game::Systems::ResourceAmounts required;
  required.set(Game::Systems::ResourceType::Wood, 800);
  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.emplace_back(
      Game::Systems::AccumulateResourcesVictoryRule{required});

  int published = 0;
  m_service->set_objectives_changed_callback([&published]() { ++published; });
  m_service->configure(rules, 1);
  advance_past_startup_delay(world);
  m_service->update(world, 0.1F);
  const int after_start = published;

  m_service->update(world, 0.1F);
  EXPECT_EQ(published, after_start) << "nothing changed, nothing to republish";

  resources.add_harvested(1, Game::Systems::ResourceType::Wood, 120);
  m_service->update(world, 0.1F);
  EXPECT_EQ(published, after_start + 1) << "a delivery must reach the HUD";
  ASSERT_EQ(m_service->objectives().size(), 1U);
  EXPECT_TRUE(
      m_service->objectives().front().detail.contains(QStringLiteral("120/800")))
      << m_service->objectives().front().detail.toStdString();

  resources.add(1, Game::Systems::ResourceType::Wood, 300);
  m_service->update(world, 0.1F);
  EXPECT_EQ(published, after_start + 1)
      << "stock that was not harvested is not progress";

  resources.clear();
}

TEST_F(VictoryServiceTest, OptionalObjectivesReportProgressButNeverEndTheMatch) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  auto& resources = Game::Systems::PlayerResourceRegistry::instance();
  resources.clear();

  Game::Systems::ResourceAmounts levy;
  levy.set(Game::Systems::ResourceType::Wood, 800);
  Game::Systems::ResourceAmounts overcut;
  overcut.set(Game::Systems::ResourceType::Wood, 100);
  overcut.set(Game::Systems::ResourceType::Stone, 100);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.emplace_back(Game::Systems::AccumulateResourcesVictoryRule{levy});
  Game::Systems::VictoryObjective optional(
      Game::Systems::AccumulateResourcesVictoryRule{overcut},
      QStringLiteral("accumulate_resources"),
      QStringLiteral("Overcut the levy."));
  optional.source_index = 3;
  rules.optional_rules.push_back(optional);

  int published = 0;
  m_service->set_objectives_changed_callback([&published]() { ++published; });
  m_service->configure(rules, 1);
  advance_past_startup_delay(world);
  m_service->update(world, 0.1F);
  const int after_start = published;

  resources.add_harvested(1, Game::Systems::ResourceType::Stone, 50);
  m_service->update(world, 0.1F);
  EXPECT_EQ(published, after_start + 1) << "optional progress must reach the HUD";
  auto optionals = m_service->optional_objectives();
  ASSERT_EQ(optionals.size(), 1U);
  EXPECT_EQ(optionals.front().source_index, 3);
  EXPECT_EQ(optionals.front().compact_detail, QStringLiteral("0/100 · 50/100"));
  EXPECT_DOUBLE_EQ(optionals.front().fraction, 0.25);
  EXPECT_FALSE(optionals.front().complete);

  resources.add_harvested(1, Game::Systems::ResourceType::Wood, 100);
  resources.add_harvested(1, Game::Systems::ResourceType::Stone, 50);
  m_service->update(world, 0.1F);
  optionals = m_service->optional_objectives();
  EXPECT_TRUE(optionals.front().complete);
  EXPECT_DOUBLE_EQ(optionals.front().fraction, 1.0);
  EXPECT_FALSE(m_service->is_game_over()) << "an optional objective never wins";

  const auto saved = m_service->serialize_state();
  m_service->configure(rules, 1);
  m_service->restore_state(saved);
  EXPECT_TRUE(m_service->optional_objectives().front().complete);

  resources.clear();
}

TEST_F(VictoryServiceTest, OriginalGateIsJudgedOnlyAtVictory) {
  using namespace Game::Systems;
  Engine::Core::World world;
  ASSERT_NE(create_unit(world, 1, Game::Units::SpawnType::WallGate), nullptr);
  StubMissionWaveQuery waves;
  StubEvacuationQuery evacuation;
  waves.total = 4;
  VictoryRuleSet rules;
  rules.victory_rules.emplace_back(SurviveWavesVictoryRule{4});
  rules.optional_rules.emplace_back(ProtectGateVictoryRule{});
  rules.optional_rules.emplace_back(EvacuateCiviliansVictoryRule{});
  m_service->set_mission_wave_query(&waves);
  m_service->set_evacuation_query(&evacuation);

  for (const bool kept : {true, false}) {
    m_service->configure(rules, 1);
    waves.cleared = 3;
    evacuation.standing = true;
    advance_past_startup_delay(world);
    EXPECT_FALSE(m_service->optional_objectives().front().complete);

    // Another gate in the world cannot replace the original one.
    evacuation.standing = kept;
    waves.cleared = waves.total;
    m_service->update(world, 0.1F);
    EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("victory"));
    EXPECT_EQ(m_service->optional_objectives().front().complete, kept);
    EXPECT_FALSE(m_service->optional_objectives().back().complete);
  }
}

TEST_F(VictoryServiceTest, EvacueesCannotPreventCommanderOnlyDefeat) {
  using Game::Units::SpawnType;
  Engine::Core::World world;
  ASSERT_NE(create_unit(world, 1, SpawnType::RomanFieldCommander), nullptr);
  ASSERT_NE(create_unit(world, 1, SpawnType::Civilian), nullptr);
  auto* soldier = create_unit(world, 1, SpawnType::Spearman);
  ASSERT_NE(soldier, nullptr);
  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.emplace_back(survive_for(999.0F));
  rules.optional_rules.emplace_back(Game::Systems::EvacuateCiviliansVictoryRule{});
  rules.defeat_rules.emplace_back(Game::Systems::OnlyCommanderRemainingDefeatRule{});
  m_service->configure(rules, 1);
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());
  const auto id = soldier->get_id();
  world.try_get<Engine::Core::UnitComponent>(id)->health = 0;
  Engine::Core::EventManager::instance().publish(
      Engine::Core::UnitDiedEvent(id, 1, SpawnType::Spearman));
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("defeat"));
}

TEST_F(VictoryServiceTest, EndlessWavesNeverFinishAtTheCampaignTarget) {
  Engine::Core::World world;
  StubMissionWaveQuery waves;
  waves.total = 5;
  waves.cleared = 4;
  waves.unlimited = true;
  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.emplace_back(Game::Systems::SurviveWavesVictoryRule{4});
  m_service->configure(rules, 1);
  m_service->set_mission_wave_query(&waves);
  advance_past_startup_delay(world);
  EXPECT_FALSE(m_service->is_game_over());
  waves.cleared = 8;
  m_service->update(world, 0.1F);
  EXPECT_FALSE(m_service->is_game_over());
}

TEST_F(VictoryServiceTest, SurviveWavesVictoryWaitsForEveryRequiredPhase) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  StubMissionWaveQuery waves;
  waves.total = 3;
  waves.cleared = 2;

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.emplace_back(Game::Systems::SurviveWavesVictoryRule{3});

  m_service->configure(rules, 1);
  m_service->set_mission_wave_query(&waves);

  advance_past_startup_delay(world);
  EXPECT_FALSE(m_service->is_game_over());

  waves.cleared = 3;
  m_service->update(world, 0.1F);

  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("victory"));
}

} // namespace

TEST_F(VictoryServiceTest, KillingTheEnemyCommanderWinsJustAsLosingYoursLoses) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::RomanFieldCommander,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  auto* enemy_commander = create_unit(world,
                                      2,
                                      Game::Units::SpawnType::CarthageSwordCommander,
                                      Game::Systems::NationID::Carthage);
  ASSERT_NE(enemy_commander, nullptr);

  ASSERT_NE(create_unit(world,
                        2,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::Carthage),
            nullptr);
  ASSERT_NE(create_unit(world,
                        2,
                        Game::Units::SpawnType::Spearman,
                        Game::Systems::NationID::Carthage),
            nullptr);

  Game::Map::VictoryConfig config;
  m_service->configure(config, 1);
  advance_past_startup_delay(world);
  ASSERT_FALSE(m_service->is_game_over());

  auto* enemy_unit = enemy_commander->get_component<Engine::Core::UnitComponent>();
  ASSERT_NE(enemy_unit, nullptr);
  enemy_unit->health = 0;
  Engine::Core::EventManager::instance().publish(Engine::Core::UnitDiedEvent(
      enemy_commander->get_id(), 2, Game::Units::SpawnType::CarthageSwordCommander));

  EXPECT_TRUE(m_service->is_game_over())
      << "the enemy commander fell and the match carried on";
  EXPECT_EQ(m_service->get_victory_state(), QStringLiteral("victory"));
}

TEST_F(VictoryServiceTest, ALongMissionClockDoesNotDriftAcrossThousandsOfTicks) {
  Engine::Core::World world;
  ASSERT_NE(create_unit(world,
                        1,
                        Game::Units::SpawnType::Barracks,
                        Game::Systems::NationID::RomanRepublic),
            nullptr);

  Game::Systems::VictoryRuleSet rules;
  rules.victory_rules.push_back(capture_structures({QStringLiteral("barracks")}, 4));
  rules.defeat_rules.emplace_back(Game::Systems::TimeLimitDefeatRule{1200.0F});
  m_service->configure(rules, 1);
  advance_past_startup_delay(world);

  constexpr int k_ticks = 30000;
  constexpr float k_step = 1.0F / 30.0F;
  for (int tick = 0; tick < k_ticks; ++tick) {
    m_service->update(world, k_step);
  }
  ASSERT_FALSE(m_service->is_game_over());

  const double expected_elapsed =
      static_cast<double>(0.4F) + (static_cast<double>(k_step) * k_ticks);
  EXPECT_NEAR(m_service->seconds_until_deadline(), 1200.0 - expected_elapsed, 0.01)
      << "a float running sum of the tick step drifts by a fraction of a second "
         "every thousand seconds, which moves the deadline off its tick";
}
