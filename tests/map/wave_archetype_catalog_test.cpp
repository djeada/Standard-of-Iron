#include <QCoreApplication>
#include <QDir>
#include <QTemporaryFile>

#include <gtest/gtest.h>

#include "game/map/mission_definition.h"
#include "game/map/mission_loader.h"
#include "game/map/wave_archetype_catalog.h"

using namespace Game::Mission;

namespace {

auto total_units(const std::vector<WaveComposition>& composition) -> int {
  int total = 0;
  for (const auto& entry : composition) {
    total += entry.count;
  }
  return total;
}

auto write_mission(const QString& body) -> QString {

  QTemporaryFile file(QDir::temp().filePath("soi_wave_XXXXXX.json"));
  file.setAutoRemove(false);
  if (!file.open()) {
    return {};
  }
  file.write(body.toUtf8());
  file.close();
  return file.fileName();
}

} // namespace

TEST(WaveArchetypeCatalog, BuiltInArchetypesExpandToRealSpawnTypes) {
  const auto& catalog = WaveArchetypeCatalog::instance();

  for (const auto& id : catalog.ids()) {
    const auto* archetype = catalog.find(id);
    ASSERT_NE(archetype, nullptr) << id.toStdString();
    EXPECT_FALSE(archetype->composition.empty()) << id.toStdString();
    for (const auto& entry : archetype->composition) {
      EXPECT_FALSE(entry.type.isEmpty()) << id.toStdString();
      EXPECT_GT(entry.count, 0) << id.toStdString();
    }
  }

  EXPECT_NE(catalog.find(QStringLiteral("assault")), nullptr);
  EXPECT_NE(catalog.find(QStringLiteral("ASSAULT")), nullptr);
  EXPECT_EQ(catalog.find(QStringLiteral("no_such_archetype")), nullptr);
}

TEST(WaveArchetypeCatalog, AWaveIsScaledAsAWholeAndNoRoleIsLost) {
  std::vector<WaveComposition> source;
  for (const int count : {1, 3, 5}) {
    WaveComposition role;
    role.type = QStringLiteral("spearman");
    role.count = count;
    source.push_back(role);
  }

  EXPECT_EQ(total_units(scale_wave_composition(source, 1.0F)), 9);
  EXPECT_EQ(total_units(scale_wave_composition(source, 2.0F)), 18);

  const auto hard = scale_wave_composition(source, 1.5F);
  ASSERT_EQ(hard.size(), 3U);
  EXPECT_EQ(hard[0].count, 2);
  EXPECT_EQ(hard[1].count, 4) << "it gives back what the first role gained";
  EXPECT_EQ(hard[2].count, 8);

  for (const auto& role : scale_wave_composition(source, 0.1F)) {
    EXPECT_GE(role.count, 1);
  }
}

TEST(WaveArchetypeCatalog, DifficultyScalesTheEscortAroundTheCinderWarden) {
  std::vector<WaveComposition> wave(3);
  wave[0].type = QStringLiteral("skeleton_swordsman");
  wave[0].count = 3;
  wave[1].type = QStringLiteral("iron_dragon");
  wave[1].elite = true;
  wave[1].title = QStringLiteral("The Cinder Warden");
  wave[2].type = QStringLiteral("grave_priest");
  wave[2].count = 3;

  const auto hard = scale_wave_composition(wave, 1.5F);
  ASSERT_EQ(hard.size(), 3U);
  EXPECT_EQ(hard[0].count, 5);
  EXPECT_EQ(hard[1].count, 1);
  EXPECT_EQ(hard[2].count, 4) << "rounding carries across the dragon";
  const auto very_hard = scale_wave_composition(wave, 2.F);
  EXPECT_EQ(very_hard[1].count, 1);
  EXPECT_TRUE(very_hard[1].elite);
  EXPECT_EQ(very_hard[1].title, wave[1].title);
  EXPECT_EQ(total_units(very_hard), 13);

  wave[1].count = 2;
  const auto smaller = scale_wave_composition(wave, .5F);
  EXPECT_EQ(smaller[1].count, 2);
}

TEST(WaveArchetypeCatalog, ElitesAndTitlesSurviveScaling) {
  std::vector<WaveComposition> source;
  WaveComposition guard;
  guard.type = QStringLiteral("swordsman");
  guard.count = 4;
  guard.elite = true;
  guard.title = QStringLiteral("Consular guard");
  source.push_back(guard);

  const auto scaled = scale_wave_composition(source, 2.0F);

  ASSERT_EQ(scaled.size(), 1U);
  EXPECT_EQ(scaled[0].count, 8);
  EXPECT_TRUE(scaled[0].elite);
  EXPECT_EQ(scaled[0].title, QStringLiteral("Consular guard"));
}

