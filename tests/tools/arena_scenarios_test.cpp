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
#include "game/map/terrain.h"
#include "game/systems/navigation/wall_network_service.h"
#include "game/systems/raft_system.h"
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

TEST(ArenaScenariosTest,
     CampaignScaleBattleMatchesCannaePopulationAndUsesProductionLod) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_campaign_scale_battle_id));
  ASSERT_NE(scenario, nullptr);

  int unit_count = 0;
  int individual_count = 0;
  for (auto const& group : scenario->groups) {
    unit_count += group.count;
    individual_count += group.count * group.individuals_per_unit;
  }

  EXPECT_EQ(unit_count, 79);
  EXPECT_EQ(individual_count, 1264);
  EXPECT_FALSE(scenario->force_full_creature_lod);
  EXPECT_FALSE(scenario->collect_animation_diagnostics);
  EXPECT_NE(std::find_if(scenario->expectations.begin(),
                         scenario->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                      Arena::ArenaExpectationKind::FrameBudget &&
                                  item.threshold <= 10.0F;
                         }),
            scenario->expectations.end());
}

TEST(ArenaScenariosTest, PerformanceBattlesHaveExactArmySizesAndOver100FpsBudget) {
  struct ExpectedScenario {
    const char* id;
    int units_per_side;
  };
  for (auto const expected :
       {ExpectedScenario{Arena::Scenarios::k_performance_20v20_id, 20},
        ExpectedScenario{Arena::Scenarios::k_performance_30v30_id, 30}}) {
    auto const* scenario =
        Arena::Scenarios::find_definition(QString::fromLatin1(expected.id));
    ASSERT_NE(scenario, nullptr);

    std::map<int, int> unit_count_by_owner;
    std::map<int, int> soldier_count_by_owner;
    for (auto const& group : scenario->groups) {
      unit_count_by_owner[group.owner_id] += group.count;
      soldier_count_by_owner[group.owner_id] +=
          group.count * group.individuals_per_unit;
    }

    EXPECT_EQ(unit_count_by_owner[1], expected.units_per_side);
    EXPECT_EQ(unit_count_by_owner[2], expected.units_per_side);
    EXPECT_EQ(soldier_count_by_owner[1], expected.units_per_side);
    EXPECT_EQ(soldier_count_by_owner[2], expected.units_per_side);
    EXPECT_TRUE(scenario->force_full_creature_lod);
    EXPECT_TRUE(scenario->require_rigged_instancing);
    EXPECT_EQ(scenario->graphics_quality, Render::GraphicsQuality::Ultra);
    EXPECT_FALSE(scenario->collect_animation_diagnostics);

    auto const budget =
        std::find_if(scenario->expectations.begin(),
                     scenario->expectations.end(),
                     [](auto const& item) {
                       return item.kind == Arena::ArenaExpectationKind::FrameBudget;
                     });
    ASSERT_NE(budget, scenario->expectations.end());
    EXPECT_LT(budget->threshold, 10.0F);
    EXPECT_GE(budget->start_seconds, 2.0F);
  }
}

TEST(ArenaScenariosTest, NarrowCrossingScenariosCoverEveryKindOfPassage) {
  using Kind = Arena::ArenaExpectationKind;

  struct Passage {
    const char* id;
    bool narrows;
    float minimum_files;
  };

  const Passage passages[] = {
      {Arena::Scenarios::k_traversal_city_street_id, true, 5.0F},
      {Arena::Scenarios::k_traversal_city_alley_id, true, 2.0F},
      {Arena::Scenarios::k_traversal_wall_gate_id, true, 1.0F},
      {Arena::Scenarios::k_traversal_forest_path_id, true, 0.0F},
      {Arena::Scenarios::k_traversal_hill_gap_id, true, 0.0F},
      {Arena::Scenarios::k_traversal_rock_cluster_id, true, 0.0F},
      {Arena::Scenarios::k_traversal_ruins_field_id, true, 0.0F},
      {Arena::Scenarios::k_traversal_wide_street_id, false, 0.0F},
      {Arena::Scenarios::k_traversal_open_ground_id, false, 0.0F},
  };

  for (const auto& passage : passages) {
    const auto* scenario =
        Arena::Scenarios::find_definition(QString::fromLatin1(passage.id));
    ASSERT_NE(scenario, nullptr) << passage.id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << passage.id;

    const auto has = [&](Kind kind) {
      return std::any_of(scenario->expectations.begin(),
                         scenario->expectations.end(),
                         [kind](const auto& e) { return e.kind == kind; });
    };
    const auto threshold_of = [&](Kind kind) {
      const auto found = std::find_if(scenario->expectations.begin(),
                                      scenario->expectations.end(),
                                      [kind](const auto& e) { return e.kind == kind; });
      return found != scenario->expectations.end() ? found->threshold : -1.0F;
    };

    EXPECT_TRUE(has(Kind::NarrowLayoutModeSettles)) << passage.id;
    EXPECT_TRUE(has(Kind::GroupReachedDestination)) << passage.id;
    EXPECT_TRUE(has(Kind::SoldiersStayOnWalkableGround)) << passage.id;

    if (!passage.narrows) {
      EXPECT_TRUE(has(Kind::NarrowLayoutStaysWide)) << passage.id;
      EXPECT_FALSE(has(Kind::NarrowLayoutEngaged)) << passage.id;
      continue;
    }

    EXPECT_TRUE(has(Kind::NarrowLayoutEngaged)) << passage.id;
    EXPECT_TRUE(has(Kind::NarrowLayoutRestores)) << passage.id;
    EXPECT_FALSE(has(Kind::NarrowLayoutStaysWide)) << passage.id;
    if (passage.minimum_files > 0.0F) {

      EXPECT_FLOAT_EQ(threshold_of(Kind::NarrowLayoutKeepsFiles), passage.minimum_files)
          << passage.id;
    } else {

      EXPECT_FALSE(has(Kind::NarrowLayoutKeepsFiles))
          << passage.id
          << " authors an obstacle field, so a file floor would "
             "be pinned to one machine's scatter";
    }
  }

  const auto* gate = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_traversal_wall_gate_id));
  ASSERT_NE(gate, nullptr);
  for (const auto& passage : passages) {
    if (!passage.narrows || passage.minimum_files <= 0.0F) {
      continue;
    }
    EXPECT_TRUE(passage.minimum_files > 1.0F ||
                QString::fromLatin1(passage.id) == gate->id)
        << passage.id << " may not be allowed to fall to single file";
  }
}

TEST(ArenaScenariosTest, WallGroupsSitOnTheWallNetworkLattice) {

  constexpr int k_spacing = Game::Systems::WallNetworkService::k_segment_spacing;

  for (const auto& scenario : Arena::Scenarios::definitions()) {
    for (const auto& group : scenario.groups) {
      if (!group.spawn_type.has_value() ||
          !Game::Units::is_wall_network_spawn(*group.spawn_type)) {
        continue;
      }

      const auto context = [&](int index) {
        return (scenario.id + QStringLiteral("/") + group.name +
                QStringLiteral("[%1]").arg(index))
            .toStdString();
      };
      const float center = (static_cast<float>(group.count) - 1.0F) * 0.5F;

      for (int index = 0; index < group.count; ++index) {
        const QVector3D position =
            group.origin + (group.spacing * (static_cast<float>(index) - center));
        const int grid_x = static_cast<int>(std::lround(position.x()));
        const int grid_z = static_cast<int>(std::lround(position.z()));

        EXPECT_NEAR(position.x(), static_cast<float>(grid_x), 0.01F) << context(index);
        EXPECT_NEAR(position.z(), static_cast<float>(grid_z), 0.01F) << context(index);
        EXPECT_EQ(grid_x % k_spacing, 0) << context(index);
        EXPECT_EQ(grid_z % k_spacing, 0) << context(index);
      }

      if (group.count > 1) {
        const float step = group.spacing.length();
        EXPECT_NEAR(step, static_cast<float>(k_spacing), 0.01F)
            << context(0) << " members must land on neighbouring cells";
      }
    }
  }
}

