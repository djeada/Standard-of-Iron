#include <QCoreApplication>
#include <QJsonObject>

#include <gtest/gtest.h>

#include "game/audio/cue_ids.h"
#include "game/core/component_commander.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/map/mission_loader.h"
#include "game/map/mission_victory_rules.h"
#include "game/mission/mission_setup_coordinator.h"
#include "game/mission/mission_wave_director.h"
#include "game/mission/mission_wave_runtime.h"
#include "game/mission/mission_waves.h"
#include "game/session/session_context.h"

namespace {

using Game::Mission::MissionWaveDirector;
using Game::Mission::PendingMissionWave;

auto make_wave(const QString& ai_id,
               int phase,
               float timing,
               Game::Mission::WaveTriggerMode trigger =
                   Game::Mission::WaveTriggerMode::Time) -> PendingMissionWave {
  PendingMissionWave wave;
  wave.ai_id = ai_id;
  wave.owner_id = 2;
  wave.phase_index = phase;
  wave.trigger_time = timing;
  wave.trigger = trigger;
  wave.warning_seconds = 10.0F;
  wave.grace_seconds = 20.0F;

  Game::Mission::WaveComposition composition;
  composition.type = QStringLiteral("spearman");
  composition.count = 4;
  wave.composition.push_back(composition);
  return wave;
}

void set_phase_count(std::vector<PendingMissionWave>& waves, int phase_count) {
  for (auto& wave : waves) {
    wave.phase_count = phase_count;
  }
}

auto spawn_unit(Engine::Core::World& world) -> Engine::Core::EntityID {
  auto* entity = world.create_entity();
  auto* unit = entity->add_component<Engine::Core::UnitComponent>();
  unit->health = 100;
  unit->max_health = 100;
  unit->owner_id = 2;
  return entity->get_id();
}

void kill(Engine::Core::World& world, Engine::Core::EntityID entity_id) {
  auto* entity = world.get_entity(entity_id);
  ASSERT_NE(entity, nullptr);
  entity->get_component<Engine::Core::UnitComponent>()->health = 0;
}

void rout(Engine::Core::World& world, Engine::Core::EntityID entity_id) {
  auto* entity = world.get_entity(entity_id);
  ASSERT_NE(entity, nullptr);
  auto* morale = entity->add_component<Engine::Core::MoraleComponent>();
  morale->morale = 5.0F;
  morale->routing = true;
}

auto spawn_into(MissionWaveDirector& director,
                Engine::Core::World& world,
                std::size_t index,
                int count) -> std::vector<Engine::Core::EntityID> {
  std::vector<Engine::Core::EntityID> ids;
  ids.reserve(static_cast<std::size_t>(count));
  for (int i = 0; i < count; ++i) {
    ids.push_back(spawn_unit(world));
  }
  director.note_spawned(index, ids);
  return ids;
}

} // namespace

TEST(MissionWaveDirectorTest, TimedWavesFireOnceTheClockPassesTheirTrigger) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{make_wave("roman", 1, 60.0F)};
  set_phase_count(waves, 1);

  MissionWaveDirector director;
  director.bind(&waves, &world);

  director.set_elapsed(10.0F);
  EXPECT_TRUE(director.advance().waves_to_spawn.empty());

  director.set_elapsed(60.0F);
  const auto effects = director.advance();
  ASSERT_EQ(effects.waves_to_spawn.size(), 1U);
  EXPECT_EQ(effects.waves_to_spawn[0], 0U);
}

TEST(MissionWaveDirectorTest, WarningFiresBeforeTheWaveLands) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{make_wave("roman", 1, 60.0F)};
  set_phase_count(waves, 1);

  MissionWaveDirector director;
  director.bind(&waves, &world);

  director.set_elapsed(49.0F);
  EXPECT_TRUE(director.advance().announcements.isEmpty());

  director.set_elapsed(51.0F);
  const auto warned = director.advance();
  EXPECT_EQ(warned.announcements.size(), 1);
  ASSERT_EQ(warned.audio_cues.size(), 1);

  EXPECT_EQ(warned.audio_cues.front(),
            QString::fromLatin1(Game::Audio::Cue::k_alert_enemy_reinforcements));
  EXPECT_TRUE(warned.waves_to_spawn.empty());
  EXPECT_TRUE(director.status()["warning"].toBool());

  director.set_elapsed(55.0F);
  EXPECT_TRUE(director.advance().announcements.isEmpty());
}

