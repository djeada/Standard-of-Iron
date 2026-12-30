#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <gtest/gtest.h>
#include <ranges>
#include <vector>

#include "render/ground/building_ground_cover.h"

namespace {

using Render::Ground::BuildingCoverMap;
using Render::Ground::BuildingGroundFootprint;
using Render::Ground::CoverCells;
using Render::Ground::CoverGarden;
using Render::Ground::CoverRoad;
using Render::Ground::k_cover_channels;

class Lcg {
public:
  explicit Lcg(std::uint32_t seed)
      : m_state(seed) {}

  auto unit() -> float {
    m_state = m_state * 1664525U + 1013904223U;
    return static_cast<float>(m_state >> 8U) / static_cast<float>(1U << 24U);
  }
  auto between(float low, float high) -> float { return low + (high - low) * unit(); }

private:
  std::uint32_t m_state;
};

// A walled quarter's worth of ground: two streets crossing, a few planted
// courts and houses packed close enough to become town ground.
struct Town {
  int size = 201;
  std::vector<CoverRoad> roads{{-90.0F, 4.0F, 90.0F, -6.0F, 5.0F},
                               {8.0F, -90.0F, -3.0F, 90.0F, 3.0F}};
  std::vector<CoverGarden> gardens{
      {-20.0F, 18.0F, 5.2F}, {31.0F, -27.0F, 6.5F}, {12.0F, 40.0F, 3.7F}};
  std::vector<BuildingGroundFootprint> footprints;
  std::vector<float> base;

  Town() {
    Lcg random(0x51ED270BU);
    for (int i = 0; i < 140; ++i) {
      footprints.push_back({random.between(-60.0F, 60.0F),
                            random.between(-60.0F, 60.0F),
                            random.between(1.5F, 5.0F),
                            random.between(1.5F, 4.0F),
                            random.between(0.0F, 360.0F)});
    }
    // Stands in for the ecology layers a real mask starts from.
    base.resize(static_cast<std::size_t>(size) * static_cast<std::size_t>(size) *
                k_cover_channels);
    for (float& value : base) {
      value = random.unit() * 0.9F;
    }
  }

  [[nodiscard]] auto map() const -> BuildingCoverMap {
    return {size, size, 1.0F, roads, gardens};
  }

  [[nodiscard]] auto full_bake(const std::vector<BuildingGroundFootprint>& houses) const
      -> std::vector<float> {
    std::vector<float> cover = base;
    Render::Ground::stamp_building_cover(map(), houses, cover, map().all_cells());
    return cover;
  }

  void reset_to_base(std::vector<float>& cover, const CoverCells& cells) const {
    for (int z = cells.z0; z <= cells.z1; ++z) {
      for (int x = cells.x0; x <= cells.x1; ++x) {
        const std::size_t first =
            (static_cast<std::size_t>(z) * static_cast<std::size_t>(size) +
             static_cast<std::size_t>(x)) *
            k_cover_channels;
        std::copy_n(base.begin() + static_cast<std::ptrdiff_t>(first),
                    k_cover_channels,
                    cover.begin() + static_cast<std::ptrdiff_t>(first));
      }
    }
  }
};

auto first_difference(const std::vector<float>& a,
                      const std::vector<float>& b) -> std::ptrdiff_t {
  const auto [left, right] = std::mismatch(a.begin(), a.end(), b.begin(), b.end());
  return left == a.end() ? -1 : left - a.begin();
}

} // namespace

TEST(BuildingGroundCover, TheTownStampsSomething) {
  const Town town;
  const auto cover = town.full_bake(town.footprints);
  std::size_t town_cells = 0U;
  for (std::size_t cell = 0; cell < cover.size() / k_cover_channels; ++cell) {
    if (cover[cell * k_cover_channels + 1U] > 2.0F) {
      ++town_cells;
    }
  }
  EXPECT_GT(town_cells, 500U) << "packed houses should turn their lanes to town ground";
  EXPECT_NE(first_difference(cover, town.base), -1);
}

TEST(BuildingGroundCover, RebakingTheChangedBlocksMatchesAFullBake) {
  const Town town;
  auto after = town.footprints;
  after.erase(after.begin() + 17);
  after[40].x += 6.0F;
  after[40].yaw_degrees += 35.0F;
  after.push_back({44.0F, -52.0F, 4.0F, 3.0F, 20.0F});

  const auto changed =
      Render::Ground::changed_building_cover(town.map(), town.footprints, after);
  ASSERT_FALSE(changed.empty());

  auto cover = town.full_bake(town.footprints);
  for (const auto& block : changed) {
    town.reset_to_base(cover, block);
    Render::Ground::stamp_building_cover(town.map(), after, cover, block);
  }

  EXPECT_EQ(first_difference(cover, town.full_bake(after)), -1)
      << "blocks rebaked for the buildings that changed give the mask a full bake "
         "gives, cell for cell";
}