TEST(ArenaScenariosTest, WallCornerShowcaseCoversEveryJoinShape) {
  using Game::Systems::WallNetworkService;

  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_wall_corner_showcase_id));
  ASSERT_NE(scenario, nullptr);

  std::map<int, WallNetworkService::OccupancySet> occupancy;
  std::map<int, std::vector<std::pair<int, int>>> cells;
  for (const auto& group : scenario->groups) {
    if (!group.spawn_type.has_value() ||
        *group.spawn_type != Game::Units::SpawnType::WallSegment) {
      continue;
    }
    const float center = (static_cast<float>(group.count) - 1.0F) * 0.5F;
    for (int index = 0; index < group.count; ++index) {
      const QVector3D position =
          group.origin + (group.spacing * (static_cast<float>(index) - center));
      const int grid_x = static_cast<int>(std::lround(position.x()));
      const int grid_z = static_cast<int>(std::lround(position.z()));
      EXPECT_TRUE(occupancy[group.owner_id]
                      .insert(WallNetworkService::encode_key(grid_x, grid_z))
                      .second)
          << "two segments share cell " << grid_x << "," << grid_z;
      cells[group.owner_id].emplace_back(grid_x, grid_z);
    }
  }
  ASSERT_FALSE(cells.empty());

  for (const auto& [owner_id, owner_cells] : cells) {
    std::set<std::string> shapes;
    for (const auto& [grid_x, grid_z] : owner_cells) {
      const auto mask = WallNetworkService::compute_connection_mask(
          occupancy[owner_id], grid_x, grid_z);
      shapes.insert(WallNetworkService::resolve_appearance(
                        Game::Systems::NationID::RomanRepublic, mask)
                        .renderer_id);
    }

    for (const auto* shape : {"wall_segment_isolated",
                              "wall_segment_end",
                              "wall_segment_straight",
                              "wall_segment_corner",
                              "wall_segment_tee",
                              "wall_segment_cross"}) {
      EXPECT_NE(std::find_if(shapes.begin(),
                             shapes.end(),
                             [shape](const std::string& id) {
                               return id.find(shape) != std::string::npos;
                             }),
                shapes.end())
          << "owner " << owner_id << " never produces " << shape;
    }
  }
}

TEST(ArenaScenariosTest, ListsEveryIronSepulcherScenario) {
  for (auto const* id : {Arena::Scenarios::k_sepulcher_roster_lineup_id,
                         Arena::Scenarios::k_sepulcher_spell_fx_showcase_id,
                         Arena::Scenarios::k_sepulcher_vs_rome_infantry_id,
                         Arena::Scenarios::k_sepulcher_vs_rome_ranged_id,
                         Arena::Scenarios::k_sepulcher_vs_carthage_infantry_id,
                         Arena::Scenarios::k_sepulcher_vs_carthage_cavalry_id,
                         Arena::Scenarios::k_sepulcher_shrine_awakening_id,
                         Arena::Scenarios::k_sepulcher_ruins_awakening_waves_id,
                         Arena::Scenarios::k_sepulcher_shrine_siege_id,
                         Arena::Scenarios::k_sepulcher_zone_shrine_spawn_id,
                         Arena::Scenarios::k_sepulcher_twin_zone_shrines_id,
                         Arena::Scenarios::k_sepulcher_shrine_demolition_id,
                         Arena::Scenarios::k_sepulcher_shrine_state_reload_id,
                         Arena::Scenarios::k_sepulcher_fireball_review_id}) {
    EXPECT_NE(Arena::Scenarios::find_option(QString::fromLatin1(id)), nullptr) << id;
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    EXPECT_FALSE(scenario->expectations.empty()) << id;
  }
}

TEST(ArenaScenariosTest, SepulcherRosterLineupCoversEveryUndeadTroop) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_sepulcher_roster_lineup_id));
  ASSERT_NE(scenario, nullptr);

  std::set<Game::Units::TroopType> sepulcher_troops;
  for (auto const& group : scenario->groups) {
    if (group.nation_id == Game::Systems::NationID::IronSepulcher) {
      sepulcher_troops.insert(group.troop_type);
    }
  }

  EXPECT_EQ(sepulcher_troops,
            (std::set<Game::Units::TroopType>{Game::Units::TroopType::SkeletonSwordsman,
                                              Game::Units::TroopType::SkeletonArcher,
                                              Game::Units::TroopType::GravePriest}));
}

TEST(ArenaScenariosTest, SepulcherBattlesPitUndeadAgainstBothPlayableNations) {
  const std::map<const char*, Game::Systems::NationID> battles{
      {Arena::Scenarios::k_sepulcher_vs_rome_infantry_id,
       Game::Systems::NationID::RomanRepublic},
      {Arena::Scenarios::k_sepulcher_vs_rome_ranged_id,
       Game::Systems::NationID::RomanRepublic},
      {Arena::Scenarios::k_sepulcher_vs_carthage_infantry_id,
       Game::Systems::NationID::Carthage},
      {Arena::Scenarios::k_sepulcher_vs_carthage_cavalry_id,
       Game::Systems::NationID::Carthage}};

  for (auto const& [id, opponent_nation] : battles) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;

    bool has_undead = false;
    bool has_opponent = false;
    for (auto const& group : scenario->groups) {
      if (group.nation_id == Game::Systems::NationID::IronSepulcher) {
        has_undead = true;
        EXPECT_NE(group.owner_id, 1) << id << " undead must not own the player slot";
      } else if (group.nation_id == opponent_nation) {
        has_opponent = true;
      }
    }
    EXPECT_TRUE(has_undead) << id;
    EXPECT_TRUE(has_opponent) << id;
    EXPECT_FALSE(scenario->steps.empty()) << id;
  }
}

TEST(ArenaScenariosTest, AlliedScenesFieldGallicAndIberianFootAndHorse) {
  using Game::Systems::NationID;
  using Game::Units::TroopType;
  for (auto const* id : {Arena::Scenarios::k_allied_identity_lineup_id,
                         Arena::Scenarios::k_cannae_allied_clash_id}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    std::set<std::pair<NationID, TroopType>> fielded;
    for (auto const& group : scenario->groups) {
      fielded.emplace(group.nation_id, group.troop_type);
    }
    for (auto const nation : {NationID::Gauls, NationID::Iberians}) {
      for (auto const troop : {TroopType::Swordsman, TroopType::MountedSwordsman}) {
        EXPECT_TRUE(fielded.contains({nation, troop}))
            << id << " misses " << Game::Systems::nation_id_to_string(nation) << " "
            << Game::Units::troop_typeToString(troop);
      }
    }
  }
}

TEST(ArenaScenariosTest, HistoricalCommanderScenesFieldAllTenCameos) {
  for (auto const* id : {Arena::Scenarios::k_historical_commander_lineup_id,
                         Arena::Scenarios::k_historical_commander_closeups_id}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << id;
    std::set<std::string> fielded;
    for (auto const& group : scenario->groups) {
      EXPECT_EQ(group.count, 1) << group.name.toStdString();
      EXPECT_TRUE(
          Game::Units::is_historical_commander_id(group.commander_id.toStdString()))
          << group.name.toStdString();
      fielded.insert(group.commander_id.toStdString());
    }
    std::set<std::string> roster;
    for (auto const& definition : Game::Units::historical_commander_definitions()) {
      roster.insert(definition.id);
    }
    EXPECT_EQ(fielded, roster) << id;
  }
}

TEST(ArenaScenariosTest, SkirmisherScenesFieldVelitesAndSlingers) {
  using Game::Systems::NationID;
  using Game::Units::TroopType;
  for (auto const* id : {Arena::Scenarios::k_skirmisher_lineup_id,
                         Arena::Scenarios::k_skirmisher_screen_id}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    std::set<std::pair<NationID, TroopType>> fielded;
    for (auto const& group : scenario->groups) {
      fielded.emplace(group.nation_id, group.troop_type);
    }
    EXPECT_TRUE(fielded.contains({NationID::RomanRepublic, TroopType::Velites})) << id;
    EXPECT_TRUE(fielded.contains({NationID::Carthage, TroopType::Slinger})) << id;
  }
}

TEST(ArenaScenariosTest, TheForestAmbushHidesOnlyTroopsThatMayEnterAWood) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_forest_ambush_id));
  ASSERT_NE(scenario, nullptr);
  ASSERT_FALSE(scenario->forests.empty());
  int in_the_wood = 0;
  for (auto const& group : scenario->groups) {
    bool inside = false;
    for (auto const& wood : scenario->forests) {
      inside = inside || std::hypot(group.origin.x() - wood.x,
                                    group.origin.z() - wood.z) < wood.radius;
    }
    if (!inside) {
      continue;
    }
    ++in_the_wood;
    EXPECT_TRUE(Game::Units::can_enter_forest(
        Game::Units::spawn_typeFromTroopType(group.troop_type)))
        << group.name.toStdString() << " waits in the wood but may not enter one";
  }
  EXPECT_GE(in_the_wood, 2) << "the ambush needs someone hiding in the trees";
}