TEST(MissionWaveDirectorTest, AWarnedWaveReportsItsOwnerAndPhaseAsABeat) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{make_wave("roman", 1, 60.0F),
                                        make_wave("roman", 2, 200.0F)};
  set_phase_count(waves, 2);
  waves.back().final_wave = true;

  MissionWaveDirector director;
  director.bind(&waves, &world);

  director.set_elapsed(40.0F);
  EXPECT_TRUE(director.advance().incoming_waves.empty());

  director.set_elapsed(51.0F);
  const auto warned = director.advance();
  ASSERT_EQ(warned.incoming_waves.size(), 1U);
  EXPECT_EQ(warned.incoming_waves.front().owner_id, 2);
  EXPECT_EQ(warned.incoming_waves.front().phase_index, 1);
  EXPECT_EQ(warned.incoming_waves.front().phase_count, 2);
  EXPECT_FALSE(warned.incoming_waves.front().final_wave);
  EXPECT_TRUE(director.advance().incoming_waves.empty()) << "a beat is reported once";

  director.set_elapsed(60.0F);
  const auto landed = director.advance();
  ASSERT_EQ(landed.waves_to_spawn.size(), 1U);
  const auto ids = spawn_into(director, world, landed.waves_to_spawn.front(), 2);
  for (const auto id : ids) {
    kill(world, id);
  }
  const auto cleared = director.advance();
  ASSERT_EQ(cleared.cleared_waves.size(), 1U);
  EXPECT_EQ(cleared.cleared_waves.front().phase_index, 1);
  EXPECT_EQ(cleared.cleared_waves.front().owner_id, 2);
}

TEST(MissionWaveDirectorTest, AfterPreviousClearedWaitsForTheClearPlusGrace) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{
      make_wave("roman", 1, 10.0F),
      make_wave(
          "roman", 2, 20.0F, Game::Mission::WaveTriggerMode::AfterPreviousCleared)};
  waves[1].grace_seconds = 30.0F;
  waves[1].warning_seconds = 0.0F;
  set_phase_count(waves, 2);

  MissionWaveDirector director;
  director.bind(&waves, &world);

  director.set_elapsed(10.0F);
  ASSERT_EQ(director.advance().waves_to_spawn.size(), 1U);
  const auto first_wave_units = spawn_into(director, world, 0, 4);

  director.set_elapsed(200.0F);
  EXPECT_TRUE(director.advance().waves_to_spawn.empty());
  EXPECT_EQ(director.cleared_wave_count(), 0);

  for (const auto entity_id : first_wave_units) {
    kill(world, entity_id);
  }
  director.set_elapsed(210.0F);
  const auto cleared = director.advance();
  EXPECT_EQ(director.cleared_wave_count(), 1);
  EXPECT_TRUE(cleared.waves_to_spawn.empty()) << "grace period should still be running";

  director.set_elapsed(239.0F);
  EXPECT_TRUE(director.advance().waves_to_spawn.empty());

  director.set_elapsed(241.0F);
  EXPECT_EQ(director.advance().waves_to_spawn.size(), 1U);
}

TEST(MissionWaveDirectorTest, ClearingEarlyPullsTheNextWaveForward) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{
      make_wave("roman", 1, 10.0F),
      make_wave(
          "roman", 2, 20.0F, Game::Mission::WaveTriggerMode::AfterPreviousCleared)};
  waves[1].grace_seconds = 5.0F;
  waves[1].warning_seconds = 0.0F;
  set_phase_count(waves, 2);

  MissionWaveDirector director;
  director.bind(&waves, &world);

  director.set_elapsed(10.0F);
  ASSERT_EQ(director.advance().waves_to_spawn.size(), 1U);
  const auto units = spawn_into(director, world, 0, 4);
  for (const auto entity_id : units) {
    kill(world, entity_id);
  }

  director.set_elapsed(12.0F);
  (void)director.advance();
  director.set_elapsed(18.0F);

  EXPECT_EQ(director.advance().waves_to_spawn.size(), 1U);
}

