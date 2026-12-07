#include <gtest/gtest.h>

#include "game/map/mission_victory_rules.h"

TEST(MissionVictoryRulesTest, BuildsIndependentVictoryAndDefeatRules) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::Condition capture_condition;
  capture_condition.type = QStringLiteral("capture_structures");
  capture_condition.structure_types = {QStringLiteral("village")};
  capture_condition.min_count = 2;

  Game::Mission::Condition survive_condition;
  survive_condition.type = QStringLiteral("survive_duration");
  survive_condition.duration = 180.0F;

  Game::Mission::Condition lose_structure_condition;
  lose_structure_condition.type = QStringLiteral("lose_structure");
  lose_structure_condition.structure_type = QStringLiteral("defense_tower");

  Game::Mission::Condition lose_all_units_condition;
  lose_all_units_condition.type = QStringLiteral("lose_all_units");

  Game::Mission::Condition lose_commander_condition;
  lose_commander_condition.type = QStringLiteral("lose_commander");

  Game::Mission::Condition only_commander_remaining_condition;
  only_commander_remaining_condition.type = QStringLiteral("only_commander_remaining");

  mission.victory_conditions = {capture_condition, survive_condition};
  mission.defeat_conditions = {lose_structure_condition,
                               lose_all_units_condition,
                               lose_commander_condition,
                               only_commander_remaining_condition};

  const auto rules = Game::Mission::build_victory_rules(mission);

  ASSERT_EQ(rules.victory_rules.size(), 2);
  auto const* capture_rule = std::get_if<Game::Systems::CaptureStructuresVictoryRule>(
      &rules.victory_rules.front().rule);
  ASSERT_NE(capture_rule, nullptr);
  ASSERT_EQ(capture_rule->target.structure_types.size(), 1);
  EXPECT_EQ(capture_rule->target.structure_types[0], QStringLiteral("barracks"));
  EXPECT_EQ(capture_rule->target.required_count, 2);

  auto const* survive_rule =
      std::get_if<Game::Systems::SurviveTimeVictoryRule>(&rules.victory_rules[1].rule);
  ASSERT_NE(survive_rule, nullptr);
  EXPECT_FLOAT_EQ(survive_rule->duration, 180.0F);

  ASSERT_EQ(rules.defeat_rules.size(), 4);
  auto const* lose_structure_rule =
      std::get_if<Game::Systems::NoKeyStructuresDefeatRule>(
          &rules.defeat_rules[0].rule);
  ASSERT_NE(lose_structure_rule, nullptr);
  ASSERT_EQ(lose_structure_rule->structure_types.size(), 1);
  EXPECT_EQ(lose_structure_rule->structure_types[0], QStringLiteral("defense_tower"));
  EXPECT_TRUE(std::holds_alternative<Game::Systems::NoUnitsDefeatRule>(
      rules.defeat_rules[1].rule));
  EXPECT_TRUE(std::holds_alternative<Game::Systems::NoCommanderDefeatRule>(
      rules.defeat_rules[2].rule));
  auto const* isolated_commander_rule =
      std::get_if<Game::Systems::OnlyCommanderRemainingDefeatRule>(
          &rules.defeat_rules[3].rule);
  ASSERT_NE(isolated_commander_rule, nullptr);
  ASSERT_EQ(isolated_commander_rule->structure_types.size(), 1);
  EXPECT_EQ(isolated_commander_rule->structure_types[0], QStringLiteral("barracks"));
}

TEST(MissionVictoryRulesTest, FallsBackToCommanderDefaultsWhenMissionOmitsDefeatRules) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::Condition control_condition;
  control_condition.type = QStringLiteral("control_structures");
  control_condition.structure_types = {QStringLiteral("village"),
                                       QStringLiteral("barracks")};
  mission.victory_conditions = {control_condition};

  const auto rules = Game::Mission::build_victory_rules(mission);

  ASSERT_EQ(rules.victory_rules.size(), 1);
  ASSERT_EQ(rules.defeat_rules.size(), 2);
  EXPECT_TRUE(std::holds_alternative<Game::Systems::NoCommanderDefeatRule>(
      rules.defeat_rules[0].rule));
  auto const* isolated_commander_rule =
      std::get_if<Game::Systems::OnlyCommanderRemainingDefeatRule>(
          &rules.defeat_rules[1].rule);
  ASSERT_NE(isolated_commander_rule, nullptr);
  ASSERT_EQ(isolated_commander_rule->structure_types.size(), 1);
  EXPECT_EQ(isolated_commander_rule->structure_types[0], QStringLiteral("barracks"));
}