TEST(ArenaScenariosTest, CannaeAlliesFightOnCarthagesTeam) {
  using Game::Systems::NationID;
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_cannae_allied_clash_id));
  ASSERT_NE(scenario, nullptr);

  std::map<int, int> team_of;
  for (auto const& entry : scenario->owner_teams) {
    team_of[entry.owner_id] = entry.team_id;
  }
  std::optional<int> carthage_team;
  std::optional<int> rome_team;
  std::set<int> allied_owners;
  for (auto const& group : scenario->groups) {
    ASSERT_TRUE(team_of.contains(group.owner_id)) << group.name.toStdString();
    switch (group.nation_id) {
    case NationID::Carthage:
      carthage_team = team_of[group.owner_id];
      break;
    case NationID::RomanRepublic:
      rome_team = team_of[group.owner_id];
      break;
    case NationID::Gauls:
    case NationID::Iberians:
      allied_owners.insert(group.owner_id);
      break;
    case NationID::IronSepulcher:
      ADD_FAILURE() << "unexpected undead group " << group.name.toStdString();
      break;
    }
  }
  ASSERT_TRUE(carthage_team.has_value());
  ASSERT_TRUE(rome_team.has_value());
  EXPECT_NE(*carthage_team, *rome_team);
  EXPECT_GE(allied_owners.size(), 2U) << "each ally should hold its own owner slot";
  for (int const owner : allied_owners) {
    EXPECT_EQ(team_of[owner], *carthage_team) << "owner " << owner;
  }
  EXPECT_FALSE(scenario->steps.empty());
}

TEST(ArenaScenariosTest, FireballReviewSceneIsolatesTheSpellFromEverythingElse) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_sepulcher_fireball_review_id));
  ASSERT_NE(scenario, nullptr);
  ASSERT_EQ(scenario->groups.size(), 2U);

  EXPECT_TRUE(scenario->undead_zones.empty()) << "no zone garrison in the FX bench";
  EXPECT_TRUE(scenario->suppress_terrain_scatter);
  EXPECT_TRUE(scenario->suppress_ui_overlays);

  auto const& target = scenario->groups.back();
  EXPECT_GE(target.health_override, 10000)
      << "the target has to survive the whole review without burning down";

  EXPECT_NE(std::find_if(scenario->expectations.begin(),
                         scenario->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                  Arena::ArenaExpectationKind::ProjectileFlightObserved;
                         }),
            scenario->expectations.end());
  EXPECT_NE(std::find_if(scenario->expectations.begin(),
                         scenario->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                  Arena::ArenaExpectationKind::ProjectileImpactObserved;
                         }),
            scenario->expectations.end());
}

TEST(ArenaScenariosTest, SepulcherZonesCarryTheirOwnHazeAndAnchorRole) {
  auto const* shrine = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_sepulcher_shrine_awakening_id));
  ASSERT_NE(shrine, nullptr);
  ASSERT_EQ(shrine->undead_zones.size(), 1U);

  auto const& shrine_zone = shrine->undead_zones.front();
  EXPECT_GT(shrine_zone.fog_density, 0.0F);
  EXPECT_EQ(shrine_zone.anchor_type, Game::Map::WorldProp::Type::MagicShrine);
  EXPECT_TRUE(shrine_zone.waves.empty())
      << "the shrine scene exercises the default garrison";

  auto const* ruins = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_sepulcher_ruins_awakening_waves_id));
  ASSERT_NE(ruins, nullptr);
  ASSERT_EQ(ruins->undead_zones.size(), 1U);
  EXPECT_EQ(ruins->undead_zones.front().anchor_type, Game::Map::WorldProp::Type::Ruins)
      << "the ruins keep their own anchor prop, next to the zone's shrine";
}

TEST(ArenaScenariosTest, SignatureDuelsPairCommandersAcrossWeaponsAndLastLongEnough) {
  for (auto const* id : {Arena::Scenarios::k_commander_signature_spear_vs_sword_id,
                         Arena::Scenarios::k_commander_signature_sword_vs_bow_id,
                         Arena::Scenarios::k_commander_signature_bow_vs_spear_id}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    ASSERT_EQ(scenario->groups.size(), 2U) << id;

    auto const& roman = scenario->groups.front();
    auto const& carthaginian = scenario->groups.back();
    EXPECT_NE(roman.troop_type, carthaginian.troop_type) << id;
    EXPECT_NE(roman.owner_id, carthaginian.owner_id) << id;

    EXPECT_GE(scenario->duration_seconds, 20.0F) << id;
    EXPECT_GE(roman.health_override, 5000) << id;
    EXPECT_GE(carthaginian.health_override, 5000) << id;
  }
}

TEST(ArenaScenariosTest, ShrineScenesCoverSpawnMultipleZonesDestructionAndReload) {
  auto const zone_expectation_kinds = [](const Arena::ArenaScenarioDefinition& scenario,
                                         const QString& zone_id) {
    std::set<Arena::ArenaExpectationKind> kinds;
    for (auto const& item : scenario.expectations) {
      if (item.zone_id == zone_id) {
        kinds.insert(item.kind);
      }
    }
    return kinds;
  };

  auto const* spawn = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_sepulcher_zone_shrine_spawn_id));
  ASSERT_NE(spawn, nullptr);
  ASSERT_EQ(spawn->undead_zones.size(), 1U);
  EXPECT_TRUE(spawn->resource_patches.empty())
      << "the zone has to raise its own shrine, not borrow an authored prop";
  EXPECT_TRUE(zone_expectation_kinds(*spawn, spawn->undead_zones.front().id)
                  .contains(Arena::ArenaExpectationKind::UndeadZoneShrineStands));

  auto const* twins = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_sepulcher_twin_zone_shrines_id));
  ASSERT_NE(twins, nullptr);
  ASSERT_EQ(twins->undead_zones.size(), 2U);
  for (auto const& zone : twins->undead_zones) {
    EXPECT_TRUE(zone_expectation_kinds(*twins, zone.id)
                    .contains(Arena::ArenaExpectationKind::UndeadZoneShrineStands))
        << zone.id.toStdString();
  }

  auto const* demolition = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_sepulcher_shrine_demolition_id));
  ASSERT_NE(demolition, nullptr);
  ASSERT_EQ(demolition->undead_zones.size(), 1U);
  auto const demolition_kinds =
      zone_expectation_kinds(*demolition, demolition->undead_zones.front().id);
  EXPECT_TRUE(demolition_kinds.contains(
      Arena::ArenaExpectationKind::UndeadZoneShrineDestroyed));
  EXPECT_TRUE(
      demolition_kinds.contains(Arena::ArenaExpectationKind::UndeadZoneCleared));
  EXPECT_NE(std::find_if(demolition->steps.begin(),
                         demolition->steps.end(),
                         [&](auto const& step) {
                           return step.zone_id == demolition->undead_zones.front().id &&
                                  step.command ==
                                      Arena::ScenarioCommandKind::ApplyDamage;
                         }),
            demolition->steps.end());

  auto const* reload = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_sepulcher_shrine_state_reload_id));
  ASSERT_NE(reload, nullptr);
  ASSERT_EQ(reload->undead_zones.size(), 1U);
  EXPECT_TRUE(zone_expectation_kinds(*reload, reload->undead_zones.front().id)
                  .contains(Arena::ArenaExpectationKind::UndeadZoneShrineStands));
  EXPECT_NE(std::find_if(reload->steps.begin(),
                         reload->steps.end(),
                         [](auto const& step) {
                           return step.command ==
                                  Arena::ScenarioCommandKind::ReloadUndeadZoneState;
                         }),
            reload->steps.end());
}

TEST(ArenaScenariosTest, ShrineSiegeRequiresTheZoneToBeClearedByLosingItsAnchor) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_sepulcher_shrine_siege_id));
  ASSERT_NE(scenario, nullptr);
  ASSERT_EQ(scenario->undead_zones.size(), 1U);

  EXPECT_NE(std::find_if(scenario->expectations.begin(),
                         scenario->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                  Arena::ArenaExpectationKind::UndeadZoneCleared;
                         }),
            scenario->expectations.end());
}

TEST(ArenaScenariosTest, AwakeningScenariosStayDormantUntilIntrudersArrive) {
  for (auto const* id : {Arena::Scenarios::k_sepulcher_shrine_awakening_id,
                         Arena::Scenarios::k_sepulcher_ruins_awakening_waves_id,
                         Arena::Scenarios::k_sepulcher_wave_flare_review_id}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;

    ASSERT_EQ(scenario->undead_zones.size(), 1U) << id;
    auto const& zone = scenario->undead_zones.front();
    EXPECT_NE(std::find(zone.awaken_on.begin(),
                        zone.awaken_on.end(),
                        QStringLiteral("unit_enters_radius")),
              zone.awaken_on.end())
        << id;

    ASSERT_FALSE(scenario->resource_patches.empty()) << id;
    EXPECT_FLOAT_EQ(scenario->resource_patches.front().origin.x(), zone.x) << id;
    EXPECT_FLOAT_EQ(scenario->resource_patches.front().origin.z(), zone.z) << id;

    bool const no_group_owns_the_zone = std::none_of(
        scenario->groups.begin(), scenario->groups.end(), [&zone](auto const& group) {
          return group.owner_id == zone.owner_id;
        });
    EXPECT_TRUE(no_group_owns_the_zone)
        << id << " guardians must come from the awakening system, not authored groups";

    auto const dormant = std::find_if(
        scenario->expectations.begin(),
        scenario->expectations.end(),
        [&zone](auto const& item) {
          return item.kind == Arena::ArenaExpectationKind::UndeadZoneDormantBefore &&
                 item.zone_id == zone.id;
        });
    ASSERT_NE(dormant, scenario->expectations.end()) << id;
    EXPECT_GT(dormant->end_seconds, 0.0F) << id;

    EXPECT_NE(
        std::find_if(scenario->expectations.begin(),
                     scenario->expectations.end(),
                     [&zone](auto const& item) {
                       return item.kind ==
                                  Arena::ArenaExpectationKind::UndeadZoneAwakened &&
                              item.zone_id == zone.id;
                     }),
        scenario->expectations.end())
        << id;
  }
}

