#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "core/component_combat.h"
#include "core/component_commander.h"
#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/event_manager.h"
#include "core/world.h"
#include "game/audio/cue_ids.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/commander_equipment.h"
#include "game/systems/commander_loot_system.h"
#include "game/systems/commander_market.h"
#include "game/systems/default_content.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "units/commander_weapon_catalog.h"
#include "units/factory.h"
#include "units/unit.h"

namespace {

using Engine::Core::CommanderComponent;
using Engine::Core::CommanderEquipmentComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Game::Systems::CommanderLootSystem;
using Game::Units::CommanderWeaponCatalog;
using Game::Units::WeaponFamily;
using Game::Units::WeaponTier;
namespace Equipment = Game::Systems::CommanderEquipment;
namespace Market = Game::Systems::CommanderMarket;

constexpr int k_player = 1;
constexpr int k_enemy = 2;

auto catalog() -> const CommanderWeaponCatalog& {
  return CommanderWeaponCatalog::instance();
}

TEST(CommanderWeaponCatalogTest, EveryFamilyHasDistinctWeaponsWithTradeOffs) {
  for (auto family : {WeaponFamily::Sword, WeaponFamily::Spear, WeaponFamily::Bow}) {
    const auto weapons = catalog().weapons_of(family);
    EXPECT_GE(weapons.size(), 5U) << Game::Units::weapon_family_key(family);
    std::set<WeaponTier> tiers;
    std::set<std::string> visuals;
    for (const auto* weapon : weapons) {
      tiers.insert(weapon->tier);
      visuals.insert(weapon->visual);
      EXPECT_FALSE(weapon->description.empty()) << weapon->id;
    }
    EXPECT_EQ(tiers.size(), 3U) << "every family reaches every tier";
    EXPECT_GE(visuals.size(), 4U)
        << "weapons of a family look different from each other";
  }
  // Within a family no two weapons share the same numbers: each is a choice,
  // not a reskin. (Each family's plain issue weapon is the yardstick at 1.0,
  // so the yardsticks of different families match by design.)
  std::map<WeaponFamily, std::set<std::tuple<float, float, float, float, float>>>
      profiles;
  for (const auto& weapon : catalog().weapons()) {
    const auto& stats = weapon.stats;
    EXPECT_TRUE(profiles[weapon.family]
                    .insert({stats.damage,
                             stats.reach + stats.range,
                             stats.speed,
                             stats.stamina,
                             stats.posture + stats.steadiness})
                    .second)
        << weapon.id << " has the same numbers as another weapon of its family";
  }
}

TEST(CommanderWeaponCatalogTest, EveryWeaponComesInFireIceAndPoison) {
  ASSERT_GE(catalog().enchantments().size(), 3U);
  for (const auto& weapon : catalog().weapons()) {
    for (const auto& enchantment : catalog().enchantments()) {
      const auto id = Game::Units::enchanted_weapon_id(weapon.id, enchantment.id);
      const auto* enchanted = catalog().find(id);
      ASSERT_NE(enchanted, nullptr) << id;
      EXPECT_EQ(enchanted->base_id, weapon.id);
      EXPECT_EQ(enchanted->family, weapon.family);
      EXPECT_EQ(enchanted->visual, weapon.visual + "+" + enchantment.id);
      EXPECT_NE(enchanted->stats.magic, Engine::Core::WeaponMagic::None) << id;
      EXPECT_GT(enchanted->stats.magic_duration, 0.0F) << id;
      EXPECT_NE(enchanted->full_name().find(weapon.name), std::string::npos)
          << "the enchanted name keeps the weapon's own";
    }
  }
}

TEST(CommanderWeaponCatalogTest, ShrineRollsFollowTheTableAndRepeatForTheSameSeed) {
  const auto table = Game::Units::k_shrine_loot_table;
  ASSERT_NE(catalog().loot_table(table), nullptr);
  std::map<WeaponTier, int> tiers;
  int enchanted = 0;
  constexpr int k_draws = 20000;
  for (int i = 0; i < k_draws; ++i) {
    const auto* weapon = catalog().roll_loot(table, 0x9E3779B97F4A7C15ULL * (i + 1));
    ASSERT_NE(weapon, nullptr);
    ++tiers[weapon->tier];
    enchanted += weapon->enchanted() ? 1 : 0;
  }
  for (auto tier : {WeaponTier::Ordinary, WeaponTier::Improved, WeaponTier::Rare}) {
    const float expected = catalog().tier_chance(table, tier);
    EXPECT_NEAR(static_cast<float>(tiers[tier]) / k_draws, expected, 0.02F)
        << Game::Units::weapon_tier_key(tier);
  }
  EXPECT_GE(catalog().tier_chance(table, WeaponTier::Rare), 0.15F)
      << "a rare weapon has to be a real prospect";
  EXPECT_NEAR(
      static_cast<float>(enchanted) / k_draws, catalog().enchant_chance(table), 0.02F);

  for (std::uint64_t seed : {1ULL, 77ULL, 123456789ULL}) {
    EXPECT_EQ(catalog().roll_loot(table, seed), catalog().roll_loot(table, seed));
  }
}

class CommanderEquipmentTest : public ::testing::Test {
protected:
  void SetUp() override {
    auto& owners = Game::Systems::OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(k_player, Game::Systems::OwnerType::Player, "Player");
    owners.set_owner_team(k_player, 1);
    owners.register_owner_with_id(k_enemy, Game::Systems::OwnerType::AI, "Enemy");
    owners.set_owner_team(k_enemy, 2);
    owners.set_local_player_id(k_player);

    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);

