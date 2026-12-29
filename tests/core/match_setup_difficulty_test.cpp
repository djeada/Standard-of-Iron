#include <QObject>
#include <QSettings>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>

#include <gtest/gtest.h>
#include <memory>
#include <mutex>
#include <optional>

#include "app/core/client_context.h"
#include "app/viewmodels/match_setup_view_model.h"
#include "game/mission/campaign_manager.h"
#include "game/mission/difficulty_profile.h"
#include "utils/resource_utils.h"

namespace {

constexpr char k_mission_file[] = ":/assets/missions/hold_the_sallow_ford.json";

class StubClientHost : public App::Core::ClientHost {
public:
  void ensure_initialized() override {}

  auto lock_frame() -> std::unique_lock<std::recursive_mutex> override {
    return std::unique_lock<std::recursive_mutex>(m_frame_mutex);
  }

  void set_cursor_mode(CursorMode) override {}

private:
  std::recursive_mutex m_frame_mutex;
};

class MatchSetupDifficultyTest : public ::testing::Test {
protected:
  void SetUp() override {
    QSettings::setPath(
        QSettings::IniFormat, QSettings::UserScope, m_settings_dir.path());
    m_context.campaign = &m_campaign;
    m_context.local_owner_id = 1;
    m_setup = std::make_unique<App::ViewModels::MatchSetupViewModel>(m_context, m_host);
  }

  void TearDown() override { m_setup.reset(); }

  [[nodiscard]] static auto mission_path() -> QString {
    return Utils::Resources::resolve_resource_path(QString::fromLatin1(k_mission_file));
  }