TEST(ArenaScenariosTest,
     RuinsAwakeningReleasesAFollowUpWaveOnlyAfterTheFirstIsCleared) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_sepulcher_ruins_awakening_waves_id));
  ASSERT_NE(scenario, nullptr);
  ASSERT_EQ(scenario->undead_zones.size(), 1U);

  auto const& waves = scenario->undead_zones.front().waves;
  ASSERT_EQ(waves.size(), 2U);
  EXPECT_EQ(waves[0].trigger, QStringLiteral("initial"));
  EXPECT_EQ(waves[1].trigger, QStringLiteral("after_clear"));
}

TEST(ArenaScenariosTest, WaveFlareReviewRaisesTwoWavesOffATimerForAClosingCamera) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_sepulcher_wave_flare_review_id));
  ASSERT_NE(scenario, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*scenario).empty());
  ASSERT_EQ(scenario->undead_zones.size(), 1U);

  auto const& zone = scenario->undead_zones.front();
  ASSERT_EQ(zone.waves.size(), 2U);
  EXPECT_EQ(zone.waves[0].trigger, QStringLiteral("initial"));
  EXPECT_EQ(zone.waves[1].trigger, QStringLiteral("next_wave"));

  EXPECT_GT(zone.wave_timeout_seconds, 0.0F);
  EXPECT_LT(zone.wave_timeout_seconds, scenario->duration_seconds);
  EXPECT_LT(scenario->camera.distance, 25.0F)
      << "a flare review has to be close enough to read the burst";
}

TEST(ArenaScenariosTest, SepulcherTrailerSceneIsANightFieldThatIsNotPlacedInRows) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_trailer_sepulcher_winter_id));
  ASSERT_NE(scenario, nullptr);

  const float hour = scenario->environment.start_time;
  EXPECT_TRUE(hour >= 20.0F || hour <= 4.0F)
      << "the sepulcher scene is shot at night; hour was " << hour;

  int fire_camps = 0;
  for (auto const& patch : scenario->resource_patches) {
    if (patch.prop_type == QStringLiteral("fire_camp")) {
      fire_camps += patch.count;
    }
  }
  EXPECT_GE(fire_camps, 8)
      << "firelight is the key light at night, so the field needs plenty of it";

  for (auto const& patch : scenario->resource_patches) {
    const bool natural = patch.prop_type == QStringLiteral("ruins") ||
                         patch.prop_type == QStringLiteral("dead_tree") ||
                         patch.prop_type == QStringLiteral("pine_tree") ||
                         patch.prop_type == QStringLiteral("boulder");
    if (!natural) {
      continue;
    }
    EXPECT_GT(patch.yaw_spread, 0.0F)
        << patch.prop_type.toStdString() << " faces one way";
    EXPECT_GT(patch.scale_spread, 0.0F)
        << patch.prop_type.toStdString() << " is all one size";
    if (patch.count > 1) {
      EXPECT_GT(patch.jitter, 0.0F)
          << patch.prop_type.toStdString() << " is still placed on a straight row";
    }
  }
}

TEST(ArenaScenariosTest, ResourcePatchesAreUnvariedUnlessAScenarioAsksForIt) {

  const Arena::ArenaScenarioResourcePatch plain;
  EXPECT_FLOAT_EQ(plain.jitter, 0.0F);
  EXPECT_FLOAT_EQ(plain.yaw_spread, 0.0F);
  EXPECT_FLOAT_EQ(plain.scale_spread, 0.0F);
}

TEST(ArenaScenariosTest, GroundingCapturesCoverEveryKindOfGroundWithOneCast) {

  const std::vector<const char*> ids{Arena::Scenarios::k_grounding_flat_id,
                                     Arena::Scenarios::k_grounding_hill_id,
                                     Arena::Scenarios::k_grounding_ridge_id,
                                     Arena::Scenarios::k_grounding_riverbank_id,
                                     Arena::Scenarios::k_grounding_road_id,
                                     Arena::Scenarios::k_grounding_scatter_id};
  const auto* flat =
      Arena::Scenarios::find_definition(QString::fromLatin1(ids.front()));
  ASSERT_NE(flat, nullptr);
  for (const char* id : ids) {
    const auto* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    ASSERT_EQ(scenario->groups.size(), flat->groups.size()) << id;
    for (std::size_t i = 0; i < flat->groups.size(); ++i) {
      EXPECT_EQ(scenario->groups[i].name, flat->groups[i].name) << id;
      EXPECT_EQ(scenario->groups[i].origin, flat->groups[i].origin) << id;
    }
  }

  const auto has_terrain = [](const char* id) {
    const auto* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    return scenario != nullptr && (!scenario->terrain_features.empty() ||
                                   !scenario->elevation_patches.empty());
  };
  EXPECT_TRUE(flat->terrain_features.empty());
  EXPECT_TRUE(flat->suppress_terrain_features);
  EXPECT_TRUE(has_terrain(Arena::Scenarios::k_grounding_hill_id));
  EXPECT_TRUE(has_terrain(Arena::Scenarios::k_grounding_ridge_id));
  EXPECT_FALSE(Arena::Scenarios::find_definition(
                   QString::fromLatin1(Arena::Scenarios::k_grounding_riverbank_id))
                   ->rivers.empty());
  EXPECT_FALSE(Arena::Scenarios::find_definition(
                   QString::fromLatin1(Arena::Scenarios::k_grounding_road_id))
                   ->roads.empty());
  for (const char* id : ids) {
    EXPECT_FALSE(Arena::Scenarios::find_definition(QString::fromLatin1(id))
                     ->suppress_terrain_scatter)
        << id << ": the scatter pass also draws the world-prop trees and rocks";
  }
}

TEST(ArenaScenariosTest, RejectsUnknownScenarioIds) {
  EXPECT_EQ(Arena::Scenarios::find_option(QStringLiteral("not_a_real_scenario")),
            nullptr);
}

TEST(ArenaScenariosTest, PathfindingShowcasesCarryExecutableTerrainContracts) {
  auto const* bridge = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_path_bridge_crossing_id));
  ASSERT_NE(bridge, nullptr);
  EXPECT_FALSE(bridge->rivers.empty());
  EXPECT_FALSE(bridge->bridges.empty());
  EXPECT_NE(std::find_if(bridge->expectations.begin(),
                         bridge->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                  Arena::ArenaExpectationKind::BridgeTraversalObserved;
                         }),
            bridge->expectations.end());
  EXPECT_NE(std::find_if(bridge->expectations.begin(),
                         bridge->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                  Arena::ArenaExpectationKind::BridgeCenterlineAligned;
                         }),
            bridge->expectations.end());

  auto const* hill = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_path_uphill_advance_id));
  ASSERT_NE(hill, nullptr);
  EXPECT_FALSE(hill->elevation_patches.empty());
  EXPECT_NE(std::find_if(hill->expectations.begin(),
                         hill->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                  Arena::ArenaExpectationKind::ElevationGainObserved;
                         }),
            hill->expectations.end());

  auto const* breach = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_path_wall_breach_id));
  ASSERT_NE(breach, nullptr);
  EXPECT_NE(std::find_if(breach->expectations.begin(),
                         breach->expectations.end(),
                         [](auto const& item) {
                           return item.kind ==
                                  Arena::ArenaExpectationKind::GroupDestroyed;
                         }),
            breach->expectations.end());
}

namespace {

auto has_expectation(const Arena::ArenaScenarioDefinition& scenario,
                     Arena::ArenaExpectationKind kind,
                     const QString& group = {},
                     const QString& target_group = {}) -> bool {
  return std::any_of(
      scenario.expectations.begin(),
      scenario.expectations.end(),
      [&](auto const& item) {
        return item.kind == kind && (group.isEmpty() || item.group == group) &&
               (target_group.isEmpty() || item.target_group == target_group);
      });
}

} // namespace