    Game::Map::MapDefinition map_definition;
    map_definition.grid.width = 48;
    map_definition.grid.height = 48;
    map_definition.grid.tile_size = 1.0F;
    Game::Map::TerrainService::instance().initialize(map_definition);
    Game::Systems::NavGrid::initialize(48, 48);

    factories = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*factories);
  }

  void TearDown() override {
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }

  auto spawn(Game::Units::SpawnType type,
             int owner,
             const QVector3D& position) -> Engine::Core::Entity* {
    Game::Units::SpawnParams params;
    params.position = position;
    params.player_id = owner;
    params.spawn_type = type;
    params.nation_id = owner == k_player ? Game::Systems::NationID::RomanRepublic
                                         : Game::Systems::NationID::Carthage;
    params.is_initial_spawn = true;
    auto unit = factories->create(type, world, params);
    return unit ? world.get_entity(unit->id()) : nullptr;
  }

  auto make_loot(std::uint64_t seed = 42) -> CommanderLootSystem {
    return CommanderLootSystem(CommanderLootSystem::Services{
        .owners = Game::Systems::OwnerRegistry::instance(), .match_seed = [seed]() {
          return seed;
        }});
  }

  void kill(Engine::Core::Entity& entity) {
    world.try_get<UnitComponent>(entity.get_id())->health = 0;
  }

  Engine::Core::World world;
  std::shared_ptr<Game::Units::UnitFactoryRegistry> factories;
};

TEST_F(CommanderEquipmentTest,
       CommandersStartWithTheirSignatureWeaponsAndFightAsBefore) {
  auto* consul = spawn(Game::Units::SpawnType::RomanVeteranConsul, k_player, {4, 0, 4});
  auto* archer =
      spawn(Game::Units::SpawnType::CarthageBowCommander, k_enemy, {9, 0, 9});
  ASSERT_NE(consul, nullptr);
  ASSERT_NE(archer, nullptr);
  const int consul_damage =
      world.try_get<Engine::Core::AttackComponent>(consul->get_id())->melee_damage;

  Equipment::ensure_loadouts(world);
  Equipment::apply_attack_stats(world);

  const auto* consul_kit = world.try_get<CommanderEquipmentComponent>(consul->get_id());
  ASSERT_NE(consul_kit, nullptr);
  EXPECT_TRUE(consul_kit->melee.filled());
  EXPECT_FALSE(consul_kit->ranged.filled()) << "a sword commander carries no bow";
  Engine::Core::EquippedWeaponEffect own_sword;
  own_sword.family = Engine::Core::CombatAttackFamily::Sword;
  EXPECT_EQ(consul_kit->melee.effect, own_sword)
      << "his own sword is the yardstick, so it changes none of the numbers";
  EXPECT_EQ(
      world.try_get<Engine::Core::AttackComponent>(consul->get_id())->melee_damage,
      consul_damage);

  const auto* archer_kit = world.try_get<CommanderEquipmentComponent>(archer->get_id());
  ASSERT_NE(archer_kit, nullptr);
  EXPECT_TRUE(archer_kit->melee.filled());
  EXPECT_TRUE(archer_kit->ranged.filled());
}

