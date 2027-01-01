#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "game/map/map_definition.h"
#include "game/systems/navigation/wall_network_service.h"
#include "game/units/commander_catalog.h"
#include "game/units/spawn_type.h"
#include "tools/arena/arena_scenario.h"
#include "tools/arena/arena_scenarios.h"
#include "tools/arena/arena_structure_lifecycle_scenarios.h"

TEST(ArenaScenariosTest, HarmlessStructureMatchupsNeverRequireRetaliation) {
  using Expect = Arena::ArenaExpectationKind;
  for (auto const* id : {"matchup_swordsman_vs_home",
                         "matchup_spearman_vs_barracks",
                         "matchup_elephant_vs_home",
                         "matchup_elephant_vs_barracks"}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    bool protects_attacker = false;
    for (auto const& check : scenario->expectations) {
      protects_attacker |= check.kind == Expect::GroupHealthUnchanged &&
                           check.group == QStringLiteral("attacker");
      EXPECT_FALSE(check.kind == Expect::GroupHealthReduced &&
                   check.group == QStringLiteral("attacker"))
          << id;
      EXPECT_FALSE(check.kind == Expect::AttackHasVisibleContact &&
                   check.group == QStringLiteral("defender"))
          << id;
    }
    EXPECT_TRUE(protects_attacker) << id;
  }
}

TEST(ArenaScenariosTest, MagicReviewsAssertBodyContinuityAsWellAsProjectileTiming) {
  using Expect = Arena::ArenaExpectationKind;
  for (auto const* id : {"sepulcher_spell_fx_showcase", "sepulcher_fireball_review"}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    for (auto const& group : scenario->groups) {
      for (auto const kind : {Expect::NoPoseOscillation,
                              Expect::NoRootTeleport,
                              Expect::NoUnexpectedFallPose,
                              Expect::MovementIsContinuous,
                              Expect::GroupIsRendered}) {
        EXPECT_TRUE(std::any_of(scenario->expectations.begin(),
                                scenario->expectations.end(),
                                [&](auto const& check) {
                                  return check.kind == kind &&
                                         check.group == group.name;
                                }))
            << id << ": " << group.name.toStdString();
      }
    }
  }
}

TEST(ArenaScenariosTest, WildlifeContactFixturesCoverBuildersSoldiersAndSheep) {
  for (auto const* id : {"wildlife_wolf_builder_contact",
                         "wildlife_wolves_builders_surround",
                         "wildlife_wolf_builder_chase",
                         "wildlife_wolf_swordsman_contact",
                         "wildlife_wolf_swordsman_exchange",
                         "wildlife_wolf_sheep_contact"}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << id;
    EXPECT_EQ(scenario->wildlife.seed, 1416U);
    EXPECT_FALSE(scenario->wildlife.wolves.respawn);
    EXPECT_FALSE(scenario->wildlife.sheep.respawn);
    EXPECT_GE(scenario->duration_seconds, 18.0F);
  }
}

TEST(ArenaScenariosTest, EngagementFixturesCoverEveryValidationCaseInTheIssue) {

  struct Fixture {
    const char* id;
    const char* group;
    Arena::ArenaExpectationKind expectation;
  };

  const std::vector<Fixture> fixtures{
      {"engagement_wolves_maul_an_ally",
       "escort",
       Arena::ArenaExpectationKind::AutoEngagementObserved},
      {"engagement_infantry_under_fire",
       "shieldwall",
       Arena::ArenaExpectationKind::AutoEngagementObserved},
      {"engagement_village_defense",
       "garrison",
       Arena::ArenaExpectationKind::AutoEngagementObserved},
      {"engagement_melee_assist",
       "reserve",
       Arena::ArenaExpectationKind::AutoEngagementObserved},
      {"engagement_ranged_awareness",
       "archers",
       Arena::ArenaExpectationKind::NoAutoEngagementObserved},
      {"engagement_order_overrides",
       "column",
       Arena::ArenaExpectationKind::EngagementReleasedByOrder},
  };

  for (auto const& fixture : fixtures) {
    auto const* scenario =
        Arena::Scenarios::find_definition(QString::fromLatin1(fixture.id));
    ASSERT_NE(scenario, nullptr) << fixture.id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << fixture.id;

    const bool has_expectation =
        std::any_of(scenario->expectations.begin(),
                    scenario->expectations.end(),
                    [&fixture](const Arena::ArenaExpectation& expectation) {
                      return expectation.kind == fixture.expectation &&
                             expectation.group == QString::fromLatin1(fixture.group);
                    });
    EXPECT_TRUE(has_expectation)
        << fixture.id << " no longer asserts anything about " << fixture.group;

    const bool has_two_sides = std::any_of(scenario->groups.begin(),
                                           scenario->groups.end(),
                                           [](const Arena::ArenaScenarioGroup& group) {
                                             return group.owner_id == 2;
                                           }) ||
                               scenario->wildlife.wolves.enabled;
    EXPECT_TRUE(has_two_sides) << fixture.id << " has nobody to engage";
  }
}

