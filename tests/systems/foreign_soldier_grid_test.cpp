#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <random>
#include <ranges>
#include <tuple>
#include <vector>

#include "game/systems/combat_system/formation_foreign_grid.h"

namespace {

using Game::Systems::Combat::ForeignSoldier;
using Game::Systems::Combat::ForeignSoldierGrid;

constexpr float k_cell = 0.75F;

auto cell(float value) -> int {
  return static_cast<int>(std::floor(value / k_cell));
}

// What the grid promises, worked out the slow way: everybody closer than the
// radius except the asker, by column, then row, then order of arrival.
auto neighbours_by_hand(const std::vector<ForeignSoldier>& fighters,
                        Engine::Core::EntityID self,
                        std::uint16_t slot,
                        float x,
                        float z,
                        float radius) -> std::vector<ForeignSoldier> {
  std::vector<ForeignSoldier> near;
  for (auto const& fighter : fighters) {
    bool const is_self = fighter.entity_id == self && fighter.slot_index == slot;
    if (!is_self && std::hypot(fighter.x - x, fighter.z - z) < radius) {
      near.push_back(fighter);
    }
  }
  std::ranges::stable_sort(near, {}, [](const ForeignSoldier& fighter) {
    return std::tuple(cell(fighter.x), cell(fighter.z));
  });
  return near;
}

auto same(const std::vector<ForeignSoldier>& lhs,
          const std::vector<ForeignSoldier>& rhs) -> bool {
  return std::ranges::equal(lhs, rhs, [](auto const& a, auto const& b) {
    return a.entity_id == b.entity_id && a.slot_index == b.slot_index && a.x == b.x &&
           a.z == b.z;
  });
}

TEST(ForeignSoldierGrid, FindsTheSameNeighboursInTheSameOrderAsASearchByHand) {
  std::mt19937 dice(20261223U);
  // Two crowded companies, a scattered field and a few on exact cell corners.
  std::uniform_real_distribution<float> crowd(-4.0F, 4.0F);
  std::uniform_real_distribution<float> field(-90.0F, 90.0F);
  std::vector<ForeignSoldier> fighters;
  for (std::uint16_t i = 0; i < 160U; ++i) {
    fighters.push_back({1U + (i / 20U),
                        static_cast<std::uint16_t>(i % 20U),
                        crowd(dice),
                        crowd(dice)});
  }
  for (std::uint16_t i = 0; i < 80U; ++i) {
    fighters.push_back({20U + (i / 20U),
                        static_cast<std::uint16_t>(i % 20U),
                        field(dice),
                        field(dice)});
  }
  for (std::uint16_t i = 0; i < 24U; ++i) {
    fighters.push_back({30U,
                        i,
                        static_cast<float>(i % 6U) * k_cell,
                        static_cast<float>(i / 6U) * -k_cell});
  }
  std::ranges::shuffle(fighters, dice);

  ForeignSoldierGrid grid;
  for (auto const& fighter : fighters) {
    grid.insert(fighter);
  }
  grid.index();

  std::vector<ForeignSoldier> found;
  std::size_t total = 0U;
  for (auto const& asker : fighters) {
    for (float const radius : {0.28F, 0.75F, 0.9F, 2.1F}) {
      grid.gather(asker.entity_id, asker.slot_index, asker.x, asker.z, radius, found);
      EXPECT_TRUE(same(
          found,
          neighbours_by_hand(
              fighters, asker.entity_id, asker.slot_index, asker.x, asker.z, radius)))
          << "asker " << asker.entity_id << ':' << asker.slot_index << " radius "
          << radius;
      total += found.size();
    }
  }
  EXPECT_GT(total, fighters.size()) << "the crowd is too thin to test anything";
}

TEST(ForeignSoldierGrid, LeavesOutTheAskerAndWhoeverStandsExactlyOnTheEdge) {
  ForeignSoldierGrid grid;
  grid.insert({7U, 3U, 10.0F, 10.0F});
  grid.insert({7U, 4U, 10.0F, 10.0F});
  grid.insert({8U, 0U, 13.0F, 14.0F});
  grid.index();

  std::vector<ForeignSoldier> found;
  grid.gather(7U, 3U, 10.0F, 10.0F, 5.0F, found);
  ASSERT_EQ(found.size(), 1U);
  EXPECT_EQ(found.front().slot_index, 4U);

  grid.gather(7U, 3U, 10.0F, 10.0F, std::nextafter(5.0F, 6.0F), found);
  EXPECT_EQ(found.size(), 2U);
}

TEST(ForeignSoldierGrid, StartsEmptyAgainAfterClear) {
  ForeignSoldierGrid grid;
  std::vector<ForeignSoldier> found{{1U, 1U, 0.0F, 0.0F}};
  grid.index();
  grid.gather(0U, 0U, 0.0F, 0.0F, 3.0F, found);
  EXPECT_TRUE(found.empty());

  grid.insert({1U, 0U, 0.5F, 0.5F});
  grid.index();
  grid.gather(0U, 0U, 0.0F, 0.0F, 3.0F, found);
  EXPECT_EQ(found.size(), 1U);

  grid.clear();
  grid.index();
  grid.gather(0U, 0U, 0.0F, 0.0F, 3.0F, found);
  EXPECT_TRUE(found.empty());
}

TEST(ForeignSoldierGrid, SurvivesASoldierFlungOffTheMap) {
  ForeignSoldierGrid grid;
  grid.insert({1U, 0U, 1.0e9F, -1.0e9F});
  grid.insert({2U, 0U, 0.0F, 0.0F});
  grid.index();
  std::vector<ForeignSoldier> found;
  grid.gather(3U, 0U, 0.1F, 0.1F, 1.0F, found);
  ASSERT_EQ(found.size(), 1U);
  EXPECT_EQ(found.front().entity_id, 2U);
}

} // namespace
