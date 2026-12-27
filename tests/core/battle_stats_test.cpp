#include <QJsonArray>
#include <QJsonObject>

#include <gtest/gtest.h>

#include "app/core/entity_cache.h"
#include "app/world/battle_stats.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/event_manager.h"
#include "game/core/world.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/global_stats_registry.h"
#include "game/systems/owner_registry.h"
#include "game/units/spawn_type.h"

namespace {

using Engine::Core::UnitDiedEvent;
using Engine::Core::UnitSpawnedEvent;
using Game::Units::SpawnType;

constexpr int k_local = 1;
constexpr int k_enemy = 2;

class BattleStatsTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_session.owners().register_owner_with_id(
        k_enemy, Game::Systems::OwnerType::AI, "Rival");
  }

  Game::Session::SessionContext m_session;
  App::World::BattleStats m_stats;
};

TEST_F(BattleStatsTest, OnlyEnemyTroopsKilledByTheLocalPlayerCount) {
  auto& world = m_session.world();
  const auto foot = SpawnType::Archer;

  EXPECT_TRUE(m_stats.note_unit_died(
      UnitDiedEvent(11, k_enemy, foot, 5, k_local), &world, k_local));
  EXPECT_GE(m_stats.enemy_troops_defeated(), 1);
  EXPECT_EQ(m_stats.enemy_units_defeated(), 1);
  const int troops = m_stats.enemy_troops_defeated();

  EXPECT_FALSE(m_stats.note_unit_died(
      UnitDiedEvent(12, k_local, foot, 6, k_enemy), &world, k_local))
      << "losses are not kills";
  EXPECT_FALSE(m_stats.note_unit_died(
      UnitDiedEvent(13, k_enemy, foot, 6, k_enemy), &world, k_local))
      << "kills by someone else are not the player's";
  EXPECT_FALSE(m_stats.note_unit_died(
      UnitDiedEvent(14, k_enemy, SpawnType::Barracks, 5, k_local), &world, k_local))
      << "structures are not troops";
  EXPECT_EQ(m_stats.enemy_troops_defeated(), troops);
  EXPECT_EQ(m_stats.enemy_units_defeated(), 1);
}

TEST_F(BattleStatsTest, ResetReportsWhetherTheVisibleCounterChanged) {
  EXPECT_FALSE(m_stats.reset()) << "nothing to clear";
  (void)m_stats.note_unit_died(
      UnitDiedEvent(11, k_enemy, SpawnType::Archer, 5, k_local),
      &m_session.world(),
      k_local);
  EXPECT_TRUE(m_stats.reset());
  EXPECT_EQ(m_stats.enemy_troops_defeated(), 0);
  EXPECT_EQ(m_stats.enemy_units_defeated(), 0);
}

TEST_F(BattleStatsTest, TheCountersSurviveASaveRoundTripAndNewerVersionsAreIgnored) {
  (void)m_stats.note_unit_died(
      UnitDiedEvent(11, k_enemy, SpawnType::Archer, 5, k_local),
      &m_session.world(),
      k_local);
  const int troops = m_stats.enemy_troops_defeated();
  const QJsonObject saved = m_stats.serialize(&m_session);
  EXPECT_EQ(saved.value("version").toInt(), 1);
  EXPECT_EQ(saved.value("enemy_units_defeated").toInt(), 1);

  App::World::BattleStats restored;
  EXPECT_TRUE(restored.restore(saved, &m_session));
  EXPECT_EQ(restored.enemy_troops_defeated(), troops);
  EXPECT_EQ(restored.enemy_units_defeated(), 1);
  EXPECT_FALSE(restored.restore(saved, &m_session))
      << "an unchanged counter is not news";

  QJsonObject future = saved;
  future["version"] = 2;
  future["enemy_units_defeated"] = 99;
  EXPECT_FALSE(restored.restore(future, &m_session));
  EXPECT_EQ(restored.enemy_units_defeated(), 1);
  EXPECT_FALSE(restored.restore(QJsonObject{}, &m_session));
}

TEST_F(BattleStatsTest, PlayerStatsAreZeroForAnUnknownOwner) {
  const QVariantMap stats = App::World::BattleStats::player_stats(m_session, 99);
  EXPECT_EQ(stats.value("troopsRecruited").toInt(), 0);
  EXPECT_FALSE(stats.value("gameEnded").toBool());
}