  QTemporaryDir m_settings_dir;
  StubClientHost m_host;
  CampaignManager m_campaign;
  App::Core::ClientContext m_context;
  std::unique_ptr<App::ViewModels::MatchSetupViewModel> m_setup;
};

TEST_F(MatchSetupDifficultyTest, ThePresetListIsTheOneTheBalanceContractDescribes) {
  const QVariantList presets = m_setup->difficulty_presets();
  ASSERT_EQ(presets.size(), Game::Mission::k_difficulty_preset_count);

  const QStringList ids{"easy", "normal", "hard", "very_hard"};
  for (int i = 0; i < presets.size(); ++i) {
    const QVariantMap preset = presets.at(i).toMap();
    EXPECT_EQ(preset.value("id").toString(), ids.at(i));
    EXPECT_GT(preset.value("resource_multiplier").toFloat(), 0.0F);
    EXPECT_GT(preset.value("unit_multiplier").toFloat(), 0.0F);
    EXPECT_GT(preset.value("wave_multiplier").toFloat(), 0.0F);
  }

  const QVariantMap hard = m_setup->difficulty_preset(QStringLiteral("hard"));
  EXPECT_FLOAT_EQ(hard.value("resource_multiplier").toFloat(), 1.5F);
  EXPECT_FLOAT_EQ(hard.value("wave_multiplier").toFloat(), 1.5F);
  EXPECT_FALSE(hard.value("is_baseline").toBool());
  EXPECT_TRUE(m_setup->difficulty_preset(QStringLiteral("normal"))
                  .value("is_baseline")
                  .toBool());
}

TEST_F(MatchSetupDifficultyTest, AFreshProfileStartsOnNormal) {
  EXPECT_EQ(m_setup->preferred_difficulty(), QStringLiteral("normal"));
  EXPECT_EQ(m_setup->normalize_difficulty(QStringLiteral("brutal")),
            QStringLiteral("very_hard"));
  EXPECT_EQ(m_setup->normalize_difficulty(QStringLiteral("nonsense")),
            QStringLiteral("normal"));
}

TEST_F(MatchSetupDifficultyTest, TheChosenPresetIsRememberedForTheNextLaunch) {
  int remembered = 0;
  QObject::connect(m_setup.get(),
                   &App::ViewModels::MatchSetupViewModel::preferred_difficulty_changed,
                   m_setup.get(),
                   [&remembered]() { ++remembered; });
  m_setup->set_preferred_difficulty(QStringLiteral("brutal"));
  EXPECT_EQ(remembered, 1);
  EXPECT_EQ(m_setup->preferred_difficulty(), QStringLiteral("very_hard"));

  m_setup->set_preferred_difficulty(QStringLiteral("very_hard"));
  EXPECT_EQ(remembered, 1) << "choosing the same preset again is not a change";

  App::ViewModels::MatchSetupViewModel reopened(m_context, m_host);
  EXPECT_EQ(reopened.preferred_difficulty(), QStringLiteral("very_hard"))
      << "the preset survives a relaunch of the menu";
}

TEST_F(MatchSetupDifficultyTest, AMissionLaunchCarriesThePresetIntoTheMatch) {
  int launched = 0;
  QObject::connect(m_setup.get(),
                   &App::ViewModels::MatchSetupViewModel::launch_requested,
                   m_setup.get(),
                   [&launched](const App::Core::MatchLaunch&) { ++launched; });

  m_setup->start_mission_file(mission_path(), QStringLiteral("hard"));
  ASSERT_EQ(launched, 1);
  EXPECT_EQ(m_campaign.current_mission_context().difficulty, QStringLiteral("hard"));
  EXPECT_EQ(m_setup->active_difficulty(), QStringLiteral("hard"));
  EXPECT_EQ(m_setup->preferred_difficulty(), QStringLiteral("hard"))
      << "starting a mission remembers what was chosen";
}

TEST_F(MatchSetupDifficultyTest, AnOmittedPresetFallsBackToTheRememberedOne) {
  m_setup->set_preferred_difficulty(QStringLiteral("very_hard"));
  m_setup->start_mission_file(mission_path());
  EXPECT_EQ(m_campaign.current_mission_context().difficulty,
            QStringLiteral("very_hard"));
}

TEST_F(MatchSetupDifficultyTest, FightingTheSameBattleAgainKeepsItsPreset) {
  m_setup->start_mission_file(mission_path(), QStringLiteral("easy"));
  ASSERT_TRUE(m_setup->can_restart());

  m_setup->set_preferred_difficulty(QStringLiteral("very_hard"));
  ASSERT_TRUE(m_setup->restart_current_match());
  EXPECT_EQ(m_campaign.current_mission_context().difficulty, QStringLiteral("easy"))
      << "a replay reruns the battle that was fought, not the one now selected";
  EXPECT_EQ(m_setup->preferred_difficulty(), QStringLiteral("very_hard"))
      << "fighting it again is no new choice of difficulty";
}

TEST_F(MatchSetupDifficultyTest, SwappedRematchPreservesSidesAndBattleSettings) {
  const QVariantList seats{
      QVariantMap{
          {"player_id", 1}, {"team_id", 1}, {"isHuman", true}, {"baseKey", "a"}},
      QVariantMap{
          {"player_id", 2}, {"team_id", 1}, {"isHuman", false}, {"baseKey", "b"}},
      QVariantMap{
          {"player_id", 3}, {"team_id", 2}, {"isHuman", false}, {"baseKey", "c"}}};
  const QVariantMap options{
      {"mode", "domination"}, {"checkpointIncome", true}, {"wood", 600}, {"squads", 4}};
  m_setup->start_skirmish("map.json", seats, {{"skirmishRules", options}});
  EXPECT_EQ(m_setup->skirmish_mode(), QStringLiteral("domination"));
  EXPECT_TRUE(m_setup->checkpoint_income());
  ASSERT_TRUE(m_setup->can_swap_bases());
  ASSERT_TRUE(m_setup->prepare_swapped_rematch());
  const auto swapped = m_setup->current_launch()->player_configs;
  ASSERT_EQ(swapped.size(), 3);
  EXPECT_EQ(swapped[0].toMap().value("baseKey").toString(), QStringLiteral("c"));
  EXPECT_EQ(swapped[1], seats[1]);
  EXPECT_EQ(swapped[2].toMap().value("baseKey").toString(), QStringLiteral("a"));
  EXPECT_EQ(swapped[0].toMap().value("skirmishRules").toMap(), options);
  EXPECT_EQ(swapped[0].toMap().value("player_id").toInt(), 1);
  m_setup->set_current_launch(std::nullopt);
  EXPECT_FALSE(m_setup->can_swap_bases());
  EXPECT_FALSE(m_setup->checkpoint_income());
}

TEST_F(MatchSetupDifficultyTest, ALoadedBattleIsTheOneThatIsFoughtAgain) {
  App::Core::MatchLaunch last;
  int availability_changes = 0;
  QObject::connect(m_setup.get(),
                   &App::ViewModels::MatchSetupViewModel::launch_requested,
                   m_setup.get(),
                   [&last](const App::Core::MatchLaunch& launch) { last = launch; });
  QObject::connect(m_setup.get(),
                   &App::ViewModels::MatchSetupViewModel::can_restart_changed,
                   m_setup.get(),
                   [&availability_changes]() { ++availability_changes; });

  m_setup->start_skirmish("forest.json");
  EXPECT_EQ(availability_changes, 1);
  const QVariantList seats{QVariantMap{{"player_id", 2}, {"isHuman", true}}};
  m_setup->set_current_launch(
      App::Core::MatchLaunch{.kind = QStringLiteral("skirmish"),
                             .reference = QStringLiteral("mountain.json"),
                             .map_path = QStringLiteral("mountain.json"),
                             .player_configs = seats,
                             .starting_gold = 2000});
  ASSERT_TRUE(m_setup->restart_current_match());
  EXPECT_EQ(last.map_path, QStringLiteral("mountain.json"))
      << "the battle before the loaded one was started";
  EXPECT_EQ(last.player_configs, seats);
  EXPECT_EQ(last.starting_gold, 2000);
  EXPECT_EQ(availability_changes, 1);

  m_setup->set_current_launch(std::nullopt);
  EXPECT_FALSE(m_setup->can_restart());
  EXPECT_FALSE(m_setup->restart_current_match());
  EXPECT_EQ(availability_changes, 2);
}

TEST_F(MatchSetupDifficultyTest, ASkirmishNamesItsMapWhereverTheGameIsInstalled) {
  App::Core::MatchLaunch last;
  QObject::connect(m_setup.get(),
                   &App::ViewModels::MatchSetupViewModel::launch_requested,
                   m_setup.get(),
                   [&last](const App::Core::MatchLaunch& launch) { last = launch; });
  const QString shipped = QStringLiteral(":/assets/maps/map_rivers.json");
  const QString installed = Utils::Resources::resolve_resource_path(shipped);
  ASSERT_NE(installed, shipped);
  m_setup->start_skirmish(installed);
  EXPECT_EQ(last.map_path, shipped)
      << "a save of this battle breaks when the game's folder moves";
  EXPECT_EQ(last.reference, shipped);

  const QString own_map = m_settings_dir.filePath(QStringLiteral("own.json"));
  m_setup->start_skirmish(own_map);
  EXPECT_EQ(last.map_path, own_map);
}

TEST_F(MatchSetupDifficultyTest, RestartKeepsTheSettlementButDoesNotRecordAgain) {
  App::Core::MatchLaunch last;
  QObject::connect(m_setup.get(),
                   &App::ViewModels::MatchSetupViewModel::launch_requested,
                   m_setup.get(),
                   [&last](const App::Core::MatchLaunch& launch) { last = launch; });
  const QVariantList seats{QVariantMap{{"player_id", 2}, {"isHuman", true}}};
  m_setup->start_skirmish(
      "forest.json", seats, {{"economy_only", true}, {"record_replay", true}});
  EXPECT_TRUE(last.record_replay);
  ASSERT_TRUE(m_setup->restart_current_match());
  EXPECT_TRUE(last.economy_only);
  EXPECT_EQ(last.player_configs, seats);
  EXPECT_FALSE(last.record_replay);
  m_setup->start_skirmish("forest.json", seats);
  EXPECT_FALSE(last.economy_only);
}

TEST_F(MatchSetupDifficultyTest, ASkirmishCarriesAPresetPerOpponentSlot) {
  QVariantList configs;
  QVariantMap human;
  human.insert("player_id", 1);
  human.insert("isHuman", true);
  human.insert("difficulty", QString());
  configs.append(human);
  QVariantMap first_cpu;
  first_cpu.insert("player_id", 2);
  first_cpu.insert("isHuman", false);
  first_cpu.insert("difficulty", QStringLiteral("hard"));
  configs.append(first_cpu);
  QVariantMap second_cpu;
  second_cpu.insert("player_id", 3);
  second_cpu.insert("isHuman", false);
  second_cpu.insert("difficulty", QStringLiteral("brutal"));
  configs.append(second_cpu);

  int launched = 0;
  QObject::connect(m_setup.get(),
                   &App::ViewModels::MatchSetupViewModel::launch_requested,
                   m_setup.get(),
                   [&launched](const App::Core::MatchLaunch&) { ++launched; });
  m_setup->start_skirmish(QStringLiteral("assets/maps/map_forest.json"), configs);
  ASSERT_EQ(launched, 1);

  Game::Mission::MatchDifficulty difficulty;
  for (const QVariant& entry : configs) {
    const QVariantMap config = entry.toMap();
    if (config.value("isHuman").toBool() ||
        config.value("difficulty").toString().isEmpty()) {
      continue;
    }
    difficulty.set_owner(config.value("player_id").toInt(),
                         config.value("difficulty").toString());
  }
  EXPECT_EQ(difficulty.id_for(1), QStringLiteral("normal"));
  EXPECT_EQ(difficulty.id_for(2), QStringLiteral("hard"));
  EXPECT_EQ(difficulty.id_for(3), QStringLiteral("very_hard"));
}

} // namespace