TEST(MissionLoaderWaves, ParsesStateDrivenTriggerFields) {
  const QString path = write_mission(R"({
    "id": "wave_fields",
    "title": "Wave fields",
    "summary": "",
    "map_path": ":/assets/maps/map_forest.json",
    "ai_setups": [
      {
        "id": "roman_column",
        "nation": "roman_republic",
        "faction": "roman",
        "color": "red",
        "waves": [
          {
            "timing": 60.0,
            "phase": 2,
            "label": "Second crossing",
            "trigger": "after_previous_cleared",
            "grace_seconds": 30.0,
            "warning_seconds": 12.0,
            "archetype": "assault",
            "entry_points": [{"x": 10, "z": 20}, {"x": 30, "z": 40}],
            "clear_reward": {"gold": 150, "food": 75},
            "composition": [
              {"type": "swordsman", "count": 3, "elite": true, "title": "Guard"}
            ]
          }
        ]
      }
    ],
    "victory_conditions": [{"type": "destroy_all_enemies", "description": "win"}]
  })");
  ASSERT_FALSE(path.isEmpty());

  MissionDefinition mission;
  QString error;
  ASSERT_TRUE(MissionLoader::load_from_json_file(path, mission, &error))
      << error.toStdString();
  ASSERT_EQ(mission.ai_setups.size(), 1U);

  const auto& ai = mission.ai_setups[0];
  ASSERT_EQ(ai.waves.size(), 1U);

  const auto& wave = ai.waves[0];
  EXPECT_EQ(wave.trigger, WaveTriggerMode::AfterPreviousCleared);
  EXPECT_FLOAT_EQ(wave.grace_seconds, 30.0F);
  EXPECT_FLOAT_EQ(wave.warning_seconds, 12.0F);
  EXPECT_EQ(wave.archetype, QStringLiteral("assault"));
  EXPECT_EQ(wave.label, QStringLiteral("Second crossing"));
  ASSERT_TRUE(wave.phase.has_value());
  EXPECT_EQ(*wave.phase, 2);
  EXPECT_EQ(wave.clear_reward.get(Game::Systems::ResourceType::Gold), 150);
  EXPECT_EQ(wave.clear_reward.get(Game::Systems::ResourceType::Food), 75);
  ASSERT_EQ(wave.entry_points.size(), 2U);
  EXPECT_EQ(wave.resolved_entry_points().size(), 2U);
  ASSERT_EQ(wave.composition.size(), 1U);
  EXPECT_TRUE(wave.composition[0].elite);
  EXPECT_EQ(wave.composition[0].title, QStringLiteral("Guard"));

  QFile::remove(path);
}

TEST(MissionLoaderWaves, OmittedTriggerFieldsFallBackToTheTimedSchedule) {
  const QString path = write_mission(R"({
    "id": "legacy_waves",
    "title": "Legacy waves",
    "summary": "",
    "map_path": ":/assets/maps/map_forest.json",
    "ai_setups": [
      {
        "id": "roman_column",
        "nation": "roman_republic",
        "faction": "roman",
        "color": "red",
        "waves": [
          {
            "timing": 120.0,
            "entry_point": {"x": 5, "z": 6},
            "composition": [{"type": "spearman", "count": 4}]
          }
        ]
      }
    ],
    "victory_conditions": [{"type": "destroy_all_enemies", "description": "win"}]
  })");
  ASSERT_FALSE(path.isEmpty());

  MissionDefinition mission;
  QString error;
  ASSERT_TRUE(MissionLoader::load_from_json_file(path, mission, &error))
      << error.toStdString();
  ASSERT_EQ(mission.ai_setups.size(), 1U);
  ASSERT_EQ(mission.ai_setups[0].waves.size(), 1U);

  const auto& wave = mission.ai_setups[0].waves[0];
  EXPECT_EQ(wave.trigger, WaveTriggerMode::Time);
  EXPECT_FLOAT_EQ(wave.grace_seconds, k_default_wave_grace_seconds);
  EXPECT_FLOAT_EQ(wave.warning_seconds, k_default_wave_warning_seconds);
  EXPECT_FALSE(wave.phase.has_value());
  EXPECT_TRUE(wave.archetype.isEmpty());
  EXPECT_TRUE(wave.clear_reward.empty());
  EXPECT_TRUE(wave.entry_points.empty());
  ASSERT_EQ(wave.resolved_entry_points().size(), 1U);
  EXPECT_FLOAT_EQ(wave.resolved_entry_points()[0].x, 5.0F);

  QFile::remove(path);
}