TEST_F(BattleStatsTest, TheTimelineSamplesEachArmyOncePerIntervalAndSurvivesASave) {
  auto& world = m_session.world();
  auto* troop = world.create_entity();
  auto* unit = troop->add_component<Engine::Core::UnitComponent>(100, 100, 1.0F, 12.0F);
  unit->owner_id = k_local;
  unit->spawn_type = SpawnType::Swordsman;

  m_stats.sample_timeline(m_session, world);
  m_stats.sample_timeline(m_session, world);
  ASSERT_EQ(m_stats.timeline_of(k_local).size(), 1) << "one point per interval";
  EXPECT_GT(m_stats.timeline_of(k_local).front().toMap().value("army").toInt(), 0);

  const auto ticks =
      static_cast<std::uint64_t>((App::World::BattleStats::k_timeline_interval + 1.0) /
                                 m_session.clock().tick_seconds());
  m_session.clock().restore(ticks);
  unit->health = 0;
  m_stats.sample_timeline(m_session, world);
  const auto points = m_stats.timeline_of(k_local);
  ASSERT_EQ(points.size(), 2);
  EXPECT_EQ(points.back().toMap().value("army").toInt(), 0)
      << "an army that has lost everything still gets its point";
  EXPECT_GT(points.back().toMap().value("seconds").toDouble(), 30.0);

  App::World::BattleStats restored;
  (void)restored.restore(m_stats.serialize(&m_session), &m_session);
  EXPECT_EQ(restored.timeline_of(k_local).size(), 2);
  (void)m_stats.reset();
  EXPECT_TRUE(m_stats.timeline_of(k_local).isEmpty())
      << "a new battle starts a new chart";
}

TEST(BattleStatsTroopClassTest, EveryTroopIsFiledUnderOneArm) {
  using Game::Systems::TroopClass;
  EXPECT_EQ(Game::Systems::troop_class_of(SpawnType::Swordsman), TroopClass::Infantry);
  EXPECT_EQ(Game::Systems::troop_class_of(SpawnType::Slinger), TroopClass::Ranged);
  EXPECT_EQ(Game::Systems::troop_class_of(SpawnType::HorseArcher), TroopClass::Cavalry);
  EXPECT_EQ(Game::Systems::troop_class_of(SpawnType::Elephant), TroopClass::Elephants);
  EXPECT_EQ(Game::Systems::troop_class_of(SpawnType::Ram), TroopClass::Siege);
  EXPECT_EQ(Game::Systems::troop_class_of(SpawnType::Builder), TroopClass::Workers);
  EXPECT_EQ(Game::Systems::troop_class_of(SpawnType::RomanVeteranConsul),
            TroopClass::Commanders);
  for (std::size_t i = 0; i < Game::Systems::k_troop_class_count; ++i) {
    EXPECT_FALSE(Game::Systems::troop_class_key(static_cast<TroopClass>(i)).empty());
  }
}

TEST(BattleStatsTroopClassTest, ClassLossesAndTheCommandersTallySurviveASave) {
  Game::Systems::GlobalStatsRegistry registry;
  QJsonObject entry;
  entry["owner_id"] = k_local;
  entry["losses"] = 52;
  entry["losses_by_class"] = QJsonObject{{"infantry", 40}, {"cavalry", 12}};
  entry["commander_damage"] = 340;
  entry["commander_men_felled"] = 11;
  entry["commander_structure_damage"] = 25;
  registry.restore_counters(QJsonArray{entry});

  Game::Systems::GlobalStatsRegistry copy;
  copy.restore_counters(registry.serialize_counters());
  const auto* stats = copy.get_stats(k_local);
  ASSERT_NE(stats, nullptr);
  EXPECT_EQ(stats->losses_by_class[static_cast<std::size_t>(
                Game::Systems::TroopClass::Infantry)],
            40);
  EXPECT_EQ(stats->losses_by_class[static_cast<std::size_t>(
                Game::Systems::TroopClass::Cavalry)],
            12);
  EXPECT_EQ(stats->commander_damage, 340);
  EXPECT_EQ(stats->commander_men_felled, 11);
  EXPECT_EQ(stats->commander_structure_damage, 25);
}

