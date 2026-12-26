#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QString>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>

#include <gtest/gtest.h>
#include <memory>

#include "game/map/mission_context.h"
#include "game/mission/campaign_manager.h"
#include "game/mods/mod_registry.h"
#include "game/systems/persistence/save_load_service.h"

namespace {

constexpr const char* k_campaign_id = "second_punic_war";
constexpr const char* k_first_mission = "crossing_the_rhone";
constexpr const char* k_second_mission = "crossing_the_alps";
constexpr const char* k_final_mission = "battle_of_zama";

class CampaignManagerTest : public ::testing::Test {
protected:
  static void SetUpTestSuite() {
    QStandardPaths::setTestModeEnabled(true);
    s_saved_application_name = QCoreApplication::applicationName();
    const QString base = s_saved_application_name.isEmpty()
                             ? QStringLiteral("StandardOfIron")
                             : s_saved_application_name;
    QCoreApplication::setApplicationName(QStringLiteral("%1-campaign-tests-%2")
                                             .arg(base)
                                             .arg(QCoreApplication::applicationPid()));
  }

  static void TearDownTestSuite() {
    QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .removeRecursively();
    QCoreApplication::setApplicationName(s_saved_application_name);
    QStandardPaths::setTestModeEnabled(false);
  }

  void SetUp() override {

    QDir(Game::Systems::SaveLoadService::saves_directory()).removeRecursively();
    service = std::make_unique<Game::Systems::SaveLoadService>();

    const QVariantList campaigns = service->list_campaigns();
    ASSERT_FALSE(campaigns.isEmpty()) << "no campaigns were discovered";

    manager = std::make_unique<CampaignManager>();
    manager->set_save_service(service.get());
    manager->set_available_campaigns(campaigns);
  }

  void TearDown() override {
    manager.reset();
    if (service) {
      service->shutdown();
      service.reset();
    }
    QDir(Game::Systems::SaveLoadService::saves_directory()).removeRecursively();
  }

  void win(const char* mission_id, const QString& difficulty = QString()) {
    int player_id = 1;
    manager->start_campaign_mission(
        QStringLiteral("%1/%2").arg(QLatin1String(k_campaign_id),
                                    QLatin1String(mission_id)),
        player_id,
        difficulty);
    ASSERT_EQ(manager->current_mission_id(), QLatin1String(mission_id))
        << "mission " << mission_id << " did not load";
    manager->mark_current_mission_completed();
  }

  [[nodiscard]] auto mission_ids() const -> QStringList {
    QStringList ids;
    for (const QVariant& entry : service->list_campaigns()) {
      const QVariantMap campaign = entry.toMap();
      if (campaign.value(QStringLiteral("id")).toString() !=
          QLatin1String(k_campaign_id)) {
        continue;
      }
      for (const QVariant& mission :
           campaign.value(QStringLiteral("missions")).toList()) {
        ids.append(mission.toMap().value(QStringLiteral("mission_id")).toString());
      }
    }
    return ids;
  }

  [[nodiscard]] auto mission_state(const QString& mission_id) const -> QVariantMap {
    for (const QVariant& entry :
         service->get_campaign_mission_progress(QLatin1String(k_campaign_id))) {
      const QVariantMap row = entry.toMap();
      if (row.value(QStringLiteral("mission_id")).toString() == mission_id) {
        return row;
      }
    }
    return {};
  }

  // What the campaign screen reads for one mission after the list is reloaded.
  [[nodiscard]] auto listed_mission(const char* mission_id) -> QVariantMap {
    manager->set_available_campaigns(service->list_campaigns());
    for (const QVariant& entry : manager->available_campaigns()) {
      const QVariantMap campaign = entry.toMap();
      if (campaign.value(QStringLiteral("id")).toString() !=
          QLatin1String(k_campaign_id)) {
        continue;
      }
      for (const QVariant& mission :
           campaign.value(QStringLiteral("missions")).toList()) {
        if (mission.toMap().value(QStringLiteral("mission_id")).toString() ==
            QLatin1String(mission_id)) {
          return mission.toMap();
        }
      }
    }
    return {};
  }

