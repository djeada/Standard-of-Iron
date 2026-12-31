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
#include "game/units/commander_catalog.h"
#include "game/units/spawn_type.h"
#include "tools/arena/arena_scenario.h"
#include "tools/arena/arena_scenarios.h"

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