TEST(ArenaScenariosTest, ListsAllPhaseOneScenarioIds) {
  std::vector<QString> ids;
  ids.reserve(Arena::Scenarios::options().size());
  for (const auto& option : Arena::Scenarios::options()) {
    ids.push_back(option.id);
  }

  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_sword_duel_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_spear_duel_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_bow_exchange_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_held_weapon_stances_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_mounted_charge_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_braced_spear_charge_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_archer_melee_lock_id)),
            ids.end());
  for (auto const* transition_id :
       {Arena::Scenarios::k_archer_action_transition_id,
        Arena::Scenarios::k_swordsman_action_transition_id,
        Arena::Scenarios::k_spearman_action_transition_id,
        Arena::Scenarios::k_horse_archer_action_transition_id,
        Arena::Scenarios::k_mounted_swordsman_action_transition_id,
        Arena::Scenarios::k_horse_spearman_action_transition_id}) {
    EXPECT_NE(std::find(ids.begin(), ids.end(), QString::fromLatin1(transition_id)),
              ids.end());
  }
  for (auto const* gauntlet_id :
       {Arena::Scenarios::k_transition_gauntlet_infantry_id,
        Arena::Scenarios::k_transition_gauntlet_archers_id,
        Arena::Scenarios::k_transition_gauntlet_cavalry_id,
        Arena::Scenarios::k_transition_gauntlet_elephants_id,
        Arena::Scenarios::k_transition_gauntlet_builders_id,
        Arena::Scenarios::k_transition_gauntlet_civilians_id,
        Arena::Scenarios::k_transition_gauntlet_flanked_id,
        Arena::Scenarios::k_transition_gauntlet_commander_id}) {
    EXPECT_NE(std::find(ids.begin(), ids.end(), QString::fromLatin1(gauntlet_id)),
              ids.end());
  }
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_melee_lock_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_chase_to_attack_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_attack_to_chase_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_target_death_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_retargeting_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_hold_guard_exit_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_lod_switch_id)),
            ids.end());
  for (auto const* settlement_id :
       {Arena::Scenarios::k_roman_marching_camp_id,
        Arena::Scenarios::k_carthage_trade_town_id,
        Arena::Scenarios::k_architecture_and_props_showcase_id,
        Arena::Scenarios::k_roman_fortification_showcase_id,
        Arena::Scenarios::k_carthage_fortification_showcase_id,
        Arena::Scenarios::k_rival_economies_id}) {
    EXPECT_NE(std::find(ids.begin(), ids.end(), QString::fromLatin1(settlement_id)),
              ids.end());
  }
  for (auto const* commander_id :
       {Arena::Scenarios::k_commander_aura_pulse_id,
        Arena::Scenarios::k_commander_identity_lineup_id,
        Arena::Scenarios::k_historical_commander_lineup_id,
        Arena::Scenarios::k_historical_commander_closeups_id,
        Arena::Scenarios::k_commander_sword_duel_id,
        Arena::Scenarios::k_commander_bow_duel_id,
        Arena::Scenarios::k_commander_spear_duel_id,
        Arena::Scenarios::k_commander_signature_spear_vs_sword_id,
        Arena::Scenarios::k_commander_signature_sword_vs_bow_id,
        Arena::Scenarios::k_commander_signature_bow_vs_spear_id}) {
    EXPECT_NE(std::find(ids.begin(), ids.end(), QString::fromLatin1(commander_id)),
              ids.end());
  }
  for (auto const* path_id : {Arena::Scenarios::k_path_bridge_crossing_id,
                              Arena::Scenarios::k_path_uphill_advance_id,
                              Arena::Scenarios::k_path_wall_detour_id,
                              Arena::Scenarios::k_path_wall_breach_id}) {
    EXPECT_NE(std::find(ids.begin(), ids.end(), QString::fromLatin1(path_id)),
              ids.end());
  }
  for (auto const* gate_id : {Arena::Scenarios::k_gate_friendly_passage_id,
                              Arena::Scenarios::k_gate_allied_access_id,
                              Arena::Scenarios::k_gate_enemy_blocked_id,
                              Arena::Scenarios::k_gate_destroyed_breach_id,
                              Arena::Scenarios::k_gate_consecutive_transit_id,
                              Arena::Scenarios::k_siege_ram_gate_breach_id,
                              Arena::Scenarios::k_siege_tower_wall_assault_id}) {
    EXPECT_NE(std::find(ids.begin(), ids.end(), QString::fromLatin1(gate_id)),
              ids.end());
  }
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_water_showcase_id)),
            ids.end());
  EXPECT_NE(std::find(ids.begin(),
                      ids.end(),
                      QString::fromLatin1(Arena::Scenarios::k_wall_corner_showcase_id)),
            ids.end());
  for (auto const* lighting_id : {Arena::Scenarios::k_lighting_sunrise_sunset_id,
                                  Arena::Scenarios::k_lighting_sunset_id,
                                  Arena::Scenarios::k_lighting_moonlit_night_id,
                                  Arena::Scenarios::k_lighting_heavy_rain_id,
                                  Arena::Scenarios::k_lighting_dense_battle_id,
                                  Arena::Scenarios::k_lighting_world_materials_id}) {
    EXPECT_NE(std::find(ids.begin(), ids.end(), QString::fromLatin1(lighting_id)),
              ids.end());
  }
}

TEST(ArenaScenariosTest, ResolvesDescriptionsForKnownScenarios) {
  const auto* scenario = Arena::Scenarios::find_option(
      QString::fromLatin1(Arena::Scenarios::k_lod_switch_id));
  ASSERT_NE(scenario, nullptr);
  EXPECT_EQ(scenario->label, QStringLiteral("LOD Switch"));
  EXPECT_TRUE(
      scenario->description.contains(QStringLiteral("camera"), Qt::CaseInsensitive));
}

TEST(ArenaScenariosTest, RejectsUnknownScenarioIds) {
  EXPECT_EQ(Arena::Scenarios::find_option(QStringLiteral("not_a_real_scenario")),
            nullptr);
}
