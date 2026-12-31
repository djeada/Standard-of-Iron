#include <QString>

#include <cstddef>
#include <gtest/gtest.h>
#include <string>

#include "units/spawn_type.h"
#include "units/troop_type.h"

namespace Game::Units {
namespace {

TEST(UnitTypeTest, EveryTroopRoundTripsThroughItsSpawnAndName) {
  for (int i = 0; i < k_troop_type_count; ++i) {
    const auto troop = static_cast<TroopType>(i);
    const auto spawn = spawn_typeFromTroopType(troop);
    SCOPED_TRACE(i);
    EXPECT_EQ(spawn_typeToTroopType(spawn), troop);
    EXPECT_EQ(is_skirmisher_spawn(spawn), is_skirmisher_troop(troop));
    EXPECT_EQ(is_wildlife_spawn(spawn), is_wildlife_troop(troop));
    EXPECT_EQ(spawn_type_name(spawn), troop_type_name(troop));
    EXPECT_EQ(try_parse_troop_type(troop_typeToString(troop)), troop);
    EXPECT_EQ(troop_typeToQString(troop), spawn_typeToQString(spawn));
  }
}

TEST(UnitTypeTest, AllSpawnsAreCountedIncludingWildlifeAndNonTroops) {
  EXPECT_LT(static_cast<std::size_t>(SpawnType::Monkey), k_spawn_type_count);
  for (std::size_t i = 0; i < k_spawn_type_count; ++i) {
    const auto spawn = static_cast<SpawnType>(i);
    SCOPED_TRACE(i);
    EXPECT_EQ(spawn_typeFromString(spawn_typeToString(spawn)), spawn);
    EXPECT_EQ(spawn_typeToTroopType(spawn).has_value(),
              is_troop_spawn(spawn) || is_wildlife_spawn(spawn));
  }
}

TEST(UnitTypeTest, UnknownSpawnCannotReceiveTroopOrders) {
  const auto unknown = static_cast<SpawnType>(255);
  EXPECT_FALSE(spawn_typeToTroopType(unknown));
  EXPECT_FALSE(is_troop_spawn(unknown));
  EXPECT_FALSE(can_use_attack_mode(unknown));
  EXPECT_FALSE(can_use_guard_mode(unknown));
  EXPECT_FALSE(can_use_patrol_mode(unknown));
}

TEST(UnitTypeTest, ExactAndNormalizedNamesKeepDifferentParsingRules) {
  auto spawn = SpawnType::Wolf;
  EXPECT_FALSE(spawn_typeFromString(" Village "));
  EXPECT_EQ(spawn_typeFromString("village"), SpawnType::Barracks);
  ASSERT_TRUE(try_parse_spawn_type(QStringLiteral(" VILLAGE "), spawn));
  EXPECT_EQ(spawn, SpawnType::Barracks);
  EXPECT_FALSE(try_parse_spawn_type(QStringLiteral("horsearcher"), spawn));
  EXPECT_EQ(spawn, SpawnType::Barracks);

  auto troop = TroopType::Sheep;
  EXPECT_TRUE(try_parse_troop_type(QStringLiteral(" HorseArcher "), troop));
  EXPECT_EQ(troop, TroopType::HorseArcher);
  EXPECT_FALSE(try_parse_troop_type(QStringLiteral("village"), troop));
  EXPECT_EQ(troop, TroopType::HorseArcher);
  EXPECT_EQ(troop_typeFromString("unrecognized"), TroopType::Archer);
}

} // namespace
} // namespace Game::Units