  [[nodiscard]] auto won_on(const char* mission_id) -> QString {
    return listed_mission(mission_id)
        .value(QStringLiteral("completed_difficulty"))
        .toString();
  }

  std::unique_ptr<Game::Systems::SaveLoadService> service;
  std::unique_ptr<CampaignManager> manager;
  static QString s_saved_application_name;
};

QString CampaignManagerTest::s_saved_application_name;

TEST_F(CampaignManagerTest, WinningTheOpeningMissionDoesNotFinishTheCampaign) {
  win(k_first_mission);

  EXPECT_FALSE(manager->campaign_completed())
      << "mission one of the war ended the whole campaign";
  EXPECT_TRUE(mission_state(QLatin1String(k_first_mission))
                  .value(QStringLiteral("completed"))
                  .toBool());
  EXPECT_TRUE(mission_state(QLatin1String(k_second_mission))
                  .value(QStringLiteral("unlocked"))
                  .toBool());
  EXPECT_FALSE(mission_state(QLatin1String(k_second_mission))
                   .value(QStringLiteral("completed"))
                   .toBool());
}

TEST_F(CampaignManagerTest, TheCampaignOnlyCompletesAfterTheFinalMission) {
  const QStringList ids = mission_ids();
  ASSERT_GT(ids.size(), 1);
  ASSERT_EQ(ids.last(), QLatin1String(k_final_mission));

  for (int i = 0; i < ids.size() - 1; ++i) {
    win(ids[i].toUtf8().constData());
    EXPECT_FALSE(manager->campaign_completed())
        << "the campaign ended early at " << ids[i].toStdString();
  }

  win(k_final_mission);
  EXPECT_TRUE(manager->campaign_completed())
      << "clearing the last mission did not finish the campaign";
  EXPECT_TRUE(service->get_campaign_progress(QLatin1String(k_campaign_id))
                  .value(QStringLiteral("completed"))
                  .toBool());
}

TEST_F(CampaignManagerTest, StartingAnotherMissionClearsTheCompletionBanner) {
  for (const QString& id : mission_ids()) {
    win(id.toUtf8().constData());
  }
  ASSERT_TRUE(manager->campaign_completed());

  int player_id = 1;
  manager->start_campaign_mission(
      QStringLiteral("%1/%2").arg(QLatin1String(k_campaign_id),
                                  QLatin1String(k_first_mission)),
      player_id);
  EXPECT_FALSE(manager->campaign_completed());
}

TEST_F(CampaignManagerTest, ReplayingAFinishedCampaignKeepsItFinished) {
  for (const QString& id : mission_ids()) {
    win(id.toUtf8().constData());
  }
  ASSERT_TRUE(manager->campaign_completed());

  win(k_first_mission);

  EXPECT_TRUE(manager->campaign_completed())
      << "replaying mission one un-finished the campaign";
  for (const QString& id : mission_ids()) {
    EXPECT_TRUE(mission_state(id).value(QStringLiteral("completed")).toBool())
        << id.toStdString() << " lost its completion";
  }
}

TEST_F(CampaignManagerTest, DuplicateVictoriesDoNotAdvanceTwice) {
  win(k_first_mission);
  const QStringList ids = mission_ids();
  ASSERT_GT(ids.size(), 2);

  manager->mark_current_mission_completed();

  EXPECT_FALSE(mission_state(ids[2]).value(QStringLiteral("unlocked")).toBool())
      << "a repeated win unlocked two missions";
  EXPECT_FALSE(manager->campaign_completed());
}

TEST_F(CampaignManagerTest, ASkirmishNeverTouchesCampaignProgress) {
  manager->set_skirmish_context(QStringLiteral("assets/maps/map_forest.json"));
  manager->mark_current_mission_completed();

  EXPECT_FALSE(manager->campaign_completed());
  for (const QString& id : mission_ids()) {
    EXPECT_FALSE(mission_state(id).value(QStringLiteral("completed")).toBool())
        << id.toStdString() << " was completed by a skirmish";
  }
}

TEST_F(CampaignManagerTest, AMissionPathWithoutACampaignIsRejected) {
  int player_id = 1;
  manager->start_campaign_mission(QLatin1String(k_first_mission), player_id);

  EXPECT_TRUE(manager->current_mission_id().isEmpty())
      << "a bare mission id was accepted as a campaign path";
  EXPECT_TRUE(manager->current_campaign_id().isEmpty());
}

} // namespace