TEST(ArenaScenariosTest, FormationScenariosCoverBothLayers) {
  const QString unit_layout_ids[] = {QStringLiteral("unit_layout_role_lineup"),
                                     QStringLiteral("unit_layout_faction_comparison"),
                                     QStringLiteral("unit_layout_size_range"),
                                     QStringLiteral("unit_layout_move_and_rotate"),
                                     QStringLiteral("unit_layout_casualty_reflow"),
                                     QStringLiteral("unit_layout_slope_adaptation"),
                                     QStringLiteral("unit_layout_defensive_transition"),
                                     QStringLiteral("unit_layout_testudo_lock"),
                                     QStringLiteral("unit_layout_shield_wall_lock"),
                                     QStringLiteral("unit_layout_disruption_recovery"),
                                     QStringLiteral("unit_layout_large_army_cost")};
  const QString army_formation_ids[] = {
      QStringLiteral("army_formation_rome_default"),
      QStringLiteral("army_formation_carthage_default"),
      QStringLiteral("army_formation_rome_vs_carthage"),
      QStringLiteral("army_formation_sepulcher_shrine_defence"),
      QStringLiteral("army_formation_mixed_contingents"),
      QStringLiteral("army_formation_narrow_gate"),
      QStringLiteral("army_formation_around_buildings"),
      QStringLiteral("army_formation_member_losses"),
      QStringLiteral("army_formation_maintain_advance"),
      QStringLiteral("army_formation_siege_escort")};

  for (const auto& id : unit_layout_ids) {
    auto const* scenario = Arena::Scenarios::find_definition(id);
    ASSERT_NE(scenario, nullptr) << id.toStdString();
    EXPECT_FALSE(scenario->groups.empty()) << id.toStdString();
    EXPECT_FALSE(scenario->expectations.empty()) << id.toStdString();
  }
  for (const auto& id : army_formation_ids) {
    auto const* scenario = Arena::Scenarios::find_definition(id);
    ASSERT_NE(scenario, nullptr) << id.toStdString();
    EXPECT_FALSE(scenario->groups.empty()) << id.toStdString();
    EXPECT_FALSE(scenario->expectations.empty()) << id.toStdString();
  }
}

TEST(ArenaScenariosTest, FormationTerrainScenariosCarryExecutableContracts) {
  auto const* crossing = Arena::Scenarios::find_definition(
      QStringLiteral("army_formation_bridge_crossing"));
  ASSERT_NE(crossing, nullptr);
  EXPECT_FALSE(crossing->rivers.empty());
  EXPECT_FALSE(crossing->bridges.empty());
  EXPECT_TRUE(has_expectation(*crossing,
                              Arena::ArenaExpectationKind::BridgeTraversalObserved,
                              QStringLiteral("vanguard")));
  EXPECT_TRUE(has_expectation(*crossing,
                              Arena::ArenaExpectationKind::GroupReachedDestination,
                              QStringLiteral("vanguard")));

  auto const* hill = Arena::Scenarios::find_definition(
      QStringLiteral("army_formation_hill_deployment"));
  ASSERT_NE(hill, nullptr);
  EXPECT_FALSE(hill->elevation_patches.empty());
  EXPECT_TRUE(has_expectation(*hill,
                              Arena::ArenaExpectationKind::ElevationGainObserved,
                              QStringLiteral("climbers")));

  auto const* course = Arena::Scenarios::find_definition(
      QStringLiteral("army_formation_obstacle_course"));
  ASSERT_NE(course, nullptr);
  EXPECT_FALSE(course->rivers.empty());
  EXPECT_FALSE(course->bridges.empty());
  EXPECT_FALSE(course->elevation_patches.empty());
  EXPECT_TRUE(
      std::any_of(course->groups.begin(), course->groups.end(), [](auto const& group) {
        return group.spawn_type == Game::Units::SpawnType::WallSegment;
      }));
  EXPECT_TRUE(
      std::any_of(course->groups.begin(), course->groups.end(), [](auto const& group) {
        return group.spawn_type == Game::Units::SpawnType::Barracks;
      }));
}

TEST(ArenaScenariosTest, ArmyFormationScenariosIssueFormationMoves) {
  for (const auto& option : Arena::Scenarios::options()) {
    if (!option.id.startsWith(QStringLiteral("army_formation_"))) {
      continue;
    }
    auto const* scenario = Arena::Scenarios::find_definition(option.id);
    ASSERT_NE(scenario, nullptr) << option.id.toStdString();
    EXPECT_TRUE(std::any_of(scenario->steps.begin(),
                            scenario->steps.end(),
                            [](auto const& step) {
                              return step.command ==
                                         Arena::ScenarioCommandKind::FormationMove ||
                                     step.command ==
                                         Arena::ScenarioCommandKind::FormArmy;
                            }))
        << option.id.toStdString() << " never issues a formation order";
  }
}

TEST(ArenaScenariosTest, DefensiveLayoutScenariosUseOneLogicalUnit) {
  struct Case {
    QString id;
    Game::Systems::NationID nation;
  };
  const Case cases[] = {
      {QStringLiteral("unit_layout_testudo_lock"),
       Game::Systems::NationID::RomanRepublic},
      {QStringLiteral("unit_layout_shield_wall_lock"),
       Game::Systems::NationID::Carthage},
  };

  for (auto const& entry : cases) {
    auto const* scenario = Arena::Scenarios::find_definition(entry.id);
    ASSERT_NE(scenario, nullptr) << entry.id.toStdString();
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << entry.id.toStdString();

    auto const cohort = std::find_if(
        scenario->groups.begin(), scenario->groups.end(), [](auto const& group) {
          return group.name == QStringLiteral("cohort");
        });
    ASSERT_NE(cohort, scenario->groups.end()) << entry.id.toStdString();
    EXPECT_EQ(cohort->nation_id, entry.nation) << entry.id.toStdString();
    EXPECT_EQ(cohort->troop_type, Game::Units::TroopType::Swordsman)
        << entry.id.toStdString();
    EXPECT_EQ(cohort->count, 1)
        << entry.id.toStdString()
        << " must demonstrate an internal soldier layout, not an army formation";

    auto const engage = std::find_if(
        scenario->steps.begin(), scenario->steps.end(), [](auto const& step) {
          return step.command == Arena::ScenarioCommandKind::Guard && step.enabled;
        });
    ASSERT_NE(engage, scenario->steps.end())
        << entry.id.toStdString() << " never enters Defense Mode";
    EXPECT_TRUE(engage->target_group.isEmpty())
        << entry.id.toStdString()
        << " must not move the logical unit into an inter-unit slot";

    EXPECT_TRUE(std::any_of(scenario->steps.begin(),
                            scenario->steps.end(),
                            [](auto const& step) {
                              return step.command ==
                                         Arena::ScenarioCommandKind::Guard &&
                                     !step.enabled;
                            }))
        << entry.id.toStdString() << " never leaves Defense Mode again";
  }
}

TEST(ArenaScenariosTest, FlamingSiegeScenarioSeparatesFireFromMeleeDamage) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_structure_flaming_siege_id));
  ASSERT_NE(scenario, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*scenario).empty());

  using Kind = Arena::ArenaExpectationKind;
  EXPECT_TRUE(has_expectation(*scenario,
                              Kind::FlamingProjectileObserved,
                              QStringLiteral("fire_catapult"),
                              QStringLiteral("burning_home")));
  EXPECT_TRUE(has_expectation(
      *scenario, Kind::StructureFireObserved, QStringLiteral("burning_home")));
  EXPECT_TRUE(has_expectation(
      *scenario, Kind::NoStructureFireObserved, QStringLiteral("chipped_wall")));
}

TEST(ArenaScenariosTest, MeleeDestructionScenarioDemandsAFlamelessCollapse) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_structure_melee_destruction_id));
  ASSERT_NE(scenario, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*scenario).empty());

  using Kind = Arena::ArenaExpectationKind;
  EXPECT_TRUE(
      has_expectation(*scenario, Kind::GroupDestroyed, QStringLiteral("doomed_wall")));
  EXPECT_TRUE(has_expectation(
      *scenario, Kind::NoStructureFireObserved, QStringLiteral("doomed_wall")));
  EXPECT_FALSE(has_expectation(*scenario, Kind::StructureFireObserved));
}