TEST_F(CommanderEquipmentTest, AnotherWeaponChangesTheNumbersAndTheLook) {
  auto* consul = spawn(Game::Units::SpawnType::RomanVeteranConsul, k_player, {4, 0, 4});
  ASSERT_NE(consul, nullptr);
  Equipment::ensure_loadouts(world);
  Equipment::apply_attack_stats(world);
  const auto* attack = world.try_get<Engine::Core::AttackComponent>(consul->get_id());
  const int before = attack->melee_damage;

  const auto* falcata = catalog().find("iberian_falcata+fire");
  ASSERT_NE(falcata, nullptr);
  const auto swap = Equipment::equip(*consul, *falcata, "test/falcata");
  EXPECT_TRUE(swap.equipped);
  EXPECT_FALSE(swap.previous_item.empty()) << "the sword he held goes back to the pack";

  Equipment::apply_attack_stats(world);
  const auto* kit = world.try_get<CommanderEquipmentComponent>(consul->get_id());
  EXPECT_EQ(kit->melee.visual, "sword_falcata+fire");
  EXPECT_EQ(kit->melee.effect.magic, Engine::Core::WeaponMagic::Fire);
  const int expected =
      std::max(1,
               static_cast<int>(
                   std::lround(static_cast<float>(before) * kit->melee.effect.damage)));
  EXPECT_EQ(attack->melee_damage, expected)
      << "the hand's damage is the profile times the weapon";
}

TEST_F(CommanderEquipmentTest, ASpearOutsideTheKitGoesWithoutTheMasteryBonus) {
  auto* consul = spawn(Game::Units::SpawnType::RomanVeteranConsul, k_player, {4, 0, 4});
  ASSERT_NE(consul, nullptr);
  const auto type = world.try_get<UnitComponent>(consul->get_id())->spawn_type;
  const auto* spear = catalog().default_for_family(WeaponFamily::Spear);
  ASSERT_NE(spear, nullptr);

  EXPECT_EQ(Equipment::favoured_family(type), WeaponFamily::Sword);
  EXPECT_FALSE(Equipment::is_trained_with(type, WeaponFamily::Spear));
  const auto effect = Equipment::effect_for("", type, *spear);
  EXPECT_NEAR(effect.damage, 1.0F / (1.0F + Equipment::k_favoured_weapon_bonus), 0.001F)
      << "the plain weapon of a foreign family shows the whole penalty";
  EXPECT_EQ(effect.family, Engine::Core::CombatAttackFamily::Spear);

  Equipment::ensure_loadouts(world);
  ASSERT_TRUE(Equipment::equip(*consul, *spear, "test/spear").equipped);
  EXPECT_EQ(Engine::Core::attack_family_of(
                *consul, type, Engine::Core::AttackComponent::CombatMode::Melee),
            Engine::Core::CombatAttackFamily::Spear)
      << "he fights the way the weapon in his hand does";
}

TEST_F(CommanderEquipmentTest, ABorrowedBowLetsASwordCommanderShoot) {
  auto* consul = spawn(Game::Units::SpawnType::RomanVeteranConsul, k_player, {4, 0, 4});
  ASSERT_NE(consul, nullptr);
  Equipment::ensure_loadouts(world);
  Equipment::apply_attack_stats(world);
  const auto* attack = world.try_get<Engine::Core::AttackComponent>(consul->get_id());
  ASSERT_FALSE(attack->can_ranged);

  const auto* bow = catalog().find("hasdrubal_war_bow");
  ASSERT_NE(bow, nullptr);
  ASSERT_TRUE(Equipment::equip(*consul, *bow, "test/bow").equipped);
  Equipment::apply_attack_stats(world);

  EXPECT_TRUE(attack->can_ranged);
  EXPECT_GT(attack->damage, 0);
  EXPECT_GT(attack->range, attack->melee_range);
  const auto* kit = world.try_get<CommanderEquipmentComponent>(consul->get_id());
  EXPECT_TRUE(kit->melee.filled()) << "the bow does not take the sword's place";
}

TEST_F(CommanderEquipmentTest, AFallenCommanderDropsTheVeryWeaponsHeHeldOnce) {
  auto loot = make_loot();
  auto* enemy =
      spawn(Game::Units::SpawnType::CarthageBowCommander, k_enemy, {10, 0, 10});
  ASSERT_NE(enemy, nullptr);
  Equipment::ensure_loadouts(world);
  const auto* kit = world.try_get<CommanderEquipmentComponent>(enemy->get_id());
  const std::string melee = kit->melee.item;
  const std::string ranged = kit->ranged.item;

  kill(*enemy);
  loot.update(&world, 0.1F);
  ASSERT_EQ(loot.drops().size(), 2U);
  std::set<std::string> dropped;
  for (const auto& drop : loot.drops()) {
    dropped.insert(drop.item);
    EXPECT_NE(drop.key.find("/commander/"), std::string::npos) << drop.key;
  }
  EXPECT_EQ(dropped, (std::set<std::string>{melee, ranged}));
  EXPECT_FALSE(
      world.try_get<CommanderEquipmentComponent>(enemy->get_id())->melee.filled());

  loot.update(&world, 0.1F);
  loot.update(&world, 0.1F);
  EXPECT_EQ(loot.drops().size(), 2U) << "a body gives up its weapons once";
}

