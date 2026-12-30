#include <cstddef>
#include <gtest/gtest.h>
#include <utility>
#include <vector>

#include "utils/sort_by_key.h"

namespace {

TEST(SortByKeyTest, PutsTheSmallestKeyFirst) {
  std::vector<int> things{3, -7, 5, 0};
  Utils::sort_by_key(things, [](int thing) { return thing * thing; });
  EXPECT_EQ(things, (std::vector<int>{0, 3, 5, -7}));
}

TEST(SortByKeyTest, LeavesEqualKeysInTheirOldOrder) {
  std::vector<std::pair<int, int>> things;
  for (int i = 0; i < 200; ++i) {
    things.emplace_back(i % 3, i);
  }
  Utils::sort_by_key(things, [](const auto& thing) { return thing.first; });
  for (std::size_t i = 1; i < things.size(); ++i) {
    EXPECT_LT(things[i - 1], things[i]);
  }
}

TEST(SortByKeyTest, WorksOutEachKeyOnce) {
  std::vector<int> things(500, 1);
  std::size_t asked = 0U;
  Utils::sort_by_key(things, [&asked](int thing) {
    ++asked;
    return static_cast<float>(thing);
  });
  EXPECT_EQ(asked, things.size());
}

TEST(SortByKeyTest, TakesAnEmptyList) {
  std::vector<int> things;
  Utils::sort_by_key(things, [](int thing) { return thing; });
  EXPECT_TRUE(things.empty());
}

} // namespace