auto bridge_schedule() -> std::vector<PendingMissionWave> {
  std::vector<PendingMissionWave> waves;
  for (int phase = 1; phase <= 4; ++phase) {
    using Game::Mission::WaveTriggerMode;
    auto wave = make_wave("the_risen_barrows",
                          phase,
                          phase == 1 ? 60.0F : 0.0F,
                          phase == 1 ? WaveTriggerMode::Time
                                     : WaveTriggerMode::AfterPreviousCleared);
    wave.phase_count = 4;
    wave.final_wave = phase == 4;
    wave.composition.front().type = QStringLiteral("skeleton_swordsman");
    waves.push_back(wave);
  }
  return waves;
}

TEST(MissionWaveDirectorTest, EarlyStartSpendsOnlyTheBridgePreparation) {
  Engine::Core::World world;
  auto waves = bridge_schedule();
  MissionWaveDirector director;
  director.bind(&waves, &world);
  EXPECT_EQ(director.status()["seconds_until_next"].toInt(), 60);
  director.set_elapsed(12.0F);
  EXPECT_TRUE(director.advance().waves_to_spawn.empty());
  EXPECT_FALSE(director.start_bridge_assault(true));
  EXPECT_TRUE(director.start_bridge_assault(false));
  EXPECT_FALSE(director.start_bridge_assault(false));
  EXPECT_FLOAT_EQ(director.elapsed(), 12.0F);

  auto fresh = bridge_schedule();
  MissionWaveDirector restored;
  restored.bind(&fresh, &world);
  restored.restore(director.serialize());
  EXPECT_FALSE(restored.endless());
  EXPECT_FALSE(restored.preparing_bridge());
  ASSERT_EQ(restored.advance().waves_to_spawn.size(), 1U);
  restored.note_spawned(0, {});
  (void)restored.advance();
  EXPECT_FLOAT_EQ(fresh[1].ready_at, 32.0F);

  std::vector<PendingMissionWave> other{make_wave("roman", 1, 60.0F)};
  restored.bind(&other, &world);
  EXPECT_FALSE(restored.start_bridge_assault(false));
}

TEST(MissionWaveDirectorTest, EndlessReusesFourSlotsAndRestoresTheNextCycle) {
  Engine::Core::World world;
  auto waves = bridge_schedule();
  MissionWaveDirector director;
  director.bind(&waves, &world);
  director.unlock_endless();
  ASSERT_TRUE(director.start_bridge_assault(true));
  for (int phase = 0; phase < 4; ++phase) {
    director.set_elapsed(static_cast<float>(phase * 20));
    const auto due = director.advance().waves_to_spawn;
    ASSERT_EQ(due.size(), 1U);
    EXPECT_EQ(due.front(), static_cast<std::size_t>(phase));
    director.note_spawned(due.front(), {});
    const auto effects = director.advance();
    ASSERT_EQ(effects.cleared_waves.size(), 1U);
  }
  ASSERT_EQ(waves.size(), 4U);
  EXPECT_EQ(waves.front().composition.front().count, 8);
  EXPECT_FALSE(director.all_broken());
  EXPECT_TRUE(Game::Mission::wave_cleared_announcement(waves.front()).contains("5/∞"));
  EXPECT_EQ(director.cleared_wave_count(), 4);
  EXPECT_EQ(director.status()["current"].toInt(), 5);
  EXPECT_EQ(director.status()["seconds_until_next"].toInt(), 30);

  auto fresh = bridge_schedule();
  MissionWaveDirector restored;
  restored.bind(&fresh, &world);
  restored.restore(director.serialize());
  restored.restore(director.serialize());
  EXPECT_TRUE(restored.endless());
  EXPECT_FALSE(restored.preparing_bridge());
  EXPECT_EQ(restored.cleared_wave_count(), 4);
  EXPECT_EQ(fresh.front().composition.front().count, 8);
  EXPECT_EQ(fresh.back().phase_index, 8);
  EXPECT_EQ(fresh.back().phase_count, PendingMissionWave::k_no_last_phase);
  EXPECT_TRUE(restored.advance().waves_to_spawn.empty());
  restored.set_elapsed(90.0F);
  EXPECT_EQ(restored.advance().waves_to_spawn.size(), 1U);
}