TEST_F(CommanderEquipmentTest, TheRiddenCommanderTakesAWeaponOnlyWhenTold) {
  auto loot = make_loot();
  auto* enemy = spawn(Game::Units::SpawnType::RomanVeteranConsul, k_enemy, {10, 0, 10});
  auto* hero =
      spawn(Game::Units::SpawnType::RomanVeteranConsul, k_player, {10, 0, 10.5F});
  ASSERT_NE(enemy, nullptr);
  ASSERT_NE(hero, nullptr);
  Equipment::ensure_loadouts(world);
  world.try_get<CommanderComponent>(hero->get_id())->fpv_controlled = true;

  kill(*enemy);
  loot.update(&world, 0.1F);
  ASSERT_EQ(loot.drops().size(), 1U);
  loot.update(&world, 1.0F);
  EXPECT_EQ(loot.drops().size(), 1U) << "standing on it is not taking it";
  EXPECT_TRUE(loot.bag(k_player).empty());

  std::vector<std::string> cues;
  Engine::Core::ScopedEventSubscription<Engine::Core::AudioCueEvent> const listener(
      [&cues](const Engine::Core::AudioCueEvent& event) {
        cues.push_back(event.cue_id);
      });
  EXPECT_EQ(loot.take(world, *hero, ""), CommanderLootSystem::TakeOutcome::Taken);
  EXPECT_NE(std::find(cues.begin(), cues.end(), Game::Audio::Cue::k_loot_weapon_taken),
            cues.end())
      << "taking a weapon plays its sound";
  EXPECT_TRUE(loot.drops().empty());
  ASSERT_EQ(loot.bag(k_player).size(), 1U);
  EXPECT_EQ(loot.take(world, *hero, ""),
            CommanderLootSystem::TakeOutcome::NothingInReach);

  // The weapon is drawn flying from where it lay into his hand.
  loot.update(&world, 0.05F);
  auto const& pickups = world.render_effects_frame().weapon_pickups;
  ASSERT_EQ(pickups.size(), 1U);
  EXPECT_FALSE(pickups.front().visual.empty())
      << "the flight knows which weapon to draw";
  EXPECT_GT(pickups.front().progress, 0.0F);
  EXPECT_LT(pickups.front().progress, 0.2F);
}

TEST_F(CommanderEquipmentTest, ACommanderOutOfReachOrWithAFullPackCannotTake) {
  auto loot = make_loot();
  auto* enemy = spawn(Game::Units::SpawnType::RomanVeteranConsul, k_enemy, {10, 0, 10});
  auto* hero = spawn(Game::Units::SpawnType::RomanVeteranConsul, k_player, {30, 0, 30});
  ASSERT_NE(enemy, nullptr);
  ASSERT_NE(hero, nullptr);
  Equipment::ensure_loadouts(world);
  world.try_get<CommanderComponent>(hero->get_id())->fpv_controlled = true;
  kill(*enemy);
  loot.update(&world, 0.1F);
  EXPECT_EQ(loot.take(world, *hero, ""),
            CommanderLootSystem::TakeOutcome::NothingInReach);

  auto* transform = world.try_get<TransformComponent>(hero->get_id());
  transform->position.x = 10.0F;
  transform->position.z = 10.5F;
  for (int i = 0; i < catalog().bag_capacity(); ++i) {
    ASSERT_TRUE(
        loot.grant(world, k_player, "hasta", "test/filler/" + std::to_string(i)));
  }
  EXPECT_TRUE(loot.bag_is_full(k_player));
  EXPECT_EQ(loot.take(world, *hero, ""), CommanderLootSystem::TakeOutcome::PackFull);
  EXPECT_EQ(loot.drops().size(), 1U) << "a refused weapon stays where it lies";
}

TEST_F(CommanderEquipmentTest, AnAiCommanderWaitsBeforeTakingAndDrawsABetterWeapon) {
  auto loot = make_loot();
  auto* fallen =
      spawn(Game::Units::SpawnType::CarthageSwordCommander, k_player, {10, 0, 10});
  auto* rival =
      spawn(Game::Units::SpawnType::RomanVeteranConsul, k_enemy, {10, 0, 10.5F});
  ASSERT_NE(fallen, nullptr);
  ASSERT_NE(rival, nullptr);
  Equipment::ensure_loadouts(world);
  kill(*fallen);
  loot.update(&world, 0.1F);
  ASSERT_EQ(loot.drops().size(), 1U);
  loot.update(&world, Game::Systems::k_loot_ai_patience_seconds * 0.5F);
  EXPECT_EQ(loot.drops().size(), 1U) << "the AI leaves the player a moment to claim it";
  loot.update(&world, Game::Systems::k_loot_ai_patience_seconds);
  EXPECT_TRUE(loot.drops().empty());
}

