#include <algorithm>
#include <gtest/gtest.h>

#include "game/systems/combat_actions/combat_action_definition.h"

namespace Game::Systems::CombatActions {
namespace {

using Id = CombatActionId;
using Intent = Engine::Core::CommanderCombatIntentType;

TEST(CombatActionCatalog, IndexReturnsTheAuthoredRecordIncludingLateArmyActions) {
  EXPECT_EQ(find_combat_action_definition(Id::None), nullptr);
  EXPECT_EQ(find_combat_action_definition(static_cast<Id>(255)), nullptr);
  for (const auto& action : all_combat_action_definitions()) {
    EXPECT_EQ(find_combat_action_definition(action.id), &action);
    const auto release = std::count_if(
        action.events.begin(), action.events.end(), [](const CombatActionEvent& event) {
          return event.type == CombatActionEventType::ProjectileRelease;
        });
    EXPECT_EQ(release, action.requires_projectile_release ? 1 : 0);
  }
  ASSERT_NE(find_combat_action_definition(Id::RtsHeavyOverhead), nullptr);
  EXPECT_TRUE(find_combat_action_definition(Id::RtsHeavyOverhead)->damage.unblockable);
}

TEST(CombatActionCatalog, MatchingComboTakesPriorityOverAirAndDistance) {
  constexpr auto current = Id::RpgSwordSlashLeft;
  EXPECT_EQ(resolve_commander_action(
                current, Intent::Heavy, WeaponFamily::Sword, true, true),
            Id::CommanderSwordLauncher);
  EXPECT_EQ(resolve_commander_action(
                current, Intent::Heavy, WeaponFamily::Spear, true, true),
            Id::CommanderSpearDive);
  EXPECT_EQ(resolve_commander_action(
                current, Intent::Heavy, WeaponFamily::Spear, false, true),
            Id::CommanderSpearGapCloser);
  EXPECT_EQ(resolve_commander_action(
                current, Intent::Heavy, WeaponFamily::Spear, false, false),
            Id::RpgSpearFinisher);
}

TEST(CombatActionCatalog, CommanderOpenersAndBowCostsUseTheCatalog) {
  for (auto weapon : {WeaponFamily::Sword, WeaponFamily::Spear, WeaponFamily::Bow}) {
    EXPECT_EQ(opening_blow(weapon, true),
              resolve_commander_action(Id::None, Intent::Light, weapon, false, false));
  }
  const auto* power = find_combat_action_definition(Id::CommanderBowPowerShot);
  ASSERT_NE(power, nullptr);
  EXPECT_TRUE(power->requires_projectile_release);
  EXPECT_FLOAT_EQ(power->heavy_stamina_cost, 22.0F);
  const auto* shot = find_combat_action_definition(Id::RtsCommanderShot);
  ASSERT_NE(shot, nullptr);
  EXPECT_FALSE(shot->commander_only);
}

} // namespace
} // namespace Game::Systems::CombatActions
