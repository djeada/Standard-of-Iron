#include <algorithm>
#include <array>
#include <string>
#include <vector>

#include "core/event_manager.h"
#include "game/core/nav_profile.h"
#include "game/systems/combat_system/attack_chase.h"
#include "game/systems/combat_system/attack_processor.h"
#include "game/systems/combat_system/combat_action_processor.h"
#include "game/systems/combat_system/combat_hit_resolver.h"
#include "game/systems/combat_system/combat_utils.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/projectile_system.h"
#include "game/systems/runtime_system_registry.h"
#include "tests/systems/melee_engagement/fixture.h"

namespace TestSupport::Melee {

struct DuelCase {
  Game::Units::SpawnType attacker;
  Game::Units::SpawnType defender;
  const char* name;
};

class MeleeDuelDistanceTest : public MeleeEngagementTest,
                              public ::testing::WithParamInterface<DuelCase> {};

struct MixedMeleeCase {
  Game::Units::SpawnType opponent;
  bool formation;
  bool reciprocal_order;
  const char* name;
};

class MixedMeleeEngagementTest : public MeleeEngagementTest,
                                 public ::testing::WithParamInterface<MixedMeleeCase> {
};

struct BareHandedCase {
  Game::Units::SpawnType defender;
  const char* name;
};

class BareHandedMeleeTest : public MeleeEngagementTest,
                            public ::testing::WithParamInterface<BareHandedCase> {};

auto sanitized_case_name(const char* name) -> std::string {
  std::string sanitized(name);
  for (char& character : sanitized) {
    if (character == ' ') {
      character = '_';
    }
  }
  return sanitized;
}

TEST_P(MixedMeleeEngagementTest, BothSidesKeepFightingAfterClosing) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);
  auto* swordsmen = GetParam().formation
                        ? spawn_formation(world,
                                          Game::Units::SpawnType::Swordsman,
                                          1,
                                          {-6.0F, 0.0F, 0.0F},
                                          Game::Systems::NationID::RomanRepublic)
                        : spawn(world,
                                Game::Units::SpawnType::Swordsman,
                                1,
                                {-6.0F, 0.0F, 0.0F},
                                Game::Systems::NationID::RomanRepublic);
  auto* opponent = spawn(world,
                         GetParam().opponent,
                         2,
                         {6.0F, 0.0F, 0.0F},
                         Game::Systems::NationID::Carthage);
  ASSERT_NE(swordsmen, nullptr);
  ASSERT_NE(opponent, nullptr);
  for (auto* fighter : {swordsmen, opponent}) {
    auto* unit = fighter->get_component<UnitComponent>();
    unit->health = unit->max_health = 100000;
  }
  order_attack(*swordsmen, *opponent);
  if (GetParam().reciprocal_order) {
    order_attack(*opponent, *swordsmen);
  }

  for (int tick = 0; tick < 200; ++tick) {
    world.update(0.05F);
  }
  // Ten seconds a window. A commander ringed by a squad lands a blow every few
  // seconds, not every second: measured over sixty five-second windows he went
  // without one in three to six of them, so a five-second window passed or
  // failed on which three the run happened to sample.
  for (int window = 0; window < 3; ++window) {
    // Promotion can raise a fighter's HP while it is taking hits.
    bool swordsmen_hit = false;
    bool opponent_hit = false;
    const Engine::Core::ScopedEventSubscription<Engine::Core::CombatHitEvent> hits(
        [&](const Engine::Core::CombatHitEvent& event) {
          swordsmen_hit |= event.target_id == swordsmen->get_id() && event.damage > 0;
          opponent_hit |= event.target_id == opponent->get_id() && event.damage > 0;
        });
    bool swordsmen_attacked = false;
    bool opponent_attacked = false;
    for (int tick = 0; tick < 200; ++tick) {
      world.update(0.05F);
      auto const* swordsmen_pose =
          swordsmen->get_component<CreaturePresentationComponent>();
      auto const* opponent_pose =
          opponent->get_component<CreaturePresentationComponent>();
      swordsmen_attacked |= swordsmen_pose != nullptr && swordsmen_pose->is_attacking;
      opponent_attacked |= opponent_pose != nullptr && opponent_pose->is_attacking;
    }
    SCOPED_TRACE(::testing::Message() << "window " << window << ", separation "
                                      << separation(*swordsmen, *opponent));
    EXPECT_TRUE(swordsmen_hit);
    EXPECT_TRUE(opponent_hit);
    EXPECT_TRUE(swordsmen_attacked);
    EXPECT_TRUE(opponent_attacked);
  }
}