TEST_F(CampaignManagerTest, LoadingACampaignSaveRestoresTheMissionItWasIn) {
  Game::Mission::MissionContext context;
  context.mode = QStringLiteral("campaign");
  context.campaign_id = QLatin1String(k_campaign_id);
  context.mission_id = QLatin1String(k_first_mission);
  context.difficulty = QStringLiteral("normal");

  manager->restore_mission_context(context);

  EXPECT_EQ(manager->current_campaign_id(), QLatin1String(k_campaign_id));
  EXPECT_EQ(manager->current_mission_id(), QLatin1String(k_first_mission));
  ASSERT_TRUE(manager->current_mission_definition().has_value())
      << "without the mission definition a loaded save has no victory conditions";
  EXPECT_EQ(manager->current_mission_definition()->id, QLatin1String(k_first_mission));
}

TEST_F(CampaignManagerTest, ACampaignWonFromASaveStillUnlocksTheNextMission) {
  Game::Mission::MissionContext context;
  context.mode = QStringLiteral("campaign");
  context.campaign_id = QLatin1String(k_campaign_id);
  context.mission_id = QLatin1String(k_first_mission);
  context.difficulty = QStringLiteral("normal");
  manager->restore_mission_context(context);

  manager->mark_current_mission_completed();

  EXPECT_TRUE(mission_state(QLatin1String(k_first_mission))
                  .value(QStringLiteral("completed"))
                  .toBool())
      << "winning after a load did not record the mission";
  EXPECT_TRUE(mission_state(QLatin1String(k_second_mission))
                  .value(QStringLiteral("unlocked"))
                  .toBool())
      << "winning after a load did not unlock the next mission";
}

TEST_F(CampaignManagerTest, LoadingASkirmishSaveLeavesNoMissionBehind) {
  Game::Mission::MissionContext campaign_context;
  campaign_context.mode = QStringLiteral("campaign");
  campaign_context.campaign_id = QLatin1String(k_campaign_id);
  campaign_context.mission_id = QLatin1String(k_first_mission);
  manager->restore_mission_context(campaign_context);
  ASSERT_TRUE(manager->current_mission_definition().has_value());

  Game::Mission::MissionContext skirmish;
  skirmish.mode = QStringLiteral("skirmish");
  manager->restore_mission_context(skirmish);

  EXPECT_FALSE(manager->current_mission_definition().has_value())
      << "a skirmish save left the previous mission's rules in place";
  EXPECT_TRUE(manager->current_mission_id().isEmpty());
}

TEST_F(CampaignManagerTest, ABundledMissionIsRememberedByItsResourcePath) {
  int selected_player_id = 1;
  manager->start_campaign_mission(
      QStringLiteral("%1/%2").arg(QLatin1String(k_campaign_id),
                                  QLatin1String(k_first_mission)),
      selected_player_id,
      QStringLiteral("hard"));

  const Game::Mission::MissionContext context = manager->current_mission_context();
  ASSERT_TRUE(manager->current_mission_definition().has_value());
  EXPECT_EQ(context.difficulty, QStringLiteral("hard"));

  EXPECT_TRUE(context.mission_file.startsWith(QStringLiteral(":/")) ||
              QFile::exists(context.mission_file))
      << context.mission_file.toStdString();

  manager->set_skirmish_context(QStringLiteral("assets/maps/map_crossing_rhone.json"));
  ASSERT_FALSE(manager->current_mission_definition().has_value());
  manager->restore_mission_context(context);
  ASSERT_TRUE(manager->current_mission_definition().has_value());
  EXPECT_EQ(manager->current_mission_definition()->id, QLatin1String(k_first_mission));
}

