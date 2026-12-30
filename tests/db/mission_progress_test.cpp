#include <QByteArray>
#include <QString>

#include <gtest/gtest.h>
#include <memory>

#include "systems/persistence/save_storage.h"

using namespace Game::Systems;

class MissionProgressTest : public ::testing::Test {
protected:
  void SetUp() override {
    storage = std::make_unique<SaveStorage>(":memory:");
    QString error;
    bool initialized = storage->initialize(&error);
    ASSERT_TRUE(initialized) << "Failed to initialize: " << error.toStdString();
  }

  void TearDown() override { storage.reset(); }

  std::unique_ptr<SaveStorage> storage;
};

TEST_F(MissionProgressTest, SaveCampaignMissionResult) {
  QString error;
  bool saved = storage->save_mission_result("mission_1",
                                            "campaign",
                                            "test_campaign",
                                            true,
                                            "victory",
                                            "normal",
                                            300.5F,
                                            &error);

  EXPECT_TRUE(saved) << "Failed to save: " << error.toStdString();
}

TEST_F(MissionProgressTest, SaveSkirmishMissionResult) {
  QString error;
  bool saved = storage->save_mission_result(
      "mission_1", "skirmish", "", true, "victory", "hard", 150.0F, &error);

  EXPECT_TRUE(saved) << "Failed to save: " << error.toStdString();
}

TEST_F(MissionProgressTest, KeepsTheLongestEndlessStandAndTheVictoryBesideIt) {
  QString error;
  EXPECT_EQ(storage->best_endless_run("bridge"), 0);
  ASSERT_TRUE(storage->save_mission_result(
      "bridge", "mission", "", true, "victory", "hard", 0.0F, &error));
  ASSERT_TRUE(storage->record_endless_run("bridge", 9, &error)) << error.toStdString();
  ASSERT_TRUE(storage->record_endless_run("bridge", 6, &error)) << error.toStdString();
  EXPECT_EQ(storage->best_endless_run("bridge"), 9);
  EXPECT_EQ(storage->best_endless_run("elsewhere"), 0);
  // Every stand ends in defeat, but the mission stays won.
  EXPECT_TRUE(storage->get_mission_progress("bridge", &error)["completed"].toBool());
}

TEST_F(MissionProgressTest, GetMissionProgress) {
  QString error;
  storage->save_mission_result("mission_2",
                               "campaign",
                               "test_campaign",
                               true,
                               "victory",
                               "normal",
                               200.0F,
                               &error);

  QVariantMap progress = storage->get_mission_progress("mission_2", &error);

  EXPECT_TRUE(error.isEmpty()) << "Failed to get progress: " << error.toStdString();
  EXPECT_EQ(progress["mode"].toString(), QString("campaign"));
  EXPECT_EQ(progress["campaign_id"].toString(), QString("test_campaign"));
  EXPECT_TRUE(progress["completed"].toBool());
  EXPECT_EQ(progress["result"].toString(), QString("victory"));
  EXPECT_EQ(progress["difficulty"].toString(), QString("normal"));
  EXPECT_DOUBLE_EQ(progress["completion_time"].toDouble(), 200.0);
}

TEST_F(MissionProgressTest, KeepsTheHardestDifficultyWonOn) {
  QString error;
  const auto win_on = [&](const QString& difficulty) {
    ASSERT_TRUE(storage->save_mission_result(
        "mission_4", "mission", "", true, "victory", difficulty, 90.0F, &error))
        << error.toStdString();
  };
  const auto best = [&]() {
    return storage->get_mission_progress("mission_4", &error)["best_difficulty_rank"]
        .toInt();
  };

  win_on("hard");
  EXPECT_EQ(best(), 2);
  win_on("easy");
  EXPECT_EQ(best(), 2) << "an easier replay must not take the harder win away";
  win_on("");
  EXPECT_EQ(best(), 2);
  win_on("very_hard");
  EXPECT_EQ(best(), 3);
}

TEST_F(MissionProgressTest, CampaignAndSkirmishSeparate) {
  QString error;

  storage->save_mission_result("mission_1",
                               "campaign",
                               "test_campaign",
                               true,
                               "victory",
                               "normal",
                               100.0F,
                               &error);

  storage->save_mission_result(
      "mission_1", "skirmish", "", false, "defeat", "hard", 50.0F, &error);

  QVariantMap progress = storage->get_mission_progress("mission_1", &error);
  EXPECT_TRUE(error.isEmpty());
}

TEST_F(MissionProgressTest, UpdateMissionProgress) {
  QString error;

  storage->save_mission_result("mission_3",
                               "campaign",
                               "test_campaign",
                               false,
                               "defeat",
                               "normal",
                               100.0F,
                               &error);
  EXPECT_TRUE(error.isEmpty());

  storage->save_mission_result("mission_3",
                               "campaign",
                               "test_campaign",
                               true,
                               "victory",
                               "normal",
                               250.0F,
                               &error);
  EXPECT_TRUE(error.isEmpty());

  QVariantMap progress = storage->get_mission_progress("mission_3", &error);
  EXPECT_TRUE(progress["completed"].toBool());
  EXPECT_EQ(progress["result"].toString(), QString("victory"));
  EXPECT_DOUBLE_EQ(progress["completion_time"].toDouble(), 250.0);
}

TEST_F(MissionProgressTest, CompletingAMissionOutsideTheCampaignIsRefused) {
  QString error;

  const auto advance =
      storage->complete_campaign_mission("test_campaign", "mission_1", &error);

  EXPECT_FALSE(advance.has_value());
  EXPECT_FALSE(error.isEmpty())
      << "a stale mission id must say why it was refused, not fail silently";
}

TEST_F(MissionProgressTest, SaveMultipleMissionResults) {
  QString error;

  storage->save_mission_result(
      "mission_1", "campaign", "campaign_1", true, "victory", "normal", 100.0F, &error);
  storage->save_mission_result(
      "mission_2", "campaign", "campaign_1", true, "victory", "normal", 150.0F, &error);
  storage->save_mission_result(
      "mission_3", "campaign", "campaign_1", false, "defeat", "hard", 200.0F, &error);
  storage->save_mission_result(
      "skirmish_1", "skirmish", "", true, "victory", "easy", 50.0F, &error);

  EXPECT_TRUE(error.isEmpty());

  QVariantMap progress1 = storage->get_mission_progress("mission_1", &error);
  EXPECT_TRUE(progress1["completed"].toBool());

  QVariantMap progress2 = storage->get_mission_progress("mission_2", &error);
  EXPECT_TRUE(progress2["completed"].toBool());

  QVariantMap progress3 = storage->get_mission_progress("mission_3", &error);
  EXPECT_FALSE(progress3["completed"].toBool());

  QVariantMap progress_skirmish = storage->get_mission_progress("skirmish_1", &error);
  EXPECT_TRUE(progress_skirmish["completed"].toBool());
  EXPECT_EQ(progress_skirmish["mode"].toString(), QString("skirmish"));
}