TEST(ArenaScenariosTest, StructureLifecycleScenariosCoverEveryStateOfAStructure) {
  using Kind = Arena::ArenaExpectationKind;
  namespace S = Arena::Scenarios;

  auto const* stages =
      S::find_definition(QString::fromLatin1(S::k_structure_damage_stages_id));
  ASSERT_NE(stages, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*stages).empty());
  for (auto const& group : stages->groups) {
    EXPECT_TRUE(has_expectation(*stages, Kind::StructureCollapseObserved, group.name))
        << group.name.toStdString() << " must be seen coming down, not vanishing";
    EXPECT_TRUE(has_expectation(*stages, Kind::GroupDestroyed, group.name));
  }

  auto const* repair =
      S::find_definition(QString::fromLatin1(S::k_structure_repair_id));
  ASSERT_NE(repair, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*repair).empty());
  EXPECT_TRUE(
      has_expectation(*repair, Kind::StructureRepairObserved, QStringLiteral("home")));

  auto const* dismantle =
      S::find_definition(QString::fromLatin1(S::k_structure_dismantle_id));
  ASSERT_NE(dismantle, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*dismantle).empty());
  EXPECT_TRUE(has_expectation(
      *dismantle, Kind::StructureDismantleObserved, QStringLiteral("home")));
  EXPECT_FALSE(has_expectation(*dismantle, Kind::StructureCollapseObserved))
      << "a dismantled building is taken apart, not knocked down";

  auto const* construction =
      S::find_definition(QString::fromLatin1(S::k_structure_construction_id));
  ASSERT_NE(construction, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*construction).empty());
  EXPECT_TRUE(has_expectation(*construction, Kind::OwnerCompletesConstruction));
}

TEST(ArenaScenariosTest, RetargetScenarioChecksBothAmmunitionTypes) {
  auto const* scenario = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_catapult_ammunition_retarget_id));
  ASSERT_NE(scenario, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*scenario).empty());

  using Kind = Arena::ArenaExpectationKind;
  EXPECT_TRUE(has_expectation(*scenario,
                              Kind::FlamingProjectileObserved,
                              QStringLiteral("swing_catapult"),
                              QStringLiteral("swing_barracks")));
  EXPECT_TRUE(has_expectation(*scenario,
                              Kind::NoFlamingProjectileObserved,
                              QStringLiteral("swing_catapult"),
                              QStringLiteral("swing_infantry")));

  auto const retarget = std::find_if(
      scenario->steps.begin(), scenario->steps.end(), [](auto const& step) {
        return step.target_group == QStringLiteral("swing_infantry") &&
               step.command == Arena::ScenarioCommandKind::Attack;
      });
  ASSERT_NE(retarget, scenario->steps.end());
  EXPECT_GT(retarget->trigger.time_seconds, 0.0F);
}

TEST(ArenaScenariosTest, TheKingdomEstateKeepsItsWorkOutsideTheTown) {
  const auto* scene = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_ai_kingdom_rise_id));
  ASSERT_NE(scene, nullptr);
  EXPECT_TRUE(Arena::validate_scenario(*scene).empty());

  ASSERT_EQ(scene->battle_sides.size(), 1U);
  for (const auto& group : scene->groups) {
    EXPECT_EQ(group.owner_id, scene->battle_sides.front().owner_id)
        << group.name.toStdString() << " gives the estate an opponent";
    EXPECT_TRUE(group.ai_controlled) << group.name.toStdString();
  }

  constexpr float k_town_reach = 34.0F;
  const auto is_harvestable = [](const QString& type) {
    return type.endsWith(QStringLiteral("_tree")) ||
           type == QStringLiteral("boulder") || type == QStringLiteral("iron_ore");
  };
  for (const auto& patch : scene->resource_patches) {
    if (!is_harvestable(patch.prop_type)) {
      continue;
    }
    for (int index = 0; index < patch.count; ++index) {
      const QVector3D at = patch.origin + (patch.spacing * index);
      EXPECT_GE(std::hypot(at.x(), at.z()), k_town_reach)
          << patch.prop_type.toStdString() << " " << index << " at " << at.x() << ", "
          << at.z() << " stands where the town will be built";
    }
  }
}

TEST(ArenaScenariosTest, TheKingdomEstateRoadsRunFromEdgeToEdge) {
  const auto* scene = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_ai_kingdom_rise_id));
  ASSERT_NE(scene, nullptr);
  ASSERT_FALSE(scene->roads.empty());

  const float map_reach = static_cast<float>(scene->terrain_grid_extent) * 0.5F;
  constexpr float k_join = 0.01F;

  const auto shares_endpoint = [&](const QVector3D& point) {
    int touches = 0;
    for (const auto& road : scene->roads) {
      touches += static_cast<int>((road.start - point).length() <= k_join);
      touches += static_cast<int>((road.end - point).length() <= k_join);
    }
    return touches > 1;
  };
  const auto lands_on_a_bridge = [&](const QVector3D& point) {
    return std::any_of(scene->bridges.begin(),
                       scene->bridges.end(),
                       [&](const Game::Map::Bridge& bridge) {
                         return (bridge.start - point).length() <= k_join ||
                                (bridge.end - point).length() <= k_join;
                       });
  };
  const auto leaves_the_map = [&](const QVector3D& point) {
    return std::abs(point.x()) >= map_reach || std::abs(point.z()) >= map_reach;
  };

  for (const auto& road : scene->roads) {
    for (const QVector3D& end : {road.start, road.end}) {
      EXPECT_TRUE(shares_endpoint(end) || lands_on_a_bridge(end) || leaves_the_map(end))
          << "a road ends at " << end.x() << ", " << end.z()
          << ", which is neither a junction, a bridge, nor off the map";
    }
  }

  for (const auto& bridge : scene->bridges) {
    for (const QVector3D& landing : {bridge.start, bridge.end}) {
      EXPECT_TRUE(std::any_of(scene->roads.begin(),
                              scene->roads.end(),
                              [&](const Game::Map::RoadSegment& road) {
                                return (road.start - landing).length() <= k_join ||
                                       (road.end - landing).length() <= k_join;
                              }))
          << "the bridge landing at " << landing.x() << ", " << landing.z()
          << " has no road on it";
    }
  }
}

TEST(ArenaScenariosTest, ListsEverySettlementAndEconomyScenario) {
  for (auto const* settlement_id : {Arena::Scenarios::k_village_harvest_cycle_id,
                                    Arena::Scenarios::k_village_day_life_id,
                                    Arena::Scenarios::k_colony_founding_id,
                                    Arena::Scenarios::k_village_raid_id,
                                    Arena::Scenarios::k_frontier_outpost_id,
                                    Arena::Scenarios::k_riverside_mill_town_id,
                                    Arena::Scenarios::k_quarry_camp_id,
                                    Arena::Scenarios::k_trade_road_convoy_id}) {
    EXPECT_NE(Arena::Scenarios::find_definition(QString::fromLatin1(settlement_id)),
              nullptr)
        << settlement_id;
  }
}

TEST(ArenaScenariosTest, EachSettlementLaysItsStreetsInOneStyle) {

  for (const auto& scenario : Arena::Scenarios::definitions()) {

    const bool is_settlement =
        std::any_of(scenario.groups.begin(), scenario.groups.end(), [](auto const& g) {
          return g.spawn_type.has_value() &&
                 Game::Units::is_building_spawn(*g.spawn_type);
        });
    if (!is_settlement) {
      continue;
    }

    std::set<std::string> styles;
    for (const auto& road : scenario.roads) {
      styles.insert(road.style.trimmed().toLower().toStdString());
    }
    EXPECT_LE(styles.size(), 1U)
        << scenario.id.toStdString()
        << " mixes road styles; a settlement paves its streets one way";
  }
}

TEST(ArenaScenariosTest, InhabitedSettlementsProveTheirDailyLife) {

  for (const auto& scenario : Arena::Scenarios::definitions()) {
    std::set<QString> resident_groups;
    for (const auto& group : scenario.groups) {
      if (group.settlement_resident) {
        resident_groups.insert(group.name);
        EXPECT_GT(group.settlement_roam_radius, 0.0F)
            << scenario.id.toStdString() << "/" << group.name.toStdString();
      }
    }
    if (resident_groups.empty()) {
      continue;
    }

    const bool asserts_movement = std::any_of(
        scenario.expectations.begin(),
        scenario.expectations.end(),
        [&](const auto& item) {
          return item.kind == Arena::ArenaExpectationKind::MovementAnimationObserved &&
                 resident_groups.contains(item.group);
        });
    EXPECT_TRUE(asserts_movement)
        << scenario.id.toStdString()
        << " spawns settlement residents but never requires them to be seen "
           "going about the settlement";
  }
}

TEST(ArenaScenariosTest, RampartsCloseWithGatesAndCornerTowers) {
  struct WalledSettlement {
    const char* id;
    const char* prefix;
  };
  for (auto const& walled :
       {WalledSettlement{Arena::Scenarios::k_roman_marching_camp_id, "castrum"},
        WalledSettlement{Arena::Scenarios::k_carthage_trade_town_id, "punic"}}) {
    auto const* scenario =
        Arena::Scenarios::find_definition(QString::fromLatin1(walled.id));
    ASSERT_NE(scenario, nullptr) << walled.id;

    std::set<QString> names;
    for (const auto& group : scenario->groups) {
      names.insert(group.name);
    }
    const QString prefix = QString::fromLatin1(walled.prefix);
    for (auto const* suffix : {"_gate_north",
                               "_gate_south",
                               "_gate_west",
                               "_gate_east",
                               "_tower_nw",
                               "_tower_ne",
                               "_tower_sw",
                               "_tower_se"}) {
      EXPECT_TRUE(names.contains(prefix + QString::fromLatin1(suffix)))
          << walled.id << " is missing " << suffix;
    }
  }
}