TEST_F(CommanderEquipmentTest, AShrineGivesItsWeaponOnceAndTheSameOneAfterAReload) {
  auto loot = make_loot(9001);
  const auto* first =
      loot.award_shrine_loot(world, "zone_a", QVector3D(12, 0, 12), k_player);
  ASSERT_NE(first, nullptr);
  EXPECT_EQ(loot.award_shrine_loot(world, "zone_a", QVector3D(12, 0, 12), k_player),
            nullptr)
      << "a broken shrine is asked once";
  EXPECT_EQ(loot.drops().size(), 1U);
  EXPECT_EQ(loot.shrine_loot("zone_a"), first)
      << "the weapon is a function of the seed";

  const QJsonObject saved = loot.serialize_state();
  auto restored = make_loot(9001);
  restored.restore_state(
      &world, QJsonDocument::fromJson(QJsonDocument(saved).toJson()).object());
  ASSERT_EQ(restored.drops().size(), 1U);
  EXPECT_EQ(restored.drops().front().item, first->id);
  EXPECT_EQ(restored.award_shrine_loot(world, "zone_a", QVector3D(12, 0, 12), k_player),
            nullptr)
      << "a reload does not let the shrine give again";
}

TEST_F(CommanderEquipmentTest, EquippingFromThePackSwapsAndKeepsEveryKeyInOnePlace) {
  auto loot = make_loot();
  auto* hero = spawn(Game::Units::SpawnType::RomanVeteranConsul, k_player, {4, 0, 4});
  ASSERT_NE(hero, nullptr);
  Equipment::ensure_loadouts(world);
  const std::string held_key =
      world.try_get<CommanderEquipmentComponent>(hero->get_id())->melee.key;
  ASSERT_TRUE(loot.grant(world, k_player, "barcid_war_sword+ice", "test/ice"));

  EXPECT_EQ(loot.equip(world, *hero, "test/ice"),
            CommanderLootSystem::EquipOutcome::Equipped);
  const auto* kit = world.try_get<CommanderEquipmentComponent>(hero->get_id());
  EXPECT_EQ(kit->melee.key, "test/ice");
  ASSERT_EQ(loot.bag(k_player).size(), 1U);
  EXPECT_EQ(loot.bag(k_player).front().key, held_key)
      << "the old sword takes its place";
  EXPECT_FALSE(loot.grant(world, k_player, "barcid_war_sword+ice", "test/ice"))
      << "a key already in a hand cannot be handed out again";

  ASSERT_TRUE(loot.grant(world, k_player, "punic_horn_bow", "test/bow"));
  EXPECT_TRUE(loot.discard(world, *hero, "test/bow"));
  EXPECT_EQ(loot.drops().size(), 1U);
}

TEST_F(CommanderEquipmentTest, ADroppedWeaponStaysDroppedUntilTakenAgain) {
  auto loot = make_loot();
  auto* hero = spawn(Game::Units::SpawnType::RomanVeteranConsul, k_player, {4, 0, 4});
  ASSERT_NE(hero, nullptr);
  Equipment::ensure_loadouts(world);
  ASSERT_TRUE(loot.grant(world, k_player, "punic_horn_bow", "test/bow"));
  ASSERT_TRUE(loot.discard(world, *hero, "test/bow"));
  EXPECT_TRUE(loot.discarded_keys().contains("test/bow"));

  const QJsonObject saved = loot.serialize_state();
  auto restored = make_loot();
  restored.restore_state(
      &world, QJsonDocument::fromJson(QJsonDocument(saved).toJson()).object());
  EXPECT_TRUE(restored.discarded_keys().contains("test/bow"))
      << "a reload does not hand the armoury back a weapon thrown away";
}

class CommanderMarketTest : public ::testing::Test {
protected:
  void SetUp() override {
    world.add_system(std::make_unique<CommanderLootSystem>(
        CommanderLootSystem::Services{.owners = session.owners(), .match_seed = {}}));
    loot = world.get_system<CommanderLootSystem>();
    session.economy().set(k_player, Game::Systems::ResourceType::Gold, 600);

    hero = world.create_entity();
    auto* buyer = hero->add_component<UnitComponent>();
    buyer->owner_id = k_player;
    buyer->spawn_type = Game::Units::SpawnType::RomanVeteranConsul;
    hero->add_component<TransformComponent>();
    hero->add_component<CommanderComponent>()->fpv_controlled = true;

    stall = world.create_entity();
    auto* seller = stall->add_component<UnitComponent>();
    seller->owner_id = k_player;
    seller->spawn_type = Game::Units::SpawnType::Marketplace;
    stall->add_component<Engine::Core::BuildingComponent>();
    stall->add_component<TransformComponent>(6.0F, 0.0F, 0.0F);
  }