TEST(MissionWaveDirectorTest, WardenBarFollowsLivingBossOnly) {
  Engine::Core::World world;
  auto waves = bridge_schedule();
  MissionWaveDirector director;
  director.bind(&waves, &world);
  EXPECT_FALSE(director.status().contains("warden_health"));
  const auto id = spawn_unit(world);
  auto* boss = world.try_get<Engine::Core::UnitComponent>(id);
  boss->spawn_type = Game::Units::SpawnType::IronDragon;
  boss->health = 47;
  world.emplace<Engine::Core::UndeadComponent>(id)->warden_phase = 2;
  director.note_spawned(3, {id});
  const auto status = director.status();
  EXPECT_EQ(status["warden_health"].toInt(), 47);
  EXPECT_EQ(status["warden_max"].toInt(), 100);
  EXPECT_EQ(status["warden_phase"].toInt(), 2);
  kill(world, id);
  EXPECT_FALSE(director.status().contains("warden_health"));
}

TEST(MissionWaveDirectorTest, LastRisingRequiresTheWardenToFall) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{make_wave("the_risen_barrows", 4, 0.0F)};
  waves.front().final_wave = true;
  MissionWaveDirector director;
  director.bind(&waves, &world);
  director.set_elapsed(0.0F);
  ASSERT_EQ(director.advance().waves_to_spawn.size(), 1U);

  auto const units = spawn_into(director, world, 0, 26);
  auto* boss = world.try_get<Engine::Core::UnitComponent>(units[0]);
  ASSERT_NE(boss, nullptr);
  boss->spawn_type = Game::Units::SpawnType::IronDragon;
  for (std::size_t i = 2; i < units.size(); ++i) {
    kill(world, units[i]);
  }
  director.set_elapsed(30.F);
  EXPECT_TRUE(director.advance().cleared_waves.empty());

  kill(world, units[0]);
  director.set_elapsed(31.F);
  EXPECT_EQ(director.advance().cleared_waves.size(), 1U);
}

TEST(MissionWaveDirectorTest, RoutedSurvivorsDoNotHoldAWaveOpen) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{make_wave("roman", 1, 0.0F)};
  set_phase_count(waves, 1);

  MissionWaveDirector director;
  director.bind(&waves, &world);
  director.set_elapsed(0.0F);
  ASSERT_EQ(director.advance().waves_to_spawn.size(), 1U);

  const auto units = spawn_into(director, world, 0, 4);
  kill(world, units[0]);
  kill(world, units[1]);

  director.set_elapsed(5.0F);
  (void)director.advance();
  EXPECT_EQ(director.cleared_wave_count(), 0);

  rout(world, units[2]);
  rout(world, units[3]);
  director.set_elapsed(6.0F);
  (void)director.advance();
  EXPECT_EQ(director.cleared_wave_count(), 1);
}

TEST(MissionWaveDirectorTest, ClearingAPhasePaysItsRewardExactlyOnce) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{make_wave("roman", 1, 0.0F)};
  set_phase_count(waves, 1);
  waves[0].clear_reward.set(Game::Systems::ResourceType::Gold, 200);

  MissionWaveDirector director;
  director.bind(&waves, &world);
  director.set_elapsed(0.0F);
  ASSERT_EQ(director.advance().waves_to_spawn.size(), 1U);

  const auto units = spawn_into(director, world, 0, 4);
  for (const auto entity_id : units) {
    kill(world, entity_id);
  }

  director.set_elapsed(5.0F);
  const auto paid = director.advance();
  EXPECT_EQ(paid.reward.get(Game::Systems::ResourceType::Gold), 200);
  EXPECT_EQ(paid.announcements.size(), 1) << "the last wave is announced once";
  EXPECT_EQ(director.status()["state"].toString(), QStringLiteral("complete"));

  director.set_elapsed(6.0F);
  const auto again = director.advance();
  EXPECT_EQ(again.reward.get(Game::Systems::ResourceType::Gold), 0);
  EXPECT_TRUE(again.announcements.isEmpty());
}

