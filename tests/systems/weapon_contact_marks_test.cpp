#include <QVector3D>

#include <cmath>
#include <gtest/gtest.h>
#include <numbers>

#include "core/component.h"
#include "core/world.h"
#include "game/systems/cleanup_system.h"
#include "game/systems/combat_system/weapon_contact_marks.h"
#include "units/spawn_type.h"

namespace {

using Engine::Core::CutMarksPresentationComponent;
using Engine::Core::Entity;
using Engine::Core::RpgContactOutcome;
using Engine::Core::RpgContactPresentationComponent;
using Engine::Core::StruckMatter;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Game::Units::SpawnType;
namespace Combat = Game::Systems::Combat;

const QVector3D k_to_the_east{1.0F, 0.0F, 0.0F};

class WeaponContactMarksTest : public ::testing::Test {
protected:
  // At 10, 2, -4, looking down the z axis when he is not turned.
  auto stand(SpawnType type, float yaw = 0.0F) -> Entity& {
    auto* body = world.create_entity();
    body->add_component<TransformComponent>(10.0F, 2.0F, -4.0F)->rotation.y = yaw;
    auto* unit = body->add_component<UnitComponent>(100, 200, 1.0F, 12.0F);
    unit->spawn_type = type;
    unit->render_individuals_per_unit_override = 1;
    return *body;
  }

  // A blade meets his chest on the side of him that is turned to the south.
  void cut(Entity& body, const QVector3D& travel, bool personal = true) {
    Combat::show_weapon_contact(
        world,
        body,
        {.point = {10.0F, 3.2F, -3.75F}, .travel = travel, .personal = personal});
  }

  static auto shown_on(Entity& body) -> const RpgContactPresentationComponent::Entry& {
    return body.get_component<RpgContactPresentationComponent>()->entries.back();
  }

