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

// The panel draws every weapon from the numbers its model is built from, and
// the commander holds the model: a weapon without both would show a
// placeholder somewhere.
TEST_F(CommanderWeaponLooksTest, EveryCatalogueWeaponHasAModelAndAnIcon) {
  const auto& registry = EquipmentRegistry::instance();
  for (const auto* weapon :
       Game::Units::CommanderWeaponCatalog::instance().all_weapons()) {
    EXPECT_TRUE(registry.has(EquipmentCategory::Weapon, weapon->visual))
        << weapon->id << " has no model under " << weapon->visual;
    const auto shape = Render::GL::commander_weapon_shape(weapon->visual);
    ASSERT_TRUE(shape.has_value()) << weapon->id << " has no icon";
    EXPECT_GT(shape->length, 0.3F) << weapon->id;
    EXPECT_EQ(shape->glow != Render::GL::WeaponGlow::None, weapon->enchanted())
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
  using Kind = Render::GL::CommanderWeaponShape::Kind;
  for (const auto* weapon :
       Game::Units::CommanderWeaponCatalog::instance().all_weapons()) {
    const auto shape = Render::GL::commander_weapon_shape(weapon->visual);
    ASSERT_TRUE(shape.has_value()) << weapon->id;
    if (shape->kind == Kind::Bow) {
      continue;
    }
    const bool spear = shape->kind == Kind::Spear;
    const float drawn = shape->length + (spear ? shape->head_length : 0.0F);
    const float issue = spear ? Issue::spear_length : Issue::sword_blade_length;
    EXPECT_NEAR(issue + weapon->stats.reach, drawn, 0.011F)
        << weapon->id << " is drawn " << drawn << " long, so its reach is "
        << (drawn - issue);
  }
}

TEST_F(CommanderWeaponLooksTest, MagicChangesTheColourButNotTheShape) {
  const auto plain = Render::GL::commander_weapon_shape("sword_falcata");
  ASSERT_TRUE(plain.has_value());
  std::set<std::string> colours;
  for (const char* suffix : {"+fire", "+ice", "+poison"}) {
    const auto enchanted =
        Render::GL::commander_weapon_shape(std::string("sword_falcata") + suffix);
    ASSERT_TRUE(enchanted.has_value()) << suffix;
    EXPECT_FLOAT_EQ(enchanted->length, plain->length);
    EXPECT_FLOAT_EQ(enchanted->curve, plain->curve);
    EXPECT_NE(enchanted->primary, plain->primary)
        << suffix << " left the steel as it was";
    colours.insert(std::to_string(enchanted->primary.x()) + "/" +
                   std::to_string(enchanted->primary.z()));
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