TEST(MissionWaveDirectorTest, PhaseCountsSpanEveryAiInThePhase) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{make_wave("north", 1, 0.0F),
                                        make_wave("south", 1, 0.0F)};
  set_phase_count(waves, 1);

  MissionWaveDirector director;
  director.bind(&waves, &world);
  director.set_elapsed(0.0F);
  ASSERT_EQ(director.advance().waves_to_spawn.size(), 2U);

  const auto north = spawn_into(director, world, 0, 2);
  const auto south = spawn_into(director, world, 1, 2);

  EXPECT_EQ(director.total_wave_count(), 1);

  for (const auto entity_id : north) {
    kill(world, entity_id);
  }
  director.set_elapsed(5.0F);
  (void)director.advance();
  EXPECT_EQ(director.cleared_wave_count(), 0)
      << "one AI's column dying is not the whole phase";

  for (const auto entity_id : south) {
    kill(world, entity_id);
  }
  director.set_elapsed(6.0F);
  (void)director.advance();
  EXPECT_EQ(director.cleared_wave_count(), 1);
}

TEST(MissionWaveDirectorTest, SavedStateSurvivesARoundTrip) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{
      make_wave("roman", 1, 10.0F),
      make_wave(
          "roman", 2, 20.0F, Game::Mission::WaveTriggerMode::AfterPreviousCleared)};
  set_phase_count(waves, 2);

  MissionWaveDirector director;
  director.bind(&waves, &world);
  director.set_elapsed(10.0F);
  ASSERT_EQ(director.advance().waves_to_spawn.size(), 1U);
  const auto units = spawn_into(director, world, 0, 3);
  kill(world, units[0]);

  director.set_elapsed(42.0F);
  (void)director.advance();
  const QJsonObject saved = director.serialize();

  std::vector<PendingMissionWave> restored_waves{
      make_wave("roman", 1, 10.0F),
      make_wave(
          "roman", 2, 20.0F, Game::Mission::WaveTriggerMode::AfterPreviousCleared)};
  set_phase_count(restored_waves, 2);

  MissionWaveDirector restored;
  restored.bind(&restored_waves, &world);
  restored.restore(saved);

  EXPECT_FLOAT_EQ(restored.elapsed(), 42.0F);
  EXPECT_TRUE(restored_waves[0].spawned);
  EXPECT_FALSE(restored_waves[1].spawned);
  EXPECT_EQ(restored_waves[0].spawned_entity_ids.size(), 3U);

  restored.set_elapsed(43.0F);
  EXPECT_TRUE(restored.advance().waves_to_spawn.empty());
}

TEST(MissionWaveDirectorTest, AHeadlessNationSendsNoMoreColumns) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{make_wave("roman", 1, 60.0F),
                                        make_wave("roman", 2, 120.0F)};
  set_phase_count(waves, 2);
  const auto commander = spawn_unit(world);
  world.get_entity(commander)->add_component<Engine::Core::CommanderComponent>();

  MissionWaveDirector director;
  director.bind(&waves, &world);
  director.set_elapsed(1.0F);
  EXPECT_TRUE(director.advance().waves_to_spawn.empty());

  kill(world, commander);
  director.set_elapsed(60.0F);
  const auto effects = director.advance();
  EXPECT_TRUE(effects.waves_to_spawn.empty());
  EXPECT_EQ(effects.announcements.size(), 1)
      << "columns that never marched are not reported broken one by one";
  EXPECT_EQ(director.cleared_wave_count(), 2);

  const QJsonObject saved = director.serialize();
  std::vector<PendingMissionWave> restored_waves{make_wave("roman", 1, 60.0F),
                                                 make_wave("roman", 2, 120.0F)};
  set_phase_count(restored_waves, 2);
  MissionWaveDirector restored;
  restored.bind(&restored_waves, &world);
  restored.restore(saved);
  restored.set_elapsed(130.0F);
  EXPECT_TRUE(restored.advance().waves_to_spawn.empty());
}

TEST(MissionWaveDirectorTest, AnOwnerThatNeverFieldedACommanderKeepsItsSchedule) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{make_wave("roman", 1, 60.0F)};
  set_phase_count(waves, 1);

  MissionWaveDirector director;
  director.bind(&waves, &world);
  director.set_elapsed(60.0F);
  EXPECT_EQ(director.advance().waves_to_spawn.size(), 1U);
}

