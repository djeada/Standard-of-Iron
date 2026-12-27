#include <algorithm>
#include <gtest/gtest.h>
#include <type_traits>
#include <utility>

#include "game/systems/default_content.h"
#include "game/systems/nation_loader.h"
#include "game/systems/nation_registry.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/troop_catalog.h"
#include "game/units/troop_catalog_loader.h"

namespace {

template <typename T, typename = void>
struct HasSelectionRingYOffsetMember : std::false_type {};

template <typename T>
struct HasSelectionRingYOffsetMember<
    T,
    std::void_t<decltype(std::declval<T>().selection_ring_y_offset)>> : std::true_type {
};

static_assert(!HasSelectionRingYOffsetMember<Game::Systems::NationTroopVariant>::value);
static_assert(!HasSelectionRingYOffsetMember<Game::Units::TroopVisualStats>::value);

TEST(NationLoader, ArcherProfilesKeepDefaultSelectionRingGroundOffset) {
  auto const nations = Game::Systems::NationLoader::load_default_nations();
  ASSERT_FALSE(nations.empty());

  auto& registry = Game::Systems::NationRegistry::instance();
  registry.clear();
  registry.clear_player_assignments();
  for (const auto& nation : nations) {
    registry.register_nation(nation);
  }

  auto& profiles = Game::Systems::TroopProfileService::instance();
  profiles.clear();

  auto const roman = profiles.get_profile(Game::Systems::NationID::RomanRepublic,
                                          Game::Units::TroopType::Archer);
  auto const carthage = profiles.get_profile(Game::Systems::NationID::Carthage,
                                             Game::Units::TroopType::Archer);

  EXPECT_FLOAT_EQ(roman.visuals.selection_ring_ground_offset, 0.0F);
  EXPECT_FLOAT_EQ(carthage.visuals.selection_ring_ground_offset, 0.0F);
}

TEST(NationLoader, ArcherProfilesReceiveRangeMultiplierAcrossNations) {
  auto const nations = Game::Systems::NationLoader::load_default_nations();
  ASSERT_FALSE(nations.empty());

  auto& registry = Game::Systems::NationRegistry::instance();
  registry.clear();
  registry.clear_player_assignments();
  for (const auto& nation : nations) {
    registry.register_nation(nation);
  }

  auto& profiles = Game::Systems::TroopProfileService::instance();
  profiles.clear();

  auto const roman_archer = profiles.get_profile(Game::Systems::NationID::RomanRepublic,
                                                 Game::Units::TroopType::Archer);
  auto const roman_horse_archer = profiles.get_profile(
      Game::Systems::NationID::RomanRepublic, Game::Units::TroopType::HorseArcher);
  auto const carthage_archer = profiles.get_profile(Game::Systems::NationID::Carthage,
                                                    Game::Units::TroopType::Archer);
  auto const carthage_horse_archer = profiles.get_profile(
      Game::Systems::NationID::Carthage, Game::Units::TroopType::HorseArcher);

  EXPECT_FLOAT_EQ(roman_archer.combat.ranged_range, 11.4F);
  EXPECT_FLOAT_EQ(roman_horse_archer.combat.ranged_range, 12.9F);
  EXPECT_FLOAT_EQ(carthage_archer.combat.ranged_range, 10.8F);

  EXPECT_FLOAT_EQ(carthage_horse_archer.combat.ranged_range, 6.9F);
}

TEST(NationLoader, RomeAndCarthageRecruitFromTheirOwnRosters) {
  auto const nations = Game::Systems::NationLoader::load_default_nations();
  const Game::Systems::Nation* rome = nullptr;
  const Game::Systems::Nation* carthage = nullptr;
  for (const auto& nation : nations) {
    if (nation.id == Game::Systems::NationID::RomanRepublic) {
      rome = &nation;
    } else if (nation.id == Game::Systems::NationID::Carthage) {
      carthage = &nation;
    }
  }
  ASSERT_NE(rome, nullptr);
  ASSERT_NE(carthage, nullptr);
  using Game::Systems::ResourceType;
  using Game::Units::TroopType;

  const auto* horse_archer = rome->get_troop(TroopType::HorseArcher);
  ASSERT_NE(horse_archer, nullptr) << "missions still field Roman horse archers";
  EXPECT_FALSE(horse_archer->recruitable) << "Rome loses the horse archer";
  const auto* equites = rome->get_troop(TroopType::MountedSwordsman);
  ASSERT_NE(equites, nullptr);
  EXPECT_TRUE(equites->recruitable);
  EXPECT_EQ(equites->max_squads, 4) << "Rome's cavalry was weak: four squads";

  const auto* hastati = rome->get_troop(TroopType::Swordsman);
  ASSERT_NE(hastati, nullptr);
  EXPECT_EQ(hastati->resource_costs.get(ResourceType::Iron), 20);
  EXPECT_TRUE(hastati->fabrica_discount);
  const auto* cretans = rome->get_troop(TroopType::Archer);
  ASSERT_NE(cretans, nullptr);
  EXPECT_EQ(cretans->resource_costs.get(ResourceType::Iron), 0);
  EXPECT_EQ(cretans->resource_costs.get(ResourceType::Gold), 40)
      << "Cretan archers are hired with gold, not iron";

  EXPECT_EQ(rome->economy.civilian_reserve_grant, 18);
  EXPECT_EQ(carthage->economy.civilian_reserve_grant, 12)
      << "Carthage's citizens are few";
}

TEST(NationLoader, FrontlineProfilesKeepCatalogFormationSpacing) {
  auto const nations = Game::Systems::NationLoader::load_default_nations();
  ASSERT_FALSE(nations.empty());

  auto& registry = Game::Systems::NationRegistry::instance();
  registry.clear();
  registry.clear_player_assignments();
  for (const auto& nation : nations) {
    registry.register_nation(nation);
  }

  auto& profiles = Game::Systems::TroopProfileService::instance();
  profiles.clear();

  auto const roman = profiles.get_profile(Game::Systems::NationID::RomanRepublic,
                                          Game::Units::TroopType::Swordsman);
  auto const carthage = profiles.get_profile(Game::Systems::NationID::Carthage,
                                             Game::Units::TroopType::Spearman);

  EXPECT_FLOAT_EQ(roman.visuals.formation_spacing, 1.05F);
  EXPECT_FLOAT_EQ(carthage.visuals.formation_spacing, 1.05F);
}

TEST(NationLoader, CivilianProfilesUseNationSpecificRenderersWhenAvailable) {
  auto const nations = Game::Systems::NationLoader::load_default_nations();
  ASSERT_FALSE(nations.empty());

  auto& registry = Game::Systems::NationRegistry::instance();
  registry.clear();
  registry.clear_player_assignments();
  for (const auto& nation : nations) {
    registry.register_nation(nation);
  }

  auto& profiles = Game::Systems::TroopProfileService::instance();
  profiles.clear();

  auto const roman = profiles.get_profile(Game::Systems::NationID::RomanRepublic,
                                          Game::Units::TroopType::Civilian);
  auto const carthage = profiles.get_profile(Game::Systems::NationID::Carthage,
                                             Game::Units::TroopType::Civilian);

  EXPECT_EQ(roman.display_name, "Civilian");
  EXPECT_EQ(roman.visuals.renderer_id, "troops/roman/civilian");
  EXPECT_EQ(carthage.display_name, "Civilian");
  EXPECT_EQ(carthage.visuals.renderer_id, "troops/carthage/civilian");
}

TEST(NationLoader, ArcherProfilesReceiveRangeMultiplierWithoutNationData) {
  auto& registry = Game::Systems::NationRegistry::instance();
  registry.clear();
  registry.clear_player_assignments();

  Game::Units::TroopCatalog::instance().reset_to_defaults();

  auto& profiles = Game::Systems::TroopProfileService::instance();
  profiles.clear();

  auto const archer = profiles.get_profile(Game::Systems::NationID::RomanRepublic,
                                           Game::Units::TroopType::Archer);
  auto const horse_archer = profiles.get_profile(Game::Systems::NationID::RomanRepublic,
                                                 Game::Units::TroopType::HorseArcher);

  constexpr float k_expected_multiplier = 1.5F;
  auto const& catalog = Game::Units::TroopCatalog::instance();
  auto const& archer_class =
      catalog.get_class_or_fallback(Game::Units::TroopType::Archer);
  auto const& horse_archer_class =
      catalog.get_class_or_fallback(Game::Units::TroopType::HorseArcher);

  EXPECT_FLOAT_EQ(archer.combat.ranged_range,
                  archer_class.combat.ranged_range * k_expected_multiplier);
  EXPECT_FLOAT_EQ(horse_archer.combat.ranged_range,
                  horse_archer_class.combat.ranged_range * k_expected_multiplier);
  EXPECT_GT(archer.combat.ranged_range, archer_class.combat.ranged_range);
}

TEST(NationLoader, CommanderProfilesKeepFallbackRenderersWithoutNationData) {
  auto& registry = Game::Systems::NationRegistry::instance();
  registry.clear();
  registry.clear_player_assignments();

  Game::Units::TroopCatalog::instance().reset_to_defaults();

  auto& profiles = Game::Systems::TroopProfileService::instance();
  profiles.clear();

  auto const fabius =
      profiles.get_profile(Game::Systems::NationID::RomanRepublic,
                           Game::Units::TroopType::RomanLegionOrganizer);
  auto const scipio = profiles.get_profile(Game::Systems::NationID::RomanRepublic,
                                           Game::Units::TroopType::RomanVeteranConsul);
  auto const marcellus =
      profiles.get_profile(Game::Systems::NationID::RomanRepublic,
                           Game::Units::TroopType::RomanFieldCommander);
  auto const hanno =
      profiles.get_profile(Game::Systems::NationID::Carthage,
                           Game::Units::TroopType::CarthageSpearCommander);
  auto const hasdrubal = profiles.get_profile(
      Game::Systems::NationID::Carthage, Game::Units::TroopType::CarthageBowCommander);
  auto const hannibal =
      profiles.get_profile(Game::Systems::NationID::Carthage,
                           Game::Units::TroopType::CarthageSwordCommander);

  EXPECT_EQ(fabius.visuals.renderer_id, "troops/roman/commanders/fabius_maximus");
  EXPECT_EQ(scipio.visuals.renderer_id, "troops/roman/commanders/scipio_africanus");
  EXPECT_EQ(marcellus.visuals.renderer_id, "troops/roman/commanders/marcellus");
  EXPECT_EQ(hanno.visuals.renderer_id, "troops/carthage/commanders/hanno_the_great");
  EXPECT_EQ(hasdrubal.visuals.renderer_id,
            "troops/carthage/commanders/hasdrubal_barca");
  EXPECT_EQ(hannibal.visuals.renderer_id, "troops/carthage/commanders/hannibal_barca");
}

TEST(NationLoader, ProfilesPreserveConfiguredResourceCostsAcrossNations) {
  ASSERT_TRUE(Game::Units::TroopCatalogLoader::load_default_catalog());
  auto const nations = Game::Systems::NationLoader::load_default_nations();
  ASSERT_FALSE(nations.empty());

  auto& registry = Game::Systems::NationRegistry::instance();
  registry.clear();
  registry.clear_player_assignments();
  for (const auto& nation : nations) {
    registry.register_nation(nation);
  }

  auto& profiles = Game::Systems::TroopProfileService::instance();
  profiles.clear();

  auto const roman_archer = profiles.get_profile(Game::Systems::NationID::RomanRepublic,
                                                 Game::Units::TroopType::Archer);
  auto const carthage_archer = profiles.get_profile(Game::Systems::NationID::Carthage,
                                                    Game::Units::TroopType::Archer);
  auto const roman_builder = profiles.get_profile(
      Game::Systems::NationID::RomanRepublic, Game::Units::TroopType::Builder);

  EXPECT_EQ(
      roman_archer.production.resource_costs.get(Game::Systems::ResourceType::Wood),
      30);
  EXPECT_EQ(
      carthage_archer.production.resource_costs.get(Game::Systems::ResourceType::Wood),
      30);
  EXPECT_EQ(
      roman_builder.production.resource_costs.get(Game::Systems::ResourceType::Wood),
      20);
  EXPECT_EQ(
      roman_builder.production.resource_costs.get(Game::Systems::ResourceType::Food),
      0);
}

TEST(NationLoader, IronSepulcherRoundTripsNationId) {
  Game::Systems::NationID parsed{};
  EXPECT_TRUE(
      Game::Systems::try_parse_nation_id(QStringLiteral("iron_sepulcher"), parsed));
  EXPECT_EQ(parsed, Game::Systems::NationID::IronSepulcher);
  EXPECT_EQ(Game::Systems::nation_id_to_qstring(Game::Systems::NationID::IronSepulcher),
            QStringLiteral("iron_sepulcher"));
}

TEST(NationLoader, IronSepulcherMetadataLoadsAsNonPlayableRoster) {
  auto const nations = Game::Systems::NationLoader::load_default_nations();
  ASSERT_FALSE(nations.empty());

  auto const it = std::find_if(
      nations.begin(), nations.end(), [](const Game::Systems::Nation& nation) {
        return nation.id == Game::Systems::NationID::IronSepulcher;
      });
  ASSERT_NE(it, nations.end());

  EXPECT_EQ(it->display_name, "The Iron Sepulcher");
  EXPECT_EQ(it->doctrine, "iron_sepulcher");
  ASSERT_TRUE(it->primary_building.has_value())
      << "the dead recruit at their shrines, which are barracks";
  EXPECT_FALSE(it->playable);
  EXPECT_FALSE(it->has_economy);
  EXPECT_EQ(it->ai_profile, "sepulcher_defense");
  EXPECT_FALSE(it->selectable_in_skirmish);
  ASSERT_EQ(it->available_troops.size(), 4U);
  auto const* dragon = it->get_troop(Game::Units::TroopType::IronDragon);
  ASSERT_NE(dragon, nullptr);
  EXPECT_EQ(dragon->max_squads, 1);
  EXPECT_NE(it->get_troop(Game::Units::TroopType::SkeletonSwordsman), nullptr);
  EXPECT_NE(it->get_troop(Game::Units::TroopType::SkeletonArcher), nullptr);
  EXPECT_NE(it->get_troop(Game::Units::TroopType::GravePriest), nullptr);
  ASSERT_TRUE(it->troop_variants.contains(Game::Units::TroopType::SkeletonArcher));
  ASSERT_TRUE(it->troop_variants.contains(Game::Units::TroopType::GravePriest));
  EXPECT_EQ(it->troop_variants.at(Game::Units::TroopType::SkeletonArcher).abilities,
            (std::vector<std::string>{"cursed_arrow_volley"}));
  EXPECT_EQ(it->troop_variants.at(Game::Units::TroopType::GravePriest).abilities,
            (std::vector<std::string>{"fireball"}));
}

TEST(NationLoader, IronSepulcherProfilesResolveUndeadRenderers) {
  auto const nations = Game::Systems::NationLoader::load_default_nations();
  ASSERT_FALSE(nations.empty());

  auto& registry = Game::Systems::NationRegistry::instance();
  registry.clear();
  registry.clear_player_assignments();
  for (const auto& nation : nations) {
    registry.register_nation(nation);
  }

  auto& profiles = Game::Systems::TroopProfileService::instance();
  profiles.clear();

  auto const skeleton_swordsman =
      profiles.get_profile(Game::Systems::NationID::IronSepulcher,
                           Game::Units::TroopType::SkeletonSwordsman);
  auto const skeleton_archer = profiles.get_profile(
      Game::Systems::NationID::IronSepulcher, Game::Units::TroopType::SkeletonArcher);
  auto const grave_priest = profiles.get_profile(Game::Systems::NationID::IronSepulcher,
                                                 Game::Units::TroopType::GravePriest);

  EXPECT_EQ(skeleton_swordsman.visuals.renderer_id,
            "troops/iron_sepulcher/skeleton_swordsman");
  EXPECT_EQ(skeleton_archer.visuals.renderer_id,
            "troops/iron_sepulcher/skeleton_archer");
  EXPECT_EQ(grave_priest.visuals.renderer_id, "troops/iron_sepulcher/grave_priest");
  EXPECT_TRUE(skeleton_archer.has_ability("cursed_arrow_volley"));
  EXPECT_TRUE(grave_priest.has_ability("fireball"));

  const auto dragon = profiles.get_profile(Game::Systems::NationID::IronSepulcher,
                                           Game::Units::TroopType::IronDragon);
  EXPECT_EQ(dragon.visuals.renderer_id, "troops/iron_sepulcher/iron_dragon");
  EXPECT_TRUE(dragon.has_ability("fireball"));
  EXPECT_EQ(dragon.individuals_per_unit, 1);
  EXPECT_TRUE(dragon.combat.can_ranged);
  EXPECT_FALSE(dragon.combat.can_melee);
}

TEST(NationLoader, CarthageAlliesRoundTripNationIds) {
  for (auto const& [text, id] :
       {std::pair{QStringLiteral("gauls"), Game::Systems::NationID::Gauls},
        std::pair{QStringLiteral("iberians"), Game::Systems::NationID::Iberians}}) {
    Game::Systems::NationID parsed{};
    EXPECT_TRUE(Game::Systems::try_parse_nation_id(text, parsed)) << text.toStdString();
    EXPECT_EQ(parsed, id);
    EXPECT_EQ(Game::Systems::nation_id_to_qstring(id), text);
  }
}

TEST(NationLoader, CarthageAlliesLoadAsSwordAndHorseRosters) {
  auto const nations = Game::Systems::NationLoader::load_default_nations();
  ASSERT_FALSE(nations.empty());

  for (auto const id :
       {Game::Systems::NationID::Gauls, Game::Systems::NationID::Iberians}) {
    auto const it = std::find_if(
        nations.begin(), nations.end(), [id](const Game::Systems::Nation& nation) {
          return nation.id == id;
        });
    ASSERT_NE(it, nations.end()) << Game::Systems::nation_id_to_string(id);

    EXPECT_EQ(it->doctrine, "carthage") << it->display_name;
    EXPECT_FALSE(it->primary_building.has_value()) << it->display_name;
    EXPECT_FALSE(it->playable) << it->display_name;
    EXPECT_FALSE(it->has_economy) << it->display_name;
    EXPECT_FALSE(it->selectable_in_skirmish) << it->display_name;
    ASSERT_EQ(it->available_troops.size(), 2U) << it->display_name;
    EXPECT_NE(it->get_troop(Game::Units::TroopType::Swordsman), nullptr);
    EXPECT_NE(it->get_troop(Game::Units::TroopType::MountedSwordsman), nullptr);
  }
}

TEST(NationLoader, CarthageAlliesResolveTheirOwnRenderers) {
  auto const nations = Game::Systems::NationLoader::load_default_nations();
  ASSERT_FALSE(nations.empty());

  auto& registry = Game::Systems::NationRegistry::instance();
  registry.clear();
  registry.clear_player_assignments();
  for (const auto& nation : nations) {
    registry.register_nation(nation);
  }

  auto& profiles = Game::Systems::TroopProfileService::instance();
  profiles.clear();

  struct Expected {
    Game::Systems::NationID nation;
    Game::Units::TroopType troop;
    const char* renderer;
  };
  for (auto const& expected : {Expected{Game::Systems::NationID::Gauls,
                                        Game::Units::TroopType::Swordsman,
                                        "troops/gauls/swordsman"},
                               Expected{Game::Systems::NationID::Gauls,
                                        Game::Units::TroopType::MountedSwordsman,
                                        "troops/gauls/horse_swordsman"},
                               Expected{Game::Systems::NationID::Iberians,
                                        Game::Units::TroopType::Swordsman,
                                        "troops/iberians/swordsman"},
                               Expected{Game::Systems::NationID::Iberians,
                                        Game::Units::TroopType::MountedSwordsman,
                                        "troops/iberians/horse_swordsman"}}) {
    auto const profile = profiles.get_profile(expected.nation, expected.troop);
    EXPECT_EQ(profile.visuals.renderer_id, expected.renderer);
    EXPECT_FALSE(profile.lore.history.empty()) << expected.renderer;
  }

  auto const carthage = profiles.get_profile(Game::Systems::NationID::Carthage,
                                             Game::Units::TroopType::Swordsman);
  auto const gauls = profiles.get_profile(Game::Systems::NationID::Gauls,
                                          Game::Units::TroopType::Swordsman);
  EXPECT_NE(gauls.display_name, carthage.display_name);
}

TEST(NationLoader, DefaultNationRemainsRomanRepublic) {
  auto& registry = Game::Systems::NationRegistry::instance();
  registry.clear();
  registry.clear_player_assignments();
  Game::Systems::initialize_default_content(registry);

  EXPECT_EQ(registry.default_nation_id(), Game::Systems::NationID::RomanRepublic);
}

} // namespace