TEST(CampaignModRestoreTest, FindsHillwatchAfterMovingThePackage) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  QDir root(directory.path());
  ASSERT_TRUE(root.mkdir("hillwatch"));
  const QDir example(QFileInfo(QString::fromUtf8(__FILE__))
                         .absoluteDir()
                         .absoluteFilePath("../../examples/mods/hillwatch"));
  for (const auto* name : {"manifest.json", "last_watch.json", "de.json"}) {
    ASSERT_TRUE(QFile::copy(example.filePath(name),
                            root.filePath(QStringLiteral("hillwatch/") + name)));
  }

  auto& mods = Game::Mods::registry();
  const auto cleanup = qScopeGuard([&mods] { mods.initialize(QString{}); });
  ASSERT_TRUE(mods.initialize(directory.path(), true)) << mods.error().toStdString();
  const auto profile = mods.profile_id();
  ASSERT_FALSE(profile.isEmpty());
  ASSERT_EQ(mods.mission_paths().size(), 1);
  CampaignManager manager;
  int selected_player_id = 1;
  QString error;
  ASSERT_TRUE(manager.start_mission_file(
      mods.mission_paths().front(), selected_player_id, &error))
      << error.toStdString();
  const auto context = manager.current_mission_context();
  ASSERT_EQ(context.mission_id, QStringLiteral("hillwatch.last_watch"));
  manager.set_skirmish_context(QStringLiteral("assets/maps/map_crossing_rhone.json"));

  ASSERT_TRUE(root.rename("hillwatch", "renamed"));
  ASSERT_FALSE(QFile::exists(context.mission_file));
  ASSERT_TRUE(mods.initialize(directory.path(), true)) << mods.error().toStdString();
  ASSERT_EQ(mods.profile_id(), profile);
  manager.restore_mission_context(context);
  ASSERT_TRUE(manager.current_mission_definition().has_value());
  const auto& restored = *manager.current_mission_definition();
  EXPECT_EQ(restored.id, context.mission_id);
  EXPECT_EQ(restored.map_path, QStringLiteral(":/assets/maps/map_sallow_ford.json"));
  EXPECT_FALSE(restored.victory_conditions.empty());
  EXPECT_EQ(manager.current_mission_context().mission_file,
            QFileInfo(root.filePath("renamed/last_watch.json")).canonicalFilePath());
}

TEST_F(CampaignManagerTest, AMissionStartedFromAnArbitraryPathIsReloadedFromIt) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QString path = directory.filePath(QStringLiteral("skirmish_of_nowhere.json"));
  {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(R"({
      "id": "skirmish_of_nowhere",
      "title": "Skirmish of Nowhere",
      "map_path": ":/assets/maps/map_crossing_rhone.json",
      "player_setup": {"nation": "carthage"}
    })");
  }

  int selected_player_id = 1;
  QString error;
  ASSERT_TRUE(manager->start_mission_file(path, selected_player_id, &error))
      << error.toStdString();
  const Game::Mission::MissionContext context = manager->current_mission_context();
  EXPECT_EQ(context.mission_file, path);

  manager->set_skirmish_context(QStringLiteral("assets/maps/map_crossing_rhone.json"));
  ASSERT_FALSE(manager->current_mission_definition().has_value());

  manager->restore_mission_context(context);
  ASSERT_TRUE(manager->current_mission_definition().has_value())
      << "a save of a custom mission could not find its own definition again";
  EXPECT_EQ(manager->current_mission_definition()->title,
            QStringLiteral("Skirmish of Nowhere"));
}