INSTANTIATE_TEST_SUITE_P(
    Matchups,
    MixedMeleeEngagementTest,
    ::testing::Values(
        MixedMeleeCase{Game::Units::SpawnType::Elephant,
                       false,
                       false,
                       "swordsman_attacks_elephant"},
        MixedMeleeCase{
            Game::Units::SpawnType::Elephant, false, true, "swordsman_duels_elephant"},
        MixedMeleeCase{
            Game::Units::SpawnType::Elephant, true, false, "squad_attacks_elephant"},
        MixedMeleeCase{
            Game::Units::SpawnType::Elephant, true, true, "squad_duels_elephant"},
        MixedMeleeCase{Game::Units::SpawnType::CarthageSwordCommander,
                       false,
                       false,
                       "swordsman_attacks_commander"},
        MixedMeleeCase{Game::Units::SpawnType::CarthageSwordCommander,
                       false,
                       true,
                       "swordsman_duels_commander"},
        MixedMeleeCase{Game::Units::SpawnType::CarthageSwordCommander,
                       true,
                       false,
                       "squad_attacks_commander"},
        MixedMeleeCase{Game::Units::SpawnType::CarthageSwordCommander,
                       true,
                       true,
                       "squad_duels_commander"}),
    [](const testing::TestParamInfo<MixedMeleeCase>& info) { return info.param.name; });

TEST_F(MeleeEngagementTest, SwordsmanReachesAnElephantWithoutWaitingForItsAttack) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);
  auto* swordsman = spawn(world,
                          Game::Units::SpawnType::Swordsman,
                          1,
                          {-6.0F, 0.0F, 0.0F},
                          Game::Systems::NationID::RomanRepublic);
  auto* elephant = spawn(world,
                         Game::Units::SpawnType::Elephant,
                         2,
                         {6.0F, 0.0F, 0.0F},
                         Game::Systems::NationID::Carthage);
  ASSERT_NE(swordsman, nullptr);
  ASSERT_NE(elephant, nullptr);
  elephant->add_component<Engine::Core::HoldModeComponent>()->active = true;
  auto* elephant_attack = elephant->get_component<AttackComponent>();
  elephant_attack->melee_cooldown = 10000.0F;
  elephant_attack->time_since_last = 0.0F;
  auto* elephant_unit = elephant->get_component<UnitComponent>();
  elephant_unit->health = elephant_unit->max_health = 100000;
  order_attack(*swordsman, *elephant);
  for (int tick = 0; tick < 300; ++tick) {
    world.update(0.05F);
  }
  EXPECT_LT(elephant_unit->health, elephant_unit->max_health)
      << "the swordsman stopped " << separation(*swordsman, *elephant)
      << " metres away and waited for the elephant to initiate contact";
}

