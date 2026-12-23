#include <algorithm>
#include <gtest/gtest.h>
#include <set>
#include <string>

#include "animation/rig/issue_weapons.h"
#include "game/units/commander_weapon_catalog.h"
#include "render/equipment/equipment_registry.h"
#include "render/equipment/humanoid_equipment_archetype.h"
#include "render/equipment/weapons/commander_weapon_looks.h"

namespace {

using Render::GL::EquipmentCategory;
using Render::GL::EquipmentRegistry;

class CommanderWeaponLooksTest : public ::testing::Test {
protected:
  void SetUp() override { Render::GL::register_built_in_equipment(); }
};

// The panel draws every weapon from the outlines of the model the commander
// holds: a weapon without one would show an empty frame.
TEST_F(CommanderWeaponLooksTest, EveryCatalogueWeaponHasAModelAndAnIcon) {
  const auto& registry = EquipmentRegistry::instance();
  for (const auto* weapon :
       Game::Units::CommanderWeaponCatalog::instance().all_weapons()) {
    EXPECT_TRUE(registry.has(EquipmentCategory::Weapon, weapon->visual))
        << weapon->id << " has no model under " << weapon->visual;
    const auto look = Render::GL::commander_weapon_look(weapon->visual);
    ASSERT_TRUE(look.has_value()) << weapon->id << " has no icon";
    EXPECT_GT(look->length, 0.3F) << weapon->id;
    ASSERT_FALSE(look->parts.empty()) << weapon->id;
    for (const auto* part : look->parts) {
      EXPECT_FALSE(part->outlines.empty()) << weapon->id;
      for (const auto& outline : part->outlines) {
        EXPECT_LT(outline.slot, look->colors.size())
            << weapon->id << " has a part without a colour";
      }
    }
    EXPECT_EQ(look->glow != Render::GL::WeaponGlow::None, weapon->enchanted())
        << weapon->id;
  }
}

// A weapon reaches as far as it is drawn. Its reach in the catalogue says how
// much longer than the issue weapon its model is, and a blow is traced with
// exactly that. A spear drawn longer than its number would stop short of the
// man its point is drawn in; one drawn shorter would wound him from the air in
// front of him.
TEST_F(CommanderWeaponLooksTest, AWeaponsReachIsTheLengthItIsDrawn) {
  namespace Issue = Animation::Rig::IssueWeapon;
  using Kind = Render::GL::CommanderWeaponLook::Kind;
  for (const auto* weapon :
       Game::Units::CommanderWeaponCatalog::instance().all_weapons()) {
    const auto look = Render::GL::commander_weapon_look(weapon->visual);
    ASSERT_TRUE(look.has_value()) << weapon->id;
    if (look->kind == Kind::Bow) {
      continue;
    }
    const bool spear = look->kind == Kind::Spear;
    float drawn = 0.0F;
    for (const auto& outline : look->parts.front()->outlines) {
      for (const auto& point : outline.points) {
        drawn = std::max(drawn, point.y());
      }
    }
    EXPECT_NEAR(drawn, look->length, 1.0e-4F) << weapon->id;
    const float issue = spear ? Issue::spear_length : Issue::sword_blade_length;
    EXPECT_NEAR(issue + weapon->stats.reach, drawn, 0.011F)
        << weapon->id << " is drawn " << drawn << " long, so its reach is "
        << (drawn - issue);
  }
}

TEST_F(CommanderWeaponLooksTest, MagicChangesTheColourButNotTheShape) {
  const auto plain = Render::GL::commander_weapon_look("sword_falcata");
  ASSERT_TRUE(plain.has_value());
  std::set<std::string> colours;
  for (const char* suffix : {"+fire", "+ice", "+poison"}) {
    const auto enchanted =
        Render::GL::commander_weapon_look(std::string("sword_falcata") + suffix);
    ASSERT_TRUE(enchanted.has_value()) << suffix;
    EXPECT_EQ(enchanted->parts, plain->parts) << suffix << " forged another sword";
    const QVector3D steel = enchanted->colors.front();
    EXPECT_NE(steel, plain->colors.front()) << suffix << " left the steel as it was";
    colours.insert(std::to_string(steel.x()) + "/" + std::to_string(steel.z()));
  }
  EXPECT_EQ(colours.size(), 3U)
      << "fire, frost and venom each colour the steel their own way";
}

TEST_F(CommanderWeaponLooksTest, SoldiersKeepTheWeaponsTheyAlreadyHad) {
  // Registering the commanders' weapons must not replace a troop weapon's
  // model: the plain ids resolve to the handles they had before.
  const auto& registry = EquipmentRegistry::instance();
  for (const char* id : {"sword_roman", "spear", "bow_roman", "sword_carthage"}) {
    EXPECT_TRUE(registry.has(EquipmentCategory::Weapon, id)) << id;
  }
  EXPECT_FALSE(registry.has(EquipmentCategory::Weapon, "sword_roman+lightning"));
}

} // namespace