TEST_F(CampaignManagerTest, ACustomMissionIsNeverSwappedForABundledOneWithTheSameId) {
  QTemporaryDir directory;
  ASSERT_TRUE(directory.isValid());
  const QString path = directory.filePath(QStringLiteral("mine.json"));
  {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(QStringLiteral(R"({
      "id": "%1",
      "title": "Not The Campaign Mission",
      "map_path": ":/assets/maps/map_crossing_rhone.json",
      "player_setup": {"nation": "carthage"}
    })")
                   .arg(QLatin1String(k_first_mission))
                   .toUtf8());
  }

  int selected_player_id = 1;
  QString error;
  ASSERT_TRUE(manager->start_mission_file(path, selected_player_id, &error))
      << error.toStdString();
  const Game::Mission::MissionContext context = manager->current_mission_context();
  ASSERT_EQ(context.mission_file, path);
  ASSERT_EQ(manager->current_mission_definition()->title,
            QStringLiteral("Not The Campaign Mission"));

  ASSERT_TRUE(QFile::remove(path));
  manager->restore_mission_context(context);

  EXPECT_FALSE(manager->current_mission_definition().has_value())
      << "the bundled mission with the same id was loaded in its place";
}

TEST_F(CampaignManagerTest, ACompletedMissionNamesTheDifficultyItWasWonOn) {
  EXPECT_EQ(won_on(k_first_mission), QString()) << "nothing is won yet";

  win(k_first_mission, QStringLiteral("hard"));

  const QVariantMap listed = listed_mission(k_first_mission);
  EXPECT_TRUE(listed.value(QStringLiteral("completed")).toBool());
  EXPECT_EQ(listed.value(QStringLiteral("completed_difficulty")).toString(),
            QStringLiteral("hard"));
  EXPECT_EQ(won_on(k_second_mission), QString())
      << "an unlocked mission that was never won shows no difficulty";
}

TEST_F(CampaignManagerTest, WinningOnAHigherDifficultyUpgradesTheIndicator) {
  win(k_first_mission, QStringLiteral("easy"));
  EXPECT_EQ(won_on(k_first_mission), QStringLiteral("easy"));

  win(k_first_mission, QStringLiteral("normal"));
  EXPECT_EQ(won_on(k_first_mission), QStringLiteral("normal"));

  win(k_first_mission, QStringLiteral("very_hard"));
  EXPECT_EQ(won_on(k_first_mission), QStringLiteral("very_hard"));
}

TEST_F(CampaignManagerTest, ReplayingOnALowerDifficultyKeepsTheHigherOne) {
  win(k_first_mission, QStringLiteral("hard"));
  win(k_first_mission, QStringLiteral("easy"));
  win(k_first_mission, QStringLiteral("normal"));

  EXPECT_EQ(won_on(k_first_mission), QStringLiteral("hard"));
  EXPECT_TRUE(
      listed_mission(k_first_mission).value(QStringLiteral("completed")).toBool());
}

TEST_F(CampaignManagerTest, ALostReplayNeverTouchesTheRecordedDifficulty) {
  win(k_first_mission, QStringLiteral("hard"));

  int player_id = 1;
  manager->start_campaign_mission(
      QStringLiteral("%1/%2").arg(QLatin1String(k_campaign_id),
                                  QLatin1String(k_first_mission)),
      player_id,
      QStringLiteral("very_hard"));

  EXPECT_EQ(won_on(k_first_mission), QStringLiteral("hard"))
      << "starting, or losing, a harder replay must not award it";
}

TEST_F(CampaignManagerTest, EachMissionKeepsItsOwnDifficulty) {
  win(k_first_mission, QStringLiteral("very_hard"));
  win(k_second_mission, QStringLiteral("easy"));

  EXPECT_EQ(won_on(k_first_mission), QStringLiteral("very_hard"));
  EXPECT_EQ(won_on(k_second_mission), QStringLiteral("easy"));
}