TEST(MissionWaveDirectorTest, AnUnspawnedWaveKeepsTheCompositionItWasSavedWith) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{make_wave("roman", 1, 10.0F),
                                        make_wave("roman", 2, 20.0F)};
  set_phase_count(waves, 2);

  waves[1].composition[0].count = 8;
  waves[1].baseline_composition = waves[1].composition;
  waves[1].baseline_composition[0].count = 4;

  MissionWaveDirector director;
  director.bind(&waves, &world);
  director.set_elapsed(10.0F);
  (void)director.advance();
  (void)spawn_into(director, world, 0, 4);
  const QJsonObject saved = director.serialize();

  std::vector<PendingMissionWave> restored_waves{make_wave("roman", 1, 10.0F),
                                                 make_wave("roman", 2, 20.0F)};
  set_phase_count(restored_waves, 2);
  restored_waves[1].baseline_composition = restored_waves[1].composition;

  MissionWaveDirector restored;
  restored.bind(&restored_waves, &world);
  restored.restore(saved);

  EXPECT_EQ(restored_waves[1].composition[0].count, 8)
      << "loading a Brutal save rebuilt the coming wave at its authored size";
  EXPECT_EQ(restored_waves[1].baseline_composition[0].count, 4)
      << "the wave no longer knows which of its troops the preset added";
  EXPECT_FALSE(restored_waves[1].spawned);
}

TEST(MissionWaveDirectorTest, RestoringAMismatchedLayoutLeavesTheAuthoredSchedule) {
  Engine::Core::World world;
  std::vector<PendingMissionWave> waves{make_wave("roman", 1, 10.0F)};
  set_phase_count(waves, 1);

  MissionWaveDirector director;
  director.bind(&waves, &world);
  director.set_elapsed(10.0F);
  (void)director.advance();
  spawn_into(director, world, 0, 2);
  const QJsonObject saved = director.serialize();

  std::vector<PendingMissionWave> other_waves{make_wave("carthage", 1, 10.0F)};
  set_phase_count(other_waves, 1);

  MissionWaveDirector restored;
  restored.bind(&other_waves, &world);
  restored.restore(saved);

  EXPECT_FALSE(other_waves[0].spawned);
}

TEST(MissionWaveBuild, AuthoredPhasesGroupWavesAcrossAis) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::WaveComposition composition;
  composition.type = QStringLiteral("spearman");
  composition.count = 4;

  for (const char* id : {"north", "south"}) {
    Game::Mission::AISetup ai;
    ai.id = QString::fromLatin1(id);
    ai.nation = QStringLiteral("roman_republic");
    for (int phase = 1; phase <= 2; ++phase) {
      Game::Mission::Wave wave;

      wave.timing = 100.0F * static_cast<float>(phase) + (id[0] == 'n' ? 0.0F : 7.0F);
      wave.phase = phase;
      wave.composition.push_back(composition);
      ai.waves.push_back(wave);
    }
    mission.ai_setups.push_back(ai);
  }

  Game::Systems::LevelSnapshot level;
  const auto waves = Game::Mission::build_pending_mission_waves(
      {.mission = mission,
       .mission_difficulty = QStringLiteral("normal"),
       .level = level,
       .nations = Game::Session::SessionContext::active().nations()});

  ASSERT_EQ(waves.size(), 4U);
  for (const auto& wave : waves) {
    EXPECT_EQ(wave.phase_count, 2);
  }
  EXPECT_EQ(waves[0].phase_index, 1);
  EXPECT_EQ(waves[1].phase_index, 2);
  EXPECT_EQ(waves[2].phase_index, 1);
  EXPECT_EQ(waves[3].phase_index, 2);
  EXPECT_EQ(waves[0].owner_id, 2);
  EXPECT_EQ(waves[2].owner_id, 3);
}