  Engine::Core::World world;
};

TEST_F(WeaponContactMarksTest, ACutIsWhereTheBladeWentAndRunsTheWayItRan) {
  auto& man = stand(SpawnType::RomanVeteranConsul);
  cut(man, k_to_the_east);
  auto const* marks = man.get_component<CutMarksPresentationComponent>();
  ASSERT_NE(marks, nullptr);
  ASSERT_EQ(marks->shown().size(), 1U);
  auto const& level = marks->shown().front();
  EXPECT_NEAR(level.bearing_degrees, 0.0F, 0.1F) << "it struck him in the chest";
  EXPECT_NEAR(level.height, 1.2F, 1.0e-3F);
  EXPECT_NEAR(level.slant_degrees, 0.0F, 0.1F);
  EXPECT_NEAR(level.drawn, 1.0F, 1.0e-3F);

  cut(man, QVector3D(-1.0F, -1.0F, 0.0F).normalized());
  EXPECT_NEAR(std::abs(marks->shown()[1].slant_degrees), 135.0F, 0.1F)
      << "a chop comes down across him";

  cut(man, {0.0F, 0.0F, -1.0F});
  EXPECT_LT(marks->shown()[2].drawn, 0.05F) << "a stab goes in and draws no line";
}

TEST_F(WeaponContactMarksTest, ACutTurnsWithTheManWhoHasIt) {
  auto& man = stand(SpawnType::RomanVeteranConsul, 90.0F);
  cut(man, k_to_the_east);
  auto const& mark =
      man.get_component<CutMarksPresentationComponent>()->shown().front();
  EXPECT_NEAR(std::abs(mark.bearing_degrees), 90.0F, 0.1F)
      << "he looks east and was struck from the south";
  EXPECT_NEAR(mark.drawn, 1.0F, 1.0e-3F) << "the blade still ran along his skin";
}

TEST_F(WeaponContactMarksTest, OnlyACommandersOwnBlowMarksABody) {
  auto& man = stand(SpawnType::RomanVeteranConsul);
  cut(man, k_to_the_east, false);
  EXPECT_FALSE(man.has_component<CutMarksPresentationComponent>());
  EXPECT_EQ(shown_on(man).outcome, RpgContactOutcome::Damage) << "it is still seen";
}

TEST_F(WeaponContactMarksTest, ATurnedBladeLeavesNoCut) {
  auto& man = stand(SpawnType::RomanVeteranConsul);
  for (auto const outcome : {RpgContactOutcome::Block,
                             RpgContactOutcome::PerfectGuard,
                             RpgContactOutcome::Dodge,
                             RpgContactOutcome::GuardBreak}) {
    Combat::show_weapon_contact(world,
                                man,
                                {.point = {10.0F, 3.2F, -3.75F},
                                 .travel = k_to_the_east,
                                 .outcome = outcome,
                                 .personal = true});
  }
  EXPECT_FALSE(man.has_component<CutMarksPresentationComponent>());
}

TEST_F(WeaponContactMarksTest, AFifthCutTakesThePlaceOfTheFirst) {
  auto& man = stand(SpawnType::RomanVeteranConsul);
  for (int blow = 0; blow < 5; ++blow) {
    Combat::show_weapon_contact(world,
                                man,
                                {.point = {10.0F, 2.6F + (0.1F * blow), -3.75F},
                                 .travel = k_to_the_east,
                                 .personal = true});
  }
  auto const shown = man.get_component<CutMarksPresentationComponent>()->shown();
  ASSERT_EQ(shown.size(), 4U);
  EXPECT_NEAR(shown[0].height, 1.0F, 1.0e-3F);
  EXPECT_NEAR(shown[1].height, 0.7F, 1.0e-3F);
}

TEST_F(WeaponContactMarksTest, AManMadeWholeAgainShowsNoCuts) {
  auto& man = stand(SpawnType::RomanVeteranConsul);
  cut(man, k_to_the_east);
  Game::Systems::CleanupSystem cleanup;
  cleanup.update(&world, 0.1F);
  EXPECT_TRUE(man.has_component<CutMarksPresentationComponent>());
  auto* unit = man.get_component<UnitComponent>();
  unit->health = unit->max_health;
  cleanup.update(&world, 0.1F);
  EXPECT_FALSE(man.has_component<CutMarksPresentationComponent>());
}

TEST_F(WeaponContactMarksTest, WhatFliesDependsOnWhatWasStruck) {
  auto const matter_of = [this](Entity& body) {
    cut(body, k_to_the_east);
    return shown_on(body).matter;
  };
  EXPECT_EQ(matter_of(stand(SpawnType::CarthageSwordCommander)), StruckMatter::Flesh);
  EXPECT_EQ(matter_of(stand(SpawnType::IronDragon)), StruckMatter::Iron);
  EXPECT_EQ(matter_of(stand(SpawnType::Catapult)), StruckMatter::Scenery);
  auto& risen = stand(SpawnType::SkeletonSwordsman);
  risen.add_component<Engine::Core::UndeadComponent>();
  EXPECT_EQ(matter_of(risen), StruckMatter::Bone);
  EXPECT_FALSE(risen.has_component<CutMarksPresentationComponent>())
      << "bones have no paint to lose";
}

TEST_F(WeaponContactMarksTest, ChipsFlyOffTheBodyTheWayTheBladeWent) {
  auto& man = stand(SpawnType::RomanVeteranConsul);
  cut(man, k_to_the_east);
  auto const& contact = shown_on(man);
  EXPECT_GT(contact.way_x, 0.6F) << "with the blade";
  EXPECT_GT(contact.way_z, 0.2F) << "and out of him, not through him";
  EXPECT_GT(contact.way_y, 0.0F);
  EXPECT_NEAR(contact.height, 1.2F, 1.0e-3F);
}

TEST_F(WeaponContactMarksTest, HighOnTheStandsHeIsStruckWhereHeStands) {
  auto& man = stand(SpawnType::RomanVeteranConsul);
  man.add_component<Engine::Core::CommanderComponent>()->jump_height_offset = 5.0F;
  Combat::show_weapon_contact(
      world,
      man,
      {.point = {10.0F, 8.1F, -3.75F}, .travel = k_to_the_east, .personal = true});
  EXPECT_FLOAT_EQ(shown_on(man).y, 8.1F);
  EXPECT_NEAR(shown_on(man).height, 1.1F, 1.0e-3F);
  EXPECT_NEAR(
      man.get_component<CutMarksPresentationComponent>()->shown().front().height,
      1.1F,
      1.0e-3F);
}

// A man on a town wall is kept at the height of its deck already.
TEST_F(WeaponContactMarksTest, ASoldierOnAWallIsStruckAboveItsDeck) {
  auto& man = stand(SpawnType::Swordsman);
  man.get_component<TransformComponent>()->position.y = 5.0F;
  man.add_component<Engine::Core::WallWalkerComponent>()->elevation = 3.0F;
  Combat::show_weapon_contact(
      world,
      man,
      {.point = {10.0F, 6.2F, -3.75F}, .travel = k_to_the_east, .personal = true});
  EXPECT_NEAR(shown_on(man).height, 1.2F, 1.0e-3F);
}

} // namespace
