#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <set>

#include "render/math/place_table.h"

namespace {

using Render::PlaceTable;

} // namespace

TEST(PlaceTable, KnowsNothingUntilItIsTold) {
  const PlaceTable table;
  EXPECT_FALSE(table.find(0U));
  EXPECT_FALSE(table.find(7U));
}

TEST(PlaceTable, TheFirstPlaceOfferedStays) {
  PlaceTable table;
  const auto first = table.find_or_add(7U, 40U);
  EXPECT_TRUE(first.is_new);
  EXPECT_EQ(first.at, 40U);
  const auto again = table.find_or_add(7U, 41U);
  EXPECT_FALSE(again.is_new);
  EXPECT_EQ(again.at, 40U);
  EXPECT_EQ(table.find(7U), 40U);
  EXPECT_FALSE(table.find(8U));
}

TEST(PlaceTable, ForgetsEverythingAtOnce) {
  PlaceTable table;
  (void)table.find_or_add(7U, 40U);
  table.forget_all();
  EXPECT_FALSE(table.find(7U));
  const auto anew = table.find_or_add(7U, 2U);
  EXPECT_TRUE(anew.is_new);
  EXPECT_EQ(table.find(7U), 2U);
}

TEST(PlaceTable, SomethingCanBeMoved) {
  PlaceTable table;
  (void)table.find_or_add(7U, 40U);
  (void)table.find_or_add(8U, 41U);
  table.move(7U, 3U);
  EXPECT_EQ(table.find(7U), 3U);
  EXPECT_EQ(table.find(8U), 41U);
  EXPECT_FALSE(table.find_or_add(7U, 9U).is_new);
}

TEST(PlaceTable, FindsEverythingAgainHoweverMuchItIs) {
  PlaceTable table;
  constexpr std::uint32_t k_many = 20000U;
  for (int round = 0; round < 3; ++round) {
    table.forget_all();
    for (std::uint32_t i = 0; i < k_many; ++i) {
      // Addresses of things that lie next to each other in memory look like this.
      ASSERT_TRUE(table.find_or_add(0x7F0000001000U + (i * 64U), i).is_new);
    }
    for (std::uint32_t i = 0; i < k_many; ++i) {
      ASSERT_EQ(table.find(0x7F0000001000U + (i * 64U)), i);
    }
    EXPECT_FALSE(table.find(0x7F0000001001U));
  }
}

TEST(PlaceTable, NeighboursAreSpreadOverATable) {
  constexpr std::size_t k_slots = 1024U;
  std::set<std::size_t> places;
  for (std::uint64_t i = 0; i < k_slots / 2U; ++i) {
    places.insert(Render::scattered(0x7F0000001000U + (i * 64U)) % k_slots);
  }
  EXPECT_GT(places.size(), k_slots / 3U);
}