TEST(MissionWaveBuild, OnlyTheDifficultyThePlayerChoseScalesAWave) {
  const auto warriors = [](const char* chosen, const char* authored) {
    Game::Mission::MissionDefinition mission;
    auto& ai = mission.ai_setups.emplace_back();
    ai.id = QStringLiteral("roman");
    ai.nation = QStringLiteral("roman_republic");
    ai.difficulty = QString::fromLatin1(authored);
    auto& role = ai.waves.emplace_back().composition.emplace_back();
    role.type = QStringLiteral("spearman");
    role.count = 10;

    const Game::Systems::LevelSnapshot level;
    const auto waves = Game::Mission::build_pending_mission_waves(
        {.mission = mission,
         .mission_difficulty = QString::fromLatin1(chosen),
         .level = level,
         .nations = Game::Session::SessionContext::active().nations()});
    return Game::Mission::wave_unit_total(waves.front());
  };

  EXPECT_EQ(warriors("normal", "normal"), 10);
  EXPECT_EQ(warriors("normal", "very_hard"), 10);
  EXPECT_LT(warriors("easy", "normal"), 10);
  EXPECT_GT(warriors("hard", "normal"), 10);
}

TEST(MissionWaveBuild, ArchetypesExpandOnTopOfTheAuthoredComposition) {
  Game::Mission::MissionDefinition mission;
  Game::Mission::AISetup ai;
  ai.id = QStringLiteral("roman");
  ai.nation = QStringLiteral("roman_republic");

  Game::Mission::Wave wave;
  wave.timing = 60.0F;
  wave.archetype = QStringLiteral("cavalry_flank");
  Game::Mission::WaveComposition authored;
  authored.type = QStringLiteral("spearman");
  authored.count = 2;
  wave.composition.push_back(authored);
  ai.waves.push_back(wave);
  mission.ai_setups.push_back(ai);

  Game::Systems::LevelSnapshot level;
  const auto waves = Game::Mission::build_pending_mission_waves(
      {.mission = mission,
       .mission_difficulty = QStringLiteral("normal"),
       .level = level,
       .nations = Game::Session::SessionContext::active().nations()});

  ASSERT_EQ(waves.size(), 1U);
  EXPECT_GT(waves[0].composition.size(), 1U);
  EXPECT_GT(Game::Mission::wave_unit_total(waves[0]), 2);
}

TEST(MissionWaveRuntime, ALoadedMatchContinuesTheSavedPlayTimeWithoutAMission) {
  Game::Mission::MissionWaveRuntime runtime;
  QJsonObject state;
  state.insert(QLatin1String(Game::Mission::MissionWaveRuntime::k_play_time_key),
               1080.0);
  runtime.restore({}, state);
  EXPECT_FLOAT_EQ(runtime.elapsed(), 1080.0F)
      << "a skirmish save has no mission waves, but its play time must carry on";

  runtime.restore({}, QJsonObject{});
  EXPECT_FLOAT_EQ(runtime.elapsed(), 0.0F);
}