TEST_P(MeleeDuelDistanceTest, DuellistsCloseToWeaponContactBeforeSwinging) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* attacker = spawn(world,
                         GetParam().attacker,
                         1,
                         QVector3D(-5.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::RomanRepublic);
  auto* defender = spawn(world,
                         GetParam().defender,
                         2,
                         QVector3D(0.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::Carthage);
  ASSERT_NE(attacker, nullptr);
  ASSERT_NE(defender, nullptr);

  auto* attacker_unit = attacker->get_component<UnitComponent>();
  auto* defender_unit = defender->get_component<UnitComponent>();
  ASSERT_NE(attacker_unit, nullptr);
  ASSERT_NE(defender_unit, nullptr);

  attacker_unit->health = attacker_unit->max_health = 100000;
  defender_unit->health = defender_unit->max_health = 100000;

  order_attack(*attacker, *defender);

  float closest = 1000.0F;
  bool struck = false;
  for (int tick = 0; tick < 300; ++tick) {
    world.update(0.05F);
    closest = std::min(closest, separation(*attacker, *defender));
    const auto* presentation = attacker->get_component<CreaturePresentationComponent>();
    struck = struck || (presentation != nullptr && presentation->is_attacking);
  }

  const float settled = separation(*attacker, *defender);
  const float allowed = strike_distance(*attacker, *defender);

  EXPECT_TRUE(struck) << GetParam().name << " never threw a blow (settled at "
                      << settled << ", reach " << allowed << ", closest " << closest
                      << ")";
  EXPECT_LE(settled, allowed + 0.15F) << GetParam().name << " stopped at " << settled
                                      << " but only reaches " << allowed;
  EXPECT_GE(closest, 0.4F) << GetParam().name << " walked through its enemy";
}

INSTANTIATE_TEST_SUITE_P(
    Matchups,
    MeleeDuelDistanceTest,
    ::testing::Values(DuelCase{Game::Units::SpawnType::Swordsman,
                               Game::Units::SpawnType::GravePriest,
                               "swordsman vs caster"},
                      DuelCase{Game::Units::SpawnType::Swordsman,
                               Game::Units::SpawnType::Swordsman,
                               "swordsman duel"},
                      DuelCase{Game::Units::SpawnType::Spearman,
                               Game::Units::SpawnType::Swordsman,
                               "spearman vs swordsman"},
                      DuelCase{Game::Units::SpawnType::RomanVeteranConsul,
                               Game::Units::SpawnType::CarthageSwordCommander,
                               "commander duel"},
                      DuelCase{Game::Units::SpawnType::CarthageSpearCommander,
                               Game::Units::SpawnType::RomanFieldCommander,
                               "spear commander vs bow commander"}),
    [](const testing::TestParamInfo<DuelCase>& info) {
      return sanitized_case_name(info.param.name);
    });

TEST_P(BareHandedMeleeTest, NonCombatantsFightOnceLockedInMelee) {
  Engine::Core::World world;
  Game::Systems::register_runtime_systems(world);

  auto* swordsman = spawn(world,
                          Game::Units::SpawnType::Swordsman,
                          1,
                          QVector3D(-2.0F, 0.0F, 0.0F),
                          Game::Systems::NationID::RomanRepublic);
  auto* defender = spawn(world,
                         GetParam().defender,
                         2,
                         QVector3D(0.0F, 0.0F, 0.0F),
                         Game::Systems::NationID::IronSepulcher);
  ASSERT_NE(swordsman, nullptr);
  ASSERT_NE(defender, nullptr);

  auto* swordsman_unit = swordsman->get_component<UnitComponent>();
  auto* defender_unit = defender->get_component<UnitComponent>();
  ASSERT_NE(swordsman_unit, nullptr);
  ASSERT_NE(defender_unit, nullptr);

  swordsman_unit->health = swordsman_unit->max_health = 100000;
  defender_unit->health = defender_unit->max_health = 100000;

  order_attack(*swordsman, *defender);

  bool locked = false;
  bool swung = false;
  bool channelled_while_locked = false;
  for (int tick = 0; tick < 400; ++tick) {
    world.update(0.05F);
    const auto* attack = defender->get_component<AttackComponent>();
    const auto* presentation = defender->get_component<CreaturePresentationComponent>();
    if (attack == nullptr || !attack->in_melee_lock) {
      continue;
    }
    locked = true;
    if (presentation != nullptr) {
      swung = swung || (presentation->is_attacking && presentation->is_melee);
      channelled_while_locked = channelled_while_locked || presentation->is_healing ||
                                presentation->is_constructing;
    }
  }

  EXPECT_TRUE(locked) << GetParam().name << " was never dragged into the melee";
  EXPECT_TRUE(swung) << GetParam().name
                     << " stood there instead of fighting bare-handed";
  EXPECT_FALSE(channelled_while_locked)
      << GetParam().name << " kept channelling while an enemy was on top of it";
  EXPECT_LT(swordsman_unit->health, swordsman_unit->max_health)
      << GetParam().name << " never landed a blow of its own";
}

INSTANTIATE_TEST_SUITE_P(
    Noncombatants,
    BareHandedMeleeTest,
    ::testing::Values(BareHandedCase{Game::Units::SpawnType::GravePriest, "caster"},
                      BareHandedCase{Game::Units::SpawnType::Archer, "archer"},
                      BareHandedCase{Game::Units::SpawnType::Healer, "healer"},
                      BareHandedCase{Game::Units::SpawnType::Civilian, "civilian"},
                      BareHandedCase{Game::Units::SpawnType::Builder, "builder"}),
    [](const testing::TestParamInfo<BareHandedCase>& info) {
      return sanitized_case_name(info.param.name);
    });

} // namespace TestSupport::Melee