TEST(ArenaScenariosTest, FormationPromoScenariosDriveTheArmyFormationLayer) {
  using Intent = Game::Formation::ArmyFormationIntent;
  for (auto const* id :
       {"promo_rome_iron_line", "promo_carthage_crescent", "promo_rome_hill_drill"}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << id;

    EXPECT_GT(scenario->arena_floor_half_extent, 30.0F)
        << id << " manoeuvres an army and needs more than a duelling floor";

    std::set<QString> group_names;
    int soldiers = 0;
    for (auto const& group : scenario->groups) {
      group_names.insert(group.name);
      soldiers += group.count * std::max(1, group.individuals_per_unit);
    }
    EXPECT_GE(soldiers, 300) << id << " does not field an army";

    std::set<Intent> intents;
    for (auto const& step : scenario->steps) {
      if (step.command != Arena::ScenarioCommandKind::FormArmy) {
        continue;
      }
      intents.insert(step.formation.intent);
      EXPECT_FALSE(step.formation.groups.isEmpty())
          << id << " step " << step.name.toStdString() << " forms nobody";
      for (auto const& member : step.formation.groups) {
        EXPECT_TRUE(group_names.contains(member))
            << id << " forms unknown group " << member.toStdString();
      }
    }
    EXPECT_GE(intents.size(), 3U)
        << id << " shows too little of the formation vocabulary";
  }
}

namespace {

struct DuelFootprint {
  QString name;
  float x = 0.0F;
  float z = 0.0F;
  float half = 0.0F;
};

[[nodiscard]] auto building_half_extent(Game::Units::SpawnType type) -> float {
  switch (type) {
  case Game::Units::SpawnType::Farm:
    return 6.8F;
  case Game::Units::SpawnType::Barracks:
    return 4.33F;
  case Game::Units::SpawnType::Marketplace:
    return 2.75F;
  case Game::Units::SpawnType::Home:
    return 2.25F;
  case Game::Units::SpawnType::DefenseTower:
    return 1.3F;
  default:
    return 2.0F;
  }
}

[[nodiscard]] auto hill_reach(const Game::Map::TerrainFeature& feature) -> float {
  constexpr float k_campaign_widening = 1.18F;
  constexpr float k_organic_spread_margin = 1.5F;
  const float widened = feature.shape == Game::Map::HillShape::Blob
                            ? feature.radius * k_campaign_widening
                            : feature.radius;
  return widened + k_organic_spread_margin;
}

[[nodiscard]] auto duel_building_footprints(const Arena::ArenaScenarioDefinition& scene)
    -> std::vector<DuelFootprint> {
  std::vector<DuelFootprint> out;
  for (auto const& group : scene.groups) {
    if (!group.spawn_type.has_value() ||
        !Game::Units::is_building_spawn(*group.spawn_type)) {
      continue;
    }
    const float center = (static_cast<float>(group.count) - 1.0F) * 0.5F;
    for (int index = 0; index < group.count; ++index) {
      const auto offset = group.spacing * (static_cast<float>(index) - center);
      out.push_back(DuelFootprint{group.name,
                                  group.origin.x() + offset.x(),
                                  group.origin.z() + offset.z(),
                                  building_half_extent(*group.spawn_type)});
    }
  }
  return out;
}

} // namespace

TEST(ArenaScenariosTest, DuelTownsAreNeverRaisedOnTheBattlefieldHills) {
  for (auto const* id : {Arena::Scenarios::k_ai_duel_scipio_vs_fabius_id,
                         Arena::Scenarios::k_ai_duel_marcellus_vs_hanno_id,
                         Arena::Scenarios::k_ai_duel_hannibal_vs_hasdrubal_id,
                         Arena::Scenarios::k_ai_war_of_towns_id}) {
    auto const* scene = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scene, nullptr) << id;

    auto const footprints = duel_building_footprints(*scene);
    ASSERT_FALSE(footprints.empty()) << id << " places no buildings at all";

    for (auto const& building : footprints) {
      for (auto const& feature : scene->terrain_features) {
        if (feature.type != Game::Map::TerrainType::Hill) {
          continue;
        }
        const float dx = building.x - feature.center_x;
        const float dz = building.z - feature.center_z;
        const float distance = std::hypot(dx, dz);
        const float clearance = hill_reach(feature) + building.half;
        EXPECT_GE(distance, clearance)
            << id << ": " << building.name.toStdString() << " at " << building.x << ","
            << building.z << " stands " << distance << "m from a hill centred at "
            << feature.center_x << "," << feature.center_z << " that reaches "
            << clearance << "m";
      }
    }
  }
}

TEST(ArenaScenariosTest, DuelBridgeLandingsClearTheBattlefieldHills) {
  constexpr float k_deck_landing_run = 5.06F;
  constexpr float k_deck_half_width = 4.0F;

  for (auto const* id : {Arena::Scenarios::k_ai_duel_scipio_vs_fabius_id,
                         Arena::Scenarios::k_ai_war_of_towns_id}) {
    auto const* scene = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scene, nullptr) << id;
    ASSERT_FALSE(scene->bridges.empty()) << id << " has no crossing";

    for (auto const& bridge : scene->bridges) {
      auto direction = bridge.end - bridge.start;
      const float length = std::hypot(direction.x(), direction.z());
      ASSERT_GT(length, 0.01F) << id << " has a degenerate bridge";
      direction /= length;

      for (const auto& landing : {bridge.start - direction * k_deck_landing_run,
                                  bridge.end + direction * k_deck_landing_run}) {
        for (auto const& feature : scene->terrain_features) {
          if (feature.type != Game::Map::TerrainType::Hill) {
            continue;
          }
          const float dx = landing.x() - feature.center_x;
          const float dz = landing.z() - feature.center_z;
          const float distance = std::hypot(dx, dz);
          const float clearance = hill_reach(feature) + k_deck_half_width;
          EXPECT_GE(distance, clearance)
              << id << ": a bridge landing at " << landing.x() << "," << landing.z()
              << " sits " << distance << "m from a hill centred at " << feature.center_x
              << "," << feature.center_z << ", so terrain rises through the deck";
        }
      }
    }
  }
}

namespace {

constexpr float k_duel_tile = 1.0F;

[[nodiscard]] auto duel_terrain(const Arena::ArenaScenarioDefinition& scene)
    -> Game::Map::TerrainHeightMap {
  const int cells = scene.terrain_grid_extent;
  Game::Map::TerrainHeightMap terrain(cells, cells, k_duel_tile);
  terrain.build_from_features(scene.terrain_features);
  terrain.add_river_segments(scene.rivers);
  terrain.add_bridges(scene.bridges);
  return terrain;
}

[[nodiscard]] auto to_cell(float world, int cells) -> int {
  return static_cast<int>(
      std::lround((world / k_duel_tile) + (static_cast<float>(cells) * 0.5F - 0.5F)));
}

[[nodiscard]] auto reachable_cells(const Game::Map::TerrainHeightMap& terrain,
                                   int cells,
                                   int start_x,
                                   int start_z) -> std::vector<bool> {
  std::vector<bool> seen(static_cast<std::size_t>(cells) * cells, false);
  if (!terrain.is_walkable(start_x, start_z)) {
    return seen;
  }
  std::vector<std::pair<int, int>> stack{{start_x, start_z}};
  seen[static_cast<std::size_t>(start_z) * cells + start_x] = true;
  while (!stack.empty()) {
    const auto [x, z] = stack.back();
    stack.pop_back();
    for (const auto& step :
         {std::pair{1, 0}, std::pair{-1, 0}, std::pair{0, 1}, std::pair{0, -1}}) {
      const int nx = x + step.first;
      const int nz = z + step.second;
      if (nx < 0 || nz < 0 || nx >= cells || nz >= cells) {
        continue;
      }
      const auto index = static_cast<std::size_t>(nz) * cells + nx;
      if (seen[index] || !terrain.is_walkable(nx, nz)) {
        continue;
      }
      seen[index] = true;
      stack.emplace_back(nx, nz);
    }
  }
  return seen;
}

} // namespace