TEST(BattleStatsDefeatTextTest, TheAnnouncementNamesTheCommanderWhenThereIsOne) {
  EXPECT_EQ(App::World::format_defeat_announcement(
                {.owner_id = 2, .ally = false, .owner_name = "Rome"}),
            QStringLiteral("Rome has been defeated."));
  EXPECT_EQ(App::World::format_defeat_announcement(
                {.owner_id = 2, .ally = true, .owner_name = "Carthage"}),
            QStringLiteral("Our ally Carthage has been defeated."));
  EXPECT_EQ(App::World::format_defeat_announcement({.owner_id = 2,
                                                    .ally = true,
                                                    .owner_name = "Carthage",
                                                    .commander_name = "Hanno"}),
            QStringLiteral("Our ally Carthage is finished - Hanno has fallen."));
  EXPECT_EQ(App::World::format_defeat_announcement({.owner_id = 2,
                                                    .ally = false,
                                                    .owner_name = "Rome",
                                                    .commander_name = "Scipio"}),
            QStringLiteral("Rome is finished - Scipio has fallen."));
}

class EntityCacheEventsTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_owners.register_owner_with_id(k_enemy, Game::Systems::OwnerType::AI, "Rival");
  }

  Game::Systems::OwnerRegistry m_owners;
  EntityCache m_cache;
};

TEST_F(EntityCacheEventsTest, LocalSpawnsAndDeathsMoveTheTroopTotalAndNeverBelowZero) {
  m_cache.apply_spawn(
      UnitSpawnedEvent(1, k_local, SpawnType::Archer), k_local, m_owners);
  const int after_spawn = m_cache.player_troop_count;
  EXPECT_GT(after_spawn, 0);

  m_cache.apply_death(UnitDiedEvent(1, k_local, SpawnType::Archer), k_local, m_owners);
  EXPECT_EQ(m_cache.player_troop_count, 0);
  m_cache.apply_death(UnitDiedEvent(2, k_local, SpawnType::Archer), k_local, m_owners);
  EXPECT_EQ(m_cache.player_troop_count, 0) << "the total is clamped at zero";
}

TEST_F(EntityCacheEventsTest, BarracksSurviveUntilTheLastOneFalls) {
  m_cache.add_unit(k_local, SpawnType::Barracks, k_local, m_owners);
  m_cache.apply_spawn(
      UnitSpawnedEvent(2, k_local, SpawnType::Barracks), k_local, m_owners);
  m_cache.apply_death(
      UnitDiedEvent(1, k_local, SpawnType::Barracks), k_local, m_owners);
  EXPECT_TRUE(m_cache.player_barracks_alive());
  EXPECT_EQ(m_cache.player_barracks_count, 1);
  m_cache.reset();
  EXPECT_FALSE(m_cache.player_barracks_alive());
  EXPECT_FALSE(m_cache.enemy_barracks_alive());
}

TEST_F(EntityCacheEventsTest, BarracksAreTrackedForTheLocalPlayerAndAiOpponents) {
  m_cache.apply_spawn(
      UnitSpawnedEvent(1, k_local, SpawnType::Barracks), k_local, m_owners);
  EXPECT_TRUE(m_cache.player_barracks_alive());
  EXPECT_EQ(m_cache.player_troop_count, 0) << "a barracks is not a troop";
  m_cache.apply_death(
      UnitDiedEvent(1, k_local, SpawnType::Barracks), k_local, m_owners);
  EXPECT_FALSE(m_cache.player_barracks_alive());

  m_cache.apply_spawn(
      UnitSpawnedEvent(2, k_enemy, SpawnType::Barracks), k_local, m_owners);
  m_cache.apply_spawn(
      UnitSpawnedEvent(3, k_enemy, SpawnType::Barracks), k_local, m_owners);
  EXPECT_EQ(m_cache.enemy_barracks_count, 2);
  EXPECT_TRUE(m_cache.enemy_barracks_alive());
  m_cache.apply_death(
      UnitDiedEvent(2, k_enemy, SpawnType::Barracks), k_local, m_owners);
  EXPECT_TRUE(m_cache.enemy_barracks_alive());
  m_cache.apply_death(
      UnitDiedEvent(3, k_enemy, SpawnType::Barracks), k_local, m_owners);
  EXPECT_FALSE(m_cache.enemy_barracks_alive());
  m_cache.apply_death(
      UnitDiedEvent(4, k_enemy, SpawnType::Barracks), k_local, m_owners);
  EXPECT_EQ(m_cache.enemy_barracks_count, 0);
}

} // namespace