TEST(MissionWaveBuild, HistoricalMissionsScheduleTheirObjectivesAndDetachments) {
  struct Scenario {
    const char* id;
    int phases;
    int arrival;
    int warriors;
    const char* primary;
  };
  for (const Scenario scenario : {
           Scenario{"crossing_the_rhone", 1, 40, 3, "capture_structures"},
           Scenario{"crossing_the_alps", 6, 0, 0, "accumulate_resources"},
           Scenario{"battle_of_ticino", 5, 0, 0, "capture_structures"},
           Scenario{"battle_of_trebia", 3, 150, 4, "survive_waves"},
           Scenario{"storming_of_victumulae", 2, 0, 0, "capture_structures"},
           Scenario{"battle_of_trasimene", 3, 0, 0, "capture_structures"},
           Scenario{"battle_of_cannae", 5, 0, 0, "capture_structures"},
           Scenario{"campania_campaign", 3, 0, 0, "survive_waves"},
           Scenario{"hannibal_ad_portas", 5, 270, 2, "survive_waves"},
           Scenario{"hannibal_comes_home", 5, 0, 0, "survive_waves"},
           Scenario{"battle_of_zama", 6, 0, 0, "capture_structures"},
       }) {
    SCOPED_TRACE(scenario.id);
    Game::Mission::MissionDefinition mission;
    const auto path = QCoreApplication::applicationDirPath() +
                      "/../../assets/missions/" + scenario.id + ".json";
    ASSERT_TRUE(Game::Mission::MissionLoader::load_from_json_file(path, mission));
    const auto rules = Game::Mission::build_victory_rules(mission);
    ASSERT_FALSE(rules.victory_rules.empty());
    EXPECT_EQ(rules.victory_rules.front().id, scenario.primary);
    EXPECT_EQ(rules.require_all_victory_rules,
              mission.id != "hannibal_ad_portas" &&
                  mission.id != "hannibal_comes_home");
    const auto events = Game::Mission::build_pending_mission_events(mission);
    ASSERT_FALSE(events.empty());
    EXPECT_EQ(events.size(), mission.events.size());
    EXPECT_EQ(rules.victory_rules.size(), mission.victory_conditions.size());
    EXPECT_EQ(rules.optional_rules.size(), mission.optional_objectives.size());
    EXPECT_EQ(rules.defeat_rules.size(), mission.defeat_conditions.size());
    EXPECT_TRUE(std::any_of(
        rules.defeat_rules.begin(), rules.defeat_rules.end(), [](const auto& entry) {
          return std::holds_alternative<Game::Systems::NoCommanderDefeatRule>(
              entry.rule);
        }));
    if (mission.id == "crossing_the_alps") {
      using Game::Systems::ResourceType;
      const auto stores = mission.victory_conditions.front().resources;
      ASSERT_TRUE(stores);
      EXPECT_EQ(stores->get(ResourceType::Wood), 400);
      EXPECT_EQ(stores->get(ResourceType::Stone), 175);
      EXPECT_EQ(stores->get(ResourceType::Iron), 135);
    }
    if (mission.id == "storming_of_victumulae") {
      ASSERT_FALSE(mission.stages.empty());
      EXPECT_EQ(mission.stages.front().required_count, 2);
      EXPECT_EQ(mission.stages.front().structure_types,
                (std::vector<QString>{"ram", "siege_tower"}));
    }
    if (mission.id == "battle_of_trasimene") {
      EXPECT_EQ(mission.defeat_conditions.front().duration, 1200.0F);
    }
    Game::Systems::LevelSnapshot level;
    auto waves = Game::Mission::build_pending_mission_waves(
        {.mission = mission,
         .mission_difficulty = QStringLiteral("normal"),
         .level = level,
         .nations = Game::Session::SessionContext::active().nations()});
    ASSERT_FALSE(waves.empty());
    EXPECT_EQ(waves.front().phase_count, scenario.phases);
    for (const auto& objective : rules.optional_rules) {
      if (auto* wave =
              std::get_if<Game::Systems::SurviveWavesVictoryRule>(&objective.rule)) {
        EXPECT_LE(wave->required_wave_count, scenario.phases);
      }
    }
    if (!scenario.arrival) {
      EXPECT_FALSE(waves.front().clear_reward.empty());
      continue;
    }
    const auto& allies = waves.back();
    ASSERT_TRUE(allies.reinforcement);
    EXPECT_EQ(allies.owner_id, 1);
    int count = 0;
    for (const auto& group : allies.composition) {
      count += group.count;
    }
    EXPECT_EQ(count, scenario.warriors);
    Engine::Core::World world;
    MissionWaveDirector director;
    director.bind(&waves, &world);
    auto restored_waves = waves;
    EXPECT_EQ(director.total_wave_count(), scenario.phases);
    auto arriving = [&](float time) {
      director.set_elapsed(time);
      const auto due = director.advance().waves_to_spawn;
      return std::find(due.begin(), due.end(), waves.size() - 1) != due.end();
    };
    EXPECT_FALSE(arriving(scenario.arrival - 1));
    EXPECT_TRUE(arriving(scenario.arrival));
    spawn_into(director, world, waves.size() - 1, count);
    EXPECT_FALSE(arriving(scenario.arrival + 1));
    MissionWaveDirector restored;
    restored.bind(&restored_waves, &world);
    restored.restore(director.serialize());
    EXPECT_TRUE(restored_waves.back().spawned);
    EXPECT_EQ(restored_waves.back().spawned_entity_ids, allies.spawned_entity_ids);
    const auto due = restored.advance().waves_to_spawn;
    EXPECT_EQ(std::count(due.begin(), due.end(), waves.size() - 1), 0);
  }
}