TEST(BuildingGroundCover, EveryBuildingAloneIsRebakedExactly) {
  const Town town;
  for (std::size_t removed = 0; removed < town.footprints.size(); removed += 7U) {
    auto after = town.footprints;
    after.erase(after.begin() + static_cast<std::ptrdiff_t>(removed));
    const auto changed =
        Render::Ground::changed_building_cover(town.map(), town.footprints, after);
    ASSERT_EQ(changed.size(), 1U);
    auto cover = town.full_bake(town.footprints);
    town.reset_to_base(cover, changed.front());
    Render::Ground::stamp_building_cover(town.map(), after, cover, changed.front());
    ASSERT_EQ(first_difference(cover, town.full_bake(after)), -1)
        << "building " << removed << " came down";
  }
}

TEST(BuildingGroundCover, TheSameBuildingsInAnotherOrderChangeNothing) {
  const Town town;
  auto shuffled = town.footprints;
  std::reverse(shuffled.begin(), shuffled.end());
  std::rotate(shuffled.begin(), shuffled.begin() + 31, shuffled.end());
  EXPECT_TRUE(
      Render::Ground::changed_building_cover(town.map(), town.footprints, shuffled)
          .empty());
}

TEST(BuildingGroundCover, ChangesFarApartStaySeparateSmallBlocks) {
  const std::vector<CoverRoad> roads{{-300.0F, 0.0F, 300.0F, 0.0F, 8.0F}};
  const BuildingCoverMap city{801, 801, 1.0F, roads, {}};
  const std::vector<BuildingGroundFootprint> before;
  const std::vector<BuildingGroundFootprint> after{
      {-320.0F, -310.0F, 5.0F, 4.0F, 30.0F},
      {300.0F, 290.0F, 3.0F, 3.0F, 0.0F},
      {306.0F, 296.0F, 3.0F, 3.0F, 90.0F}};
  const auto changed = Render::Ground::changed_building_cover(city, before, after);
  ASSERT_EQ(changed.size(), 2U)
      << "two neighbours share a block; the far corner keeps its own";
  EXPECT_FALSE(changed[0].intersects(changed[1]));
  const std::size_t cells = changed[0].count() + changed[1].count();
  EXPECT_LT(cells * 20U, city.all_cells().count())
      << "buildings at opposite corners must not rebake the city between them";
}

TEST(BuildingGroundCover, AWholeTownAppearingIsOneFullBake) {
  const BuildingCoverMap city{801, 801, 1.0F, {}, {}};
  Lcg random(0x9E3779B9U);
  std::vector<BuildingGroundFootprint> town;
  for (int i = 0; i < 600; ++i) {
    town.push_back({random.between(-390.0F, 390.0F),
                    random.between(-390.0F, 390.0F),
                    3.0F,
                    3.0F,
                    0.0F});
  }
  const auto changed = Render::Ground::changed_building_cover(city, {}, town);
  ASSERT_EQ(changed.size(), 1U);
  EXPECT_EQ(changed.front().count(), city.all_cells().count());
}

TEST(BuildingGroundCover, StakesAndTrapsTreadTheGroundDownAtTheirFootOnly) {
  Town field;
  std::fill(field.base.begin(), field.base.end(), 0.0F);
  field.gardens.clear();
  std::vector<BuildingGroundFootprint> works;
  for (int i = 0; i < 40; ++i) {
    works.push_back({.x = -40.0F + (2.0F * static_cast<float>(i)),
                     .z = 30.0F,
                     .half_width = 1.9F,
                     .half_depth = 0.75F,
                     .dwelling = false});
  }
  const auto cover = field.full_bake(works);
  const auto verge = [&](float x, float z) {
    const auto cell = [&](float at) {
      return static_cast<std::size_t>(at) + static_cast<std::size_t>(field.size / 2);
    };
    return cover[((cell(z) * static_cast<std::size_t>(field.size)) + cell(x)) *
                     k_cover_channels +
                 1U];
  };
  EXPECT_FLOAT_EQ(verge(0.0F, 30.0F), 2.0F) << "a row of stakes is no town";
  EXPECT_FLOAT_EQ(verge(0.0F, 33.0F), 0.0F);
  EXPECT_FLOAT_EQ(verge(0.0F, 15.0F), 0.0F) << "nobody wears a path to them";
}

TEST(BuildingGroundCover, TheGroundGivesWayAsTheWorkGoesOn) {
  const Town town;
  auto houses = town.footprints;
  auto& rising = houses.emplace_back(
      BuildingGroundFootprint{.x = 70.0F, .z = 70.0F, .settled = 0.0F});
  auto before = town.full_bake(town.footprints);
  EXPECT_EQ(first_difference(town.full_bake(houses), before), -1);
  for (const float settled : {0.25F, 0.5F, 1.0F}) {
    const auto previous = houses;
    rising.settled = settled;
    const auto after = town.full_bake(houses);
    EXPECT_NE(first_difference(after, before), -1);
    EXPECT_TRUE(std::ranges::equal(before, after, std::less_equal<>{}));
    EXPECT_EQ(
        Render::Ground::changed_building_cover(town.map(), previous, houses).size(),
        1U);
    before = after;
  }
}

TEST(BuildingGroundCover, ABlockOffTheMapStampsNothing) {
  const Town town;
  auto cover = town.base;
  Render::Ground::stamp_building_cover(
      town.map(), town.footprints, cover, CoverCells{400, 400, 420, 420});
  EXPECT_EQ(first_difference(cover, town.base), -1);
}