  Game::Session::SessionContext session;
  Game::Session::ScopedSession active{session};
  Engine::Core::World& world = session.world();
  Engine::Core::Entity* hero = nullptr;
  Engine::Core::Entity* stall = nullptr;
  CommanderLootSystem* loot = nullptr;
};

TEST_F(CommanderMarketTest, TakeAndPromptPreferAnAvailableDropOverAReservedOne) {
  const QJsonArray drops{
      QJsonObject{{"id", 1}, {"item", "hasta"}, {"key", "free"}, {"x", 1.0}},
      QJsonObject{{"id", 2},
                  {"item", "gallic_gaesum"},
                  {"key", "kept"},
                  {"x", 0.1},
                  {"reserved_owner", k_enemy},
                  {"reserved_remaining", 5.0}}};
  loot->restore_state(&world, QJsonObject{{"drops", drops}});
  const auto* prompt = loot->nearest_drop({}, 6.0F, k_player);
  ASSERT_NE(prompt, nullptr);
  EXPECT_EQ(prompt->key, "free");
  EXPECT_EQ(loot->take(world, *hero, "kept"), CommanderLootSystem::TakeOutcome::Kept);
  EXPECT_EQ(loot->take(world, *hero, ""), CommanderLootSystem::TakeOutcome::Taken);
  ASSERT_EQ(loot->bag(k_player).size(), 1U);
  EXPECT_EQ(loot->bag(k_player).front().key, "free");
  EXPECT_EQ(loot->take(world, *hero, ""), CommanderLootSystem::TakeOutcome::Kept);
  loot->update(&world, 5.1F);
  EXPECT_EQ(loot->take(world, *hero, ""), CommanderLootSystem::TakeOutcome::Taken);
}

TEST_F(CommanderMarketTest, LeavingDirectControlDoesNotUndoADrop) {
  ASSERT_TRUE(Market::buy(world, *hero, "cretan_composite_bow"));
  const auto key = loot->bag(k_player).front().key;
  ASSERT_TRUE(loot->discard(world, *hero, key));
  loot->update(&world, 0.1F);
  hero->get_component<CommanderComponent>()->fpv_controlled = false;
  loot->update(&world, 0.1F);
  EXPECT_TRUE(loot->bag(k_player).empty());
  ASSERT_EQ(loot->drops().size(), 1U);
  hero->get_component<CommanderComponent>()->fpv_controlled = true;
  EXPECT_FALSE(Market::buy(world, *hero, "gallic_gaesum"));
  EXPECT_EQ(loot->take(world, *hero, key), CommanderLootSystem::TakeOutcome::Taken);
}

TEST_F(CommanderMarketTest, AWeaponCostsGoldOnceEvenAfterReloadAndEquip) {
  const auto market = Market::nearest(world, hero->get_id(), Market::Detail::Trade);
  ASSERT_TRUE(market);
  const auto& stock = market->offers;
  ASSERT_EQ(stock.size(), 6U);
  const auto offer = stock.front();
  ASSERT_TRUE(offer.available);
  ASSERT_TRUE(Market::buy(world, *hero, offer.item));
  EXPECT_EQ(session.economy().get(k_player, Game::Systems::ResourceType::Gold),
            600 - offer.price);
  ASSERT_EQ(loot->bag(k_player).size(), 1U);
  EXPECT_EQ(loot->bag(k_player).front().item, offer.item);

  const auto saved = loot->serialize_state();
  loot->restore_state(&world, saved);
  ASSERT_EQ(loot->bag(k_player).size(), 1U);
  EXPECT_FALSE(Market::buy(world, *hero, offer.item));
  const auto key = loot->bag(k_player).front().key;
  ASSERT_EQ(loot->equip(world, *hero, key),
            CommanderLootSystem::EquipOutcome::Equipped);
  EXPECT_FALSE(Market::buy(world, *hero, offer.item));
  const auto reopened = Market::nearest(world, hero->get_id(), Market::Detail::Trade);
  ASSERT_TRUE(reopened);
  const auto& updated = reopened->offers;
  ASSERT_EQ(updated.size(), stock.size());
  EXPECT_TRUE(updated.front().owned);
  EXPECT_FALSE(updated.front().available);
  EXPECT_EQ(session.economy().get(k_player, Game::Systems::ResourceType::Gold),
            600 - offer.price);
}