TEST(MissionVictoryRulesTest, OnlyCommanderRemainingKeepsLegacyVillageNormalization) {
  Game::Mission::MissionDefinition mission;
  Game::Mission::Condition survive_condition;
  survive_condition.type = QStringLiteral("survive_duration");
  survive_condition.duration = 60.0F;

  Game::Mission::Condition isolated_commander_condition;
  isolated_commander_condition.type = QStringLiteral("only_commander_remaining");
  isolated_commander_condition.structure_type = QStringLiteral("village");

  mission.victory_conditions = {survive_condition};
  mission.defeat_conditions = {isolated_commander_condition};

  const auto rules = Game::Mission::build_victory_rules(mission);

  ASSERT_EQ(rules.defeat_rules.size(), 1);
  auto const* isolated_commander_rule =
      std::get_if<Game::Systems::OnlyCommanderRemainingDefeatRule>(
          &rules.defeat_rules[0].rule);
  ASSERT_NE(isolated_commander_rule, nullptr);
  ASSERT_EQ(isolated_commander_rule->structure_types.size(), 1);
  EXPECT_EQ(isolated_commander_rule->structure_types[0], QStringLiteral("barracks"));
}

TEST(MissionVictoryRulesTest, BuildsUndeadObjectiveRulesAndAmbientFlag) {
  Game::Mission::MissionDefinition mission;
  mission.include_ambient_undead = true;

  Game::Mission::Condition clear_zone_condition;
  clear_zone_condition.type = QStringLiteral("clear_undead_zone");
  clear_zone_condition.zone_id = QStringLiteral("sepulcher_ruin");

  Game::Mission::Condition survive_wave_condition;
  survive_wave_condition.type = QStringLiteral("survive_undead_wave");
  survive_wave_condition.zone_id = QStringLiteral("sepulcher_ruin");
  survive_wave_condition.wave_count = 2;

  mission.victory_conditions = {clear_zone_condition, survive_wave_condition};

  const auto rules = Game::Mission::build_victory_rules(mission);

  EXPECT_TRUE(rules.include_ambient_undead);
  ASSERT_EQ(rules.victory_rules.size(), 2);
  auto const* clear_rule = std::get_if<Game::Systems::ClearUndeadZoneVictoryRule>(
      &rules.victory_rules.front().rule);
  ASSERT_NE(clear_rule, nullptr);
  EXPECT_EQ(clear_rule->zone_id, QStringLiteral("sepulcher_ruin"));

  auto const* wave_rule = std::get_if<Game::Systems::SurviveUndeadWaveVictoryRule>(
      &rules.victory_rules[1].rule);
  ASSERT_NE(wave_rule, nullptr);
  EXPECT_EQ(wave_rule->zone_id, QStringLiteral("sepulcher_ruin"));
  EXPECT_EQ(wave_rule->required_wave_count, 2);
}

TEST(MissionVictoryRulesTest, BuildsAccumulateResourcesRuleFromDeclaredAmounts) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::Condition gather_condition;
  gather_condition.type = QStringLiteral("accumulate_resources");
  Game::Mission::Resources required;
  required.set(Game::Systems::ResourceType::Wood, 600);
  required.set(Game::Systems::ResourceType::Iron, 300);
  gather_condition.resources = required;

  mission.victory_conditions = {gather_condition};

  const auto rules = Game::Mission::build_victory_rules(mission);

  ASSERT_EQ(rules.victory_rules.size(), 1);
  auto const* resource_rule =
      std::get_if<Game::Systems::AccumulateResourcesVictoryRule>(
          &rules.victory_rules.front().rule);
  ASSERT_NE(resource_rule, nullptr);
  EXPECT_EQ(resource_rule->required.get(Game::Systems::ResourceType::Wood), 600);
  EXPECT_EQ(resource_rule->required.get(Game::Systems::ResourceType::Iron), 300);
  EXPECT_EQ(resource_rule->required.get(Game::Systems::ResourceType::Gold), 0);
}

TEST(MissionVictoryRulesTest, DropsAccumulateResourcesRuleWithNoPositiveAmounts) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::Condition gather_condition;
  gather_condition.type = QStringLiteral("accumulate_resources");
  gather_condition.resources = Game::Mission::Resources{};

  mission.victory_conditions = {gather_condition};

  const auto rules = Game::Mission::build_victory_rules(mission);

  ASSERT_EQ(rules.victory_rules.size(), 1);
  EXPECT_TRUE(std::holds_alternative<Game::Systems::EliminationVictoryRule>(
      rules.victory_rules[0].rule));
}