TEST(ArenaScenariosTest, DuelArmiesCanMarchFromOneTownToTheOther) {
  for (auto const* id : {Arena::Scenarios::k_ai_duel_scipio_vs_fabius_id,
                         Arena::Scenarios::k_ai_war_of_towns_id}) {
    auto const* scene = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scene, nullptr) << id;
    ASSERT_EQ(scene->battle_sides.size(), 2U) << id;

    const int cells = scene->terrain_grid_extent;
    const auto terrain = duel_terrain(*scene);

    const auto& north = scene->battle_sides.front().home;
    const auto& south = scene->battle_sides.back().home;
    const int start_x = to_cell(north.x(), cells);
    const int start_z = to_cell(north.z(), cells);
    const int goal_x = to_cell(south.x(), cells);
    const int goal_z = to_cell(south.z(), cells);

    ASSERT_TRUE(terrain.is_walkable(start_x, start_z))
        << id << ": the north base does not stand on walkable ground";
    ASSERT_TRUE(terrain.is_walkable(goal_x, goal_z))
        << id << ": the south base does not stand on walkable ground";

    const auto seen = reachable_cells(terrain, cells, start_x, start_z);
    EXPECT_TRUE(seen[static_cast<std::size_t>(goal_z) * cells + goal_x])
        << id
        << ": no walkable route joins the two bases, so neither army can ever "
           "reach the other";
  }
}

TEST(ArenaScenariosTest, DuelCrossingIsWideEnoughForAColumn) {
  constexpr int k_min_lane_cells = 4;

  for (auto const* id : {Arena::Scenarios::k_ai_duel_scipio_vs_fabius_id,
                         Arena::Scenarios::k_ai_war_of_towns_id}) {
    auto const* scene = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scene, nullptr) << id;
    ASSERT_FALSE(scene->bridges.empty()) << id;

    const int cells = scene->terrain_grid_extent;
    const auto terrain = duel_terrain(*scene);
    const auto& bridge = terrain.get_bridges().front();

    auto span = bridge.end - bridge.start;
    const float length = std::hypot(span.x(), span.z());
    ASSERT_GT(length, 0.01F) << id;
    const QVector3D along(span.x() / length, 0.0F, span.z() / length);
    const QVector3D across(-along.z(), 0.0F, along.x());

    int narrowest = std::numeric_limits<int>::max();
    float narrowest_at = 0.0F;
    for (float travelled = 0.0F; travelled <= length; travelled += k_duel_tile) {
      const QVector3D centre = bridge.start + along * travelled;
      int lane = 0;
      for (float offset = -bridge.width; offset <= bridge.width;
           offset += k_duel_tile) {
        const QVector3D probe = centre + across * offset;
        const int cell_x = to_cell(probe.x(), cells);
        const int cell_z = to_cell(probe.z(), cells);
        if (cell_x < 0 || cell_z < 0 || cell_x >= cells || cell_z >= cells) {
          continue;
        }
        lane += terrain.is_walkable(cell_x, cell_z) ? 1 : 0;
      }
      if (lane < narrowest) {
        narrowest = lane;
        narrowest_at = travelled;
      }
    }

    EXPECT_GE(narrowest, k_min_lane_cells)
        << id << ": the crossing pinches to " << narrowest << " walkable cells "
        << narrowest_at << "m along the deck, so an army has to file over it";
  }
}

TEST(ArenaScenariosTest, RockfallAmbushScenariosStrikeAColumnInAnAlpinePass) {
  for (auto const* id : {Arena::Scenarios::k_rockfall_alpine_pass_id,
                         Arena::Scenarios::k_rockfall_ai_defenders_id}) {
    EXPECT_NE(Arena::Scenarios::find_option(QString::fromLatin1(id)), nullptr) << id;
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << id;
    EXPECT_TRUE(scenario->terrain_snowbound) << id;
    EXPECT_FALSE(scenario->rockfall_traps.empty()) << id;
    bool expects_launched_casualties = false;
    for (auto const& expectation : scenario->expectations) {
      expects_launched_casualties =
          expects_launched_casualties ||
          expectation.kind == Arena::ArenaExpectationKind::LaunchedCasualtyObserved;
    }
    EXPECT_TRUE(expects_launched_casualties) << id;
  }

  auto const* pass = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_rockfall_alpine_pass_id));
  ASSERT_NE(pass, nullptr);
  EXPECT_TRUE(std::any_of(pass->steps.begin(), pass->steps.end(), [](auto const& step) {
    return step.command == Arena::ScenarioCommandKind::TriggerRockfall &&
           step.zone_id == QStringLiteral("north_heights");
  })) << "the northern heights are released by script";

  auto broken = *pass;
  for (auto& step : broken.steps) {
    if (step.command == Arena::ScenarioCommandKind::TriggerRockfall) {
      step.zone_id = QStringLiteral("nowhere");
    }
  }
  EXPECT_FALSE(Arena::validate_scenario(broken).empty())
      << "a step naming an unknown trap is rejected";
}

TEST(ArenaScenariosTest, RaftScenariosFerryAGroupAcrossAWideRiver) {
  for (auto const* id : {Arena::Scenarios::k_raft_crossing_id,
                         Arena::Scenarios::k_raft_contested_crossing_id}) {
    EXPECT_NE(Arena::Scenarios::find_option(QString::fromLatin1(id)), nullptr) << id;
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << id;
    ASSERT_FALSE(scenario->rafts.empty()) << id;
    ASSERT_FALSE(scenario->rivers.empty()) << id;
    EXPECT_TRUE(Game::Systems::RaftSystem::river_admits_raft(scenario->rivers[0].width))
        << id << " floats its raft on a river too narrow to carry one";
    EXPECT_TRUE(std::any_of(scenario->steps.begin(),
                            scenario->steps.end(),
                            [](auto const& step) {
                              return step.command ==
                                     Arena::ScenarioCommandKind::CrossByRaft;
                            }))
        << id << " orders the crossing the way the HUD button does";
    EXPECT_TRUE(std::any_of(scenario->expectations.begin(),
                            scenario->expectations.end(),
                            [](auto const& expectation) {
                              return expectation.kind ==
                                     Arena::ArenaExpectationKind::RaftFerryObserved;
                            }))
        << id;
  }

  auto broken = *Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_raft_crossing_id));
  broken.rivers.clear();
  EXPECT_FALSE(Arena::validate_scenario(broken).empty())
      << "a raft without a river is rejected";
}

TEST(ArenaScenariosTest, FordScenariosWadeTroopsAcrossAFordableRiver) {
  for (auto const* id : {Arena::Scenarios::k_ford_legion_crossing_id,
                         Arena::Scenarios::k_ford_mounted_crossing_id}) {
    EXPECT_NE(Arena::Scenarios::find_option(QString::fromLatin1(id)), nullptr) << id;
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << id;
    ASSERT_FALSE(scenario->rivers.empty()) << id;
    ASSERT_FALSE(scenario->fords.empty()) << id;
    EXPECT_FALSE(scenario->rivers.front().ford.has_value())
        << id << " keeps the rest of the river impassable";
    EXPECT_TRUE(std::any_of(scenario->expectations.begin(),
                            scenario->expectations.end(),
                            [](auto const& expectation) {
                              return expectation.kind ==
                                     Arena::ArenaExpectationKind::FordWadedObserved;
                            }))
        << id;
  }

  auto broken = *Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_ford_legion_crossing_id));
  broken.rivers.clear();
  EXPECT_FALSE(Arena::validate_scenario(broken).empty())
      << "a ford without a river is rejected";
}

TEST(ArenaScenariosTest, HillRampScenariosRollTheStagedStoneCache) {
  for (auto const* id : {Arena::Scenarios::k_rockfall_hill_ramp_id,
                         Arena::Scenarios::k_rockfall_hill_ai_id}) {
    auto const* scenario = Arena::Scenarios::find_definition(QString::fromLatin1(id));
    ASSERT_NE(scenario, nullptr) << id;
    EXPECT_TRUE(Arena::validate_scenario(*scenario).empty()) << id;
    EXPECT_TRUE(std::any_of(scenario->terrain_features.begin(),
                            scenario->terrain_features.end(),
                            [](auto const& feature) {
                              return feature.type == Game::Map::TerrainType::Hill &&
                                     !feature.entrances.empty();
                            }))
        << id << " needs a hill ramp for the map to stage a cache on";
    EXPECT_TRUE(scenario->rockfall_traps.empty())
        << id << " relies on the cache every hill ramp gets";
  }

  auto const* ramp = Arena::Scenarios::find_definition(
      QString::fromLatin1(Arena::Scenarios::k_rockfall_hill_ramp_id));
  ASSERT_NE(ramp, nullptr);
  EXPECT_TRUE(std::any_of(ramp->steps.begin(), ramp->steps.end(), [](auto const& step) {
    return step.command == Arena::ScenarioCommandKind::RollStones &&
           step.group == QStringLiteral("defenders");
  })) << "the defenders are ordered to roll, as the HUD order does";
}