TEST_F(CommanderMarketTest, TradeRechecksTheStallAndBuyerWhenTheOrderArrives) {
  const auto id = hero->get_id();
  const auto market = Market::nearest(world, id);
  ASSERT_TRUE(market);
  EXPECT_TRUE(market->in_reach);
  EXPECT_FALSE(market->carthaginian);
  EXPECT_TRUE(market->offers.empty());
  EXPECT_FALSE(Market::buy(world, *hero, "iberian_falcata"));
  auto* seller = stall->get_component<UnitComponent>();
  seller->nation_id = Game::Systems::NationID::Carthage;
  const auto punic = Market::nearest(world, id, Market::Detail::Trade);
  ASSERT_TRUE(punic);
  ASSERT_EQ(punic->offers.size(), 6U);
  EXPECT_FALSE(Market::buy(world, *hero, "iberian_falcata+fire"));
  auto* position = hero->get_component<TransformComponent>();
  position->position.x = -0.1F;
  const auto distant = Market::nearest(world, id, Market::Detail::Trade);
  ASSERT_TRUE(distant);
  EXPECT_FALSE(distant->in_reach);
  EXPECT_TRUE(distant->offers.empty());
  EXPECT_FALSE(Market::buy(world, *hero, "iberian_falcata"));
  position->position.x = 0.0F;
  seller->owner_id = k_enemy;
  EXPECT_FALSE(Market::nearest(world, id));
  seller->owner_id = k_player;
  stall->add_component<Engine::Core::DismantleSiteComponent>();
  EXPECT_FALSE(Market::nearest(world, id));
  stall->remove_component<Engine::Core::DismantleSiteComponent>();
  seller->health = 0;
  EXPECT_FALSE(Market::nearest(world, id));
  seller->health = 100;
  hero->get_component<UnitComponent>()->health = 0;
  EXPECT_FALSE(Market::buy(world, *hero, "iberian_falcata"));
  hero->get_component<UnitComponent>()->health = 100;
  hero->get_component<CommanderComponent>()->fpv_controlled = false;
  EXPECT_FALSE(Market::buy(world, *hero, "iberian_falcata"));
  hero->get_component<CommanderComponent>()->fpv_controlled = true;
  EXPECT_EQ(session.economy().get(k_player, Game::Systems::ResourceType::Gold), 600);
  ASSERT_TRUE(loot->bag(k_player).empty());
  EXPECT_TRUE(Market::buy(world, *hero, "iberian_falcata"));
}

TEST_F(CommanderMarketTest, ADressingHealsOnlyAHurtManAndIsAlwaysInStock) {
  auto* body = hero->get_component<UnitComponent>();
  body->max_health = 200;
  body->health = 200;
  auto const gold = [this] {
    return session.economy().get(k_player, Game::Systems::ResourceType::Gold);
  };
  EXPECT_FALSE(Market::buy(world, *hero, "field_dressing"));
  EXPECT_EQ(gold(), 600) << "a whole man paid for a bandage";
  body->health = 20;
  EXPECT_TRUE(Market::buy(world, *hero, "field_dressing"));
  EXPECT_EQ(body->health, 120);
  EXPECT_TRUE(Market::buy(world, *hero, "field_dressing"));
  EXPECT_EQ(body->health, 200);
  EXPECT_EQ(gold(), 520);
}

TEST_F(CommanderMarketTest, ARimAndACloakAreFittedOnceEvenAfterALoad) {
  auto* commander = hero->get_component<CommanderComponent>();
  auto* stamina =
      Engine::Core::get_or_add_component<Engine::Core::StaminaComponent>(*hero);
  float const posture = commander->posture_max;
  float const breath = stamina->max_stamina;
  EXPECT_TRUE(Market::buy(world, *hero, "shield_rim"));
  EXPECT_TRUE(Market::buy(world, *hero, "wool_cloak"));
  EXPECT_FLOAT_EQ(commander->posture_max, posture * 1.25F);
  EXPECT_FLOAT_EQ(stamina->max_stamina, breath * 1.25F);
  EXPECT_TRUE(loot->bag(k_player).empty()) << "neither goes into the pack";
  loot->restore_state(&world, loot->serialize_state());
  EXPECT_FALSE(Market::buy(world, *hero, "shield_rim"));
  EXPECT_FALSE(Market::buy(world, *hero, "wool_cloak"));
  EXPECT_FLOAT_EQ(commander->posture_max, posture * 1.25F);
}