TEST(MissionVictoryRulesTest, BuildsSurviveWavesAndTimeLimitRules) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::Condition survive_waves_condition;
  survive_waves_condition.type = QStringLiteral("survive_waves");
  survive_waves_condition.wave_count = 3;

  Game::Mission::Condition time_limit_condition;
  time_limit_condition.type = QStringLiteral("time_limit");
  time_limit_condition.duration = 420.0F;

  mission.victory_conditions = {survive_waves_condition};
  mission.defeat_conditions = {time_limit_condition};

  const auto rules = Game::Mission::build_victory_rules(mission);

  ASSERT_EQ(rules.victory_rules.size(), 1);
  auto const* wave_rule = std::get_if<Game::Systems::SurviveWavesVictoryRule>(
      &rules.victory_rules.front().rule);
  ASSERT_NE(wave_rule, nullptr);
  EXPECT_EQ(wave_rule->required_wave_count, 3);

  ASSERT_EQ(rules.defeat_rules.size(), 1);
  auto const* time_limit_rule =
      std::get_if<Game::Systems::TimeLimitDefeatRule>(&rules.defeat_rules[0].rule);
  ASSERT_NE(time_limit_rule, nullptr);
  EXPECT_FLOAT_EQ(time_limit_rule->duration, 420.0F);
}

TEST(MissionVictoryRulesTest, DropsTimeLimitDefeatRuleWithoutDuration) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::Condition survive_condition;
  survive_condition.type = QStringLiteral("survive_duration");
  survive_condition.duration = 60.0F;

  Game::Mission::Condition time_limit_condition;
  time_limit_condition.type = QStringLiteral("time_limit");

  mission.victory_conditions = {survive_condition};
  mission.defeat_conditions = {time_limit_condition};

  const auto rules = Game::Mission::build_victory_rules(mission);

  ASSERT_EQ(rules.defeat_rules.size(), 2);
  EXPECT_TRUE(std::holds_alternative<Game::Systems::NoCommanderDefeatRule>(
      rules.defeat_rules[0].rule));
}

TEST(MissionVictoryRulesTest, VictoryModeAllRequiresEveryCondition) {
  Game::Mission::MissionDefinition mission;
  mission.victory_mode = QStringLiteral("all");

  Game::Mission::Condition capture_condition;
  capture_condition.type = QStringLiteral("capture_structures");
  capture_condition.min_count = 4;

  Game::Mission::Condition survive_wave_condition;
  survive_wave_condition.type = QStringLiteral("survive_undead_wave");
  survive_wave_condition.zone_id = QStringLiteral("sepulcher_vanguard");
  survive_wave_condition.wave_count = 2;

  mission.victory_conditions = {capture_condition, survive_wave_condition};

  const auto rules = Game::Mission::build_victory_rules(mission);

  EXPECT_TRUE(rules.require_all_victory_rules);
  EXPECT_EQ(rules.victory_rules.size(), 2);
}

TEST(MissionVictoryRulesTest, VictoryModeDefaultsToAnyForUnsetAndUnknownValues) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::Condition capture_condition;
  capture_condition.type = QStringLiteral("capture_structures");
  mission.victory_conditions = {capture_condition};

  EXPECT_FALSE(Game::Mission::build_victory_rules(mission).require_all_victory_rules);

  mission.victory_mode = QStringLiteral("both");
  EXPECT_FALSE(Game::Mission::build_victory_rules(mission).require_all_victory_rules);
}

TEST(MissionVictoryRulesTest, TracksMeasurableOptionalObjectivesByTheirMissionIndex) {
  Game::Mission::MissionDefinition mission;

  Game::Mission::Condition win;
  win.type = QStringLiteral("destroy_all_enemies");
  mission.victory_conditions = {win};

  Game::Mission::Condition waves;
  waves.type = QStringLiteral("wave_count");
  waves.wave_count = 3;

  Game::Mission::Condition overcut;
  overcut.type = QStringLiteral("accumulate_resources");
  overcut.description = QStringLiteral("Overcut the levy.");
  Game::Mission::Resources wood;
  wood.set(Game::Systems::ResourceType::Wood, 1280);
  overcut.resources = wood;

  mission.optional_objectives = {waves, overcut};

  const auto rules = Game::Mission::build_victory_rules(mission);
  ASSERT_EQ(rules.optional_rules.size(), 1U) << "wave_count is not a victory rule";
  EXPECT_EQ(rules.optional_rules.front().source_index, 1);
  EXPECT_EQ(rules.optional_rules.front().description,
            QStringLiteral("Overcut the levy."));
  EXPECT_TRUE(std::holds_alternative<Game::Systems::AccumulateResourcesVictoryRule>(
      rules.optional_rules.front().rule));
  EXPECT_EQ(rules.victory_rules.front().source_index, 0);
}

TEST(MissionVictoryRulesTest, BuildsSepulcherOverrunWithItsStrongholdCount) {
  Game::Mission::MissionDefinition mission;
  Game::Mission::Condition overrun;
  overrun.type = QStringLiteral("sepulcher_overrun");
  overrun.min_count = 2;
  mission.defeat_conditions = {overrun};

  const auto rules = Game::Mission::build_victory_rules(mission);

  ASSERT_EQ(rules.defeat_rules.size(), 1U);
  auto const* rule = std::get_if<Game::Systems::SepulcherOverrunDefeatRule>(
      &rules.defeat_rules.front().rule);
  ASSERT_NE(rule, nullptr);
  EXPECT_EQ(rule->outposts, 2);
}
