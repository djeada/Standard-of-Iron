#include <gtest/gtest.h>

#include "core/component_gameplay.h"
#include "core/wall_walk_geometry.h"
#include "tests/support/walled_field.h"
#include "units/spawn_type.h"

using Engine::Core::EntityID;
using Engine::Core::SiegeTowerComponent;
using Engine::Core::WallWalkerComponent;
using Game::Units::SpawnType;
using TestSupport::WalledField;

namespace WW = Game::Systems::WallWalk;

namespace {

constexpr int k_defender = WalledField::k_defender;
constexpr int k_attacker = WalledField::k_attacker;

// Six pieces of the defender's wall along x, his town behind it.
class SiegeTowerSystemTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_field.place(SpawnType::Home, {.x = 0.0F, .z = 16.0F}, k_defender);
    m_field.wall_along_x({.x = -6.0F, .z = 0.0F}, 6, k_defender);
  }

  auto state_of(EntityID tower) -> const SiegeTowerComponent& {
    return *m_field.world().try_get<SiegeTowerComponent>(tower);
  }
  auto bridge_comes_down(EntityID tower) -> bool {
    constexpr float k_long_enough = 25.0F;
    return m_field.runs_until(k_long_enough,
                              [&] { return state_of(tower).bridge_is_down(); });
  }

  WalledField m_field;
};

} // namespace

TEST_F(SiegeTowerSystemTest, ItDrivesUpBetweenTwoPiecesAndLaysItsBridgeOnTheCrest) {
  auto const tower =
      m_field.place(SpawnType::SiegeTower, {.x = -3.2F, .z = -4.4F}, k_attacker, 40.0F);
  ASSERT_TRUE(bridge_comes_down(tower));

  EXPECT_NEAR(m_field.at(tower).x, -3.0F, 0.05F);
  EXPECT_NEAR(m_field.at(tower).z, -SiegeTowerComponent::k_standoff, 0.05F);
  EXPECT_NEAR(state_of(tower).dock_yaw, 0.0F, 0.01F);
}

TEST_F(SiegeTowerSystemTest, TheTroopsThatCameWithItGoUpThroughItOntoTheWall) {
  auto const tower =
      m_field.place(SpawnType::SiegeTower, {.x = -3.0F, .z = -4.0F}, k_attacker);
  auto const escort =
      m_field.place(SpawnType::Swordsman, {.x = -3.0F, .z = -10.0F}, k_attacker);
  ASSERT_TRUE(bridge_comes_down(tower));

  EXPECT_TRUE(m_field.runs_until(
      60.0F, [&] { return m_field.all_stand_at(escort, WW::k_deck_height); }));
  EXPECT_GT(m_field.at(escort).z, 0.0F) << "they stand on the walk, behind the crest";
}

TEST_F(SiegeTowerSystemTest, NobodyIsLeftInTheAirWhenItBurnsDown) {
  auto const tower =
      m_field.place(SpawnType::SiegeTower, {.x = -3.0F, .z = -4.0F}, k_attacker);
  auto const escort =
      m_field.place(SpawnType::Swordsman, {.x = -3.0F, .z = -10.0F}, k_attacker);
  auto const half_of_them_are_up = [&] {
    auto const men = m_field.men(escort);
    auto const up = std::ranges::count_if(
        men, [](const auto& man) { return man.elevation >= WW::k_deck_height - 0.1F; });
    return up * 2 >= std::ssize(men);
  };
  ASSERT_TRUE(bridge_comes_down(tower));
  ASSERT_TRUE(m_field.runs_until(60.0F, half_of_them_are_up));

  m_field.world().destroy_entity(tower);
  EXPECT_TRUE(m_field.runs_until(12.0F, [&] {
    return m_field.all_stand_at(escort, 0.0F);
  })) << "whoever was in it falls, and the others come down by the stair";
}

TEST_F(SiegeTowerSystemTest, WhereTheWallIsTooShortForAllTheyMakeRoomForEachOther) {
  auto const tower =
      m_field.place(SpawnType::SiegeTower, {.x = -3.0F, .z = -4.0F}, k_attacker);
  auto const escort =
      m_field.place(SpawnType::Swordsman, {.x = -3.0F, .z = -10.0F}, k_attacker);
  ASSERT_TRUE(bridge_comes_down(tower));
  m_field.send(escort, {.x = -5.0F, .z = WW::k_deck_lane});

  EXPECT_TRUE(m_field.runs_until(
      60.0F, [&] { return m_field.all_stand_at(escort, WW::k_deck_height); }));
  m_field.runs_for(8.0F);
  EXPECT_TRUE(m_field.all_stand_at(escort, WW::k_deck_height));
  EXPECT_LT(m_field.at(escort).x, -3.0F) << "their middle is where they were sent";
}

TEST_F(SiegeTowerSystemTest, ItLeavesTheWallsOfItsOwnSideAlone) {
  auto const tower =
      m_field.place(SpawnType::SiegeTower, {.x = -3.0F, .z = -3.0F}, k_defender);
  m_field.runs_for(2.0F);
  EXPECT_EQ(state_of(tower).state, SiegeTowerComponent::State::Rolling);
}

TEST_F(SiegeTowerSystemTest, ItDoesNotDockFromInsideTheTown) {
  auto const tower =
      m_field.place(SpawnType::SiegeTower, {.x = -3.0F, .z = 3.6F}, k_attacker);
  m_field.runs_for(2.0F);
  EXPECT_EQ(state_of(tower).state, SiegeTowerComponent::State::Rolling);
}