TEST_F(CommanderMarketTest, AStreetOfStallsHasMoreThanOneKeeper) {
  auto const here = Market::nearest(world, hero->get_id());
  ASSERT_TRUE(here);
  EXPECT_EQ(Market::nearest(world, hero->get_id())->keeper, here->keeper)
      << "a stall changed hands between two looks at it";

  // Walk a row of shops the width of a portico apart.
  std::set<std::uint32_t> faces;
  auto* place = stall->get_component<TransformComponent>();
  for (int shop = 0; shop < 12; ++shop) {
    place->position.x = 6.0F + (7.8F * static_cast<float>(shop));
    hero->get_component<TransformComponent>()->position.x = place->position.x;
    faces.insert(Market::nearest(world, hero->get_id())->keeper % 5U);
  }
  EXPECT_GE(faces.size(), 4U) << "the same shopkeeper stood behind every counter";
}

TEST_F(CommanderMarketTest, AShopServesBeforeItsFrontAndNotThroughItsWall) {
  stall->get_component<Engine::Core::BuildingComponent>()->visual_style = "portico";
  auto const served_at = [&](float z) {
    hero->get_component<TransformComponent>()->position = {6.0F, 0.0F, z};
    return Market::nearest(world, hero->get_id())->in_reach;
  };
  EXPECT_TRUE(served_at(3.0F));
  EXPECT_FALSE(served_at(6.0F)) << "nobody trades from across the street";
  EXPECT_FALSE(served_at(-1.5F)) << "he was served through the wall of the shop";

  // Turned about, the same shop serves the other street.
  stall->get_component<TransformComponent>()->rotation.y = 180.0F;
  EXPECT_TRUE(served_at(-3.0F));
  EXPECT_FALSE(served_at(1.5F));
}

TEST_F(CommanderMarketTest, TheShopThatServesHimComesBeforeTheNearerBackOfAnother) {
  stall->get_component<Engine::Core::BuildingComponent>()->visual_style = "portico";
  auto* next_street = world.create_entity();
  auto* seller = next_street->add_component<UnitComponent>();
  seller->owner_id = k_player;
  seller->spawn_type = Game::Units::SpawnType::Marketplace;
  next_street->add_component<Engine::Core::BuildingComponent>()->visual_style =
      "portico";
  next_street->add_component<TransformComponent>(6.0F, 0.0F, 4.0F);

  hero->get_component<TransformComponent>()->position = {6.0F, 0.0F, 3.4F};
  auto const market = Market::nearest(world, hero->get_id());
  ASSERT_TRUE(market);
  EXPECT_EQ(market->id, stall->get_id());
  EXPECT_TRUE(market->in_reach);
}

TEST_F(CommanderMarketTest, CivicLotsAndLandmarksSellNothing) {
  ASSERT_TRUE(Market::nearest(world, hero->get_id()));
  for (const char* lot : {"fountain",
                          "dock",
                          "stable",
                          "curia_julia",
                          "pantheon",
                          "trajan_column",
                          "triumphal_arch",
                          "byrsa_palace",
                          "colosseum",
                          "colosseum_turn_left"}) {
    stall->get_component<Engine::Core::BuildingComponent>()->visual_style = lot;
    EXPECT_FALSE(Market::nearest(world, hero->get_id()))
        << "the commander was offered a trade at a " << lot;
  }
  stall->get_component<Engine::Core::BuildingComponent>()->visual_style = "stalls";
  EXPECT_TRUE(Market::nearest(world, hero->get_id()));
}

TEST_F(CommanderMarketTest, NeitherAShortPurseNorAFullPackSpendsGold) {
  const auto market = Market::nearest(world, hero->get_id(), Market::Detail::Trade);
  ASSERT_TRUE(market);
  const auto& stock = market->offers;
  ASSERT_FALSE(stock.empty());
  const auto offer = stock.front();
  session.economy().set(k_player, Game::Systems::ResourceType::Gold, offer.price - 1);
  EXPECT_FALSE(Market::buy(world, *hero, offer.item));
  EXPECT_EQ(session.economy().get(k_player, Game::Systems::ResourceType::Gold),
            offer.price - 1);
  ASSERT_TRUE(loot->bag(k_player).empty());
  session.economy().set(k_player, Game::Systems::ResourceType::Gold, offer.price);
  for (int i = 0; i < catalog().bag_capacity(); ++i) {
    ASSERT_TRUE(loot->grant(world, k_player, "hasta", "filler/" + std::to_string(i)));
  }
  EXPECT_FALSE(Market::buy(world, *hero, offer.item));
  EXPECT_EQ(session.economy().get(k_player, Game::Systems::ResourceType::Gold),
            offer.price);
}

} // namespace
