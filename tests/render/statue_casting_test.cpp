#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <gtest/gtest.h>
#include <map>
#include <span>
#include <vector>

#include "game/map/biome_settings.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "render/geom/props/sculpted_props.h"
#include "render/ground/scatter/statue_casting.h"

namespace {

using Game::Map::Heritage;
using Game::Map::WorldProp;
using Render::GL::SculptedProp;
using Render::Ground::Scatter::cast_statues;
using Render::Ground::Scatter::CastStatue;

constexpr float k_half_turn = 3.14159265F;

class StatueCastingTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_map.grid.width = 160;
    m_map.grid.height = 160;
    m_map.grid.tile_size = 1.0F;
    m_map.coordSystem = Game::Map::CoordSystem::World;
  }

  void TearDown() override { terrain().clear(); }

  static auto terrain() -> Game::Map::TerrainService& {
    return Game::Map::TerrainService::instance();
  }

  void put(WorldProp::Type type, float x, float z, float rotation = 0.0F) {
    m_map.world_props.push_back({.type = type, .x = x, .z = z, .rotation = rotation});
    m_raised = false;
  }

  auto cast(std::uint32_t seed = 7U) -> std::vector<CastStatue> {
    m_map.biome.seed = seed;
    // The ground is flat whatever the seed, so hundreds of them can share it.
    if (!m_raised) {
      terrain().initialize(m_map);
      m_raised = true;
    }
    return cast_statues(terrain().world_props(), terrain(), m_map.biome);
  }

  // How often each figure is shown by each of the statues on many maps like this.
  auto shown_on(std::uint32_t maps) -> std::vector<std::map<SculptedProp, int>> {
    std::vector<std::map<SculptedProp, int>> shown;
    for (std::uint32_t seed = 0; seed < maps; ++seed) {
      auto const statues = cast(seed * 7919U);
      shown.resize(statues.size());
      for (std::size_t i = 0; i < statues.size(); ++i) {
        ++shown[i][statues[i].figure];
      }
    }
    return shown;
  }

  Game::Map::MapDefinition m_map;
  bool m_raised = false;
};

TEST_F(StatueCastingTest, TheSameMapIsAlwaysCastTheSameWay) {
  for (int i = 0; i < 12; ++i) {
    put(WorldProp::Type::Statue, -55.0F + (9.0F * static_cast<float>(i)), 4.0F);
  }
  auto const first = cast();
  auto const second = cast();
  ASSERT_EQ(first.size(), 12U);
  ASSERT_EQ(second.size(), first.size());
  for (std::size_t i = 0; i < first.size(); ++i) {
    EXPECT_EQ(first[i].figure, second[i].figure);
    EXPECT_EQ(first[i].seed, second[i].seed);
    EXPECT_FLOAT_EQ(first[i].rotation, second[i].rotation);
  }
}

TEST_F(StatueCastingTest, NeighboursAlongAStreetDiffer) {
  for (int i = 0; i < 10; ++i) {
    put(WorldProp::Type::Statue, -45.0F + (10.0F * static_cast<float>(i)), 0.0F);
  }
  for (std::uint32_t seed = 1; seed < 20; ++seed) {
    auto const statues = cast(seed);
    ASSERT_EQ(statues.size(), 10U);
    for (std::size_t i = 1; i < statues.size(); ++i) {
      EXPECT_NE(statues[i].figure, statues[i - 1].figure) << "seed " << seed;
    }
  }
}

TEST_F(StatueCastingTest, TwoThatFlankAGateMatch) {
  put(WorldProp::Type::Statue, -3.0F, 0.0F);
  put(WorldProp::Type::Statue, 3.0F, 0.0F);
  put(WorldProp::Type::Statue, 40.0F, 0.0F);
  for (std::uint32_t seed = 1; seed < 20; ++seed) {
    auto const statues = cast(seed);
    ASSERT_EQ(statues.size(), 3U);
    EXPECT_EQ(statues[0].figure, statues[1].figure) << "seed " << seed;
    EXPECT_EQ(statues[0].seed, statues[1].seed) << "not cut from the same stone";
    EXPECT_FLOAT_EQ(statues[0].rotation, statues[1].rotation);
  }
}

TEST_F(StatueCastingTest, NoTwoOfAPairAreTheSameWreck) {
  put(WorldProp::Type::Ruins, 0.0F, 8.0F);
  put(WorldProp::Type::Statue, -3.0F, 0.0F);
  put(WorldProp::Type::Statue, 3.0F, 0.0F);
  for (std::uint32_t seed = 1; seed < 60; ++seed) {
    auto const statues = cast(seed);
    ASSERT_EQ(statues.size(), 2U);
    EXPECT_EQ(statues[0].figure, statues[1].figure) << "seed " << seed;
    EXPECT_NE(statues[0].figure, SculptedProp::StatueColossus) << "seed " << seed;
  }
}

TEST_F(StatueCastingTest, WhoIsShownFitsThePlace) {
  m_map.biome.heritage = Heritage::Roman;
  put(WorldProp::Type::Graves, -50.0F, -40.0F);
  put(WorldProp::Type::Statue, -46.0F, -40.0F);
  put(WorldProp::Type::Ruins, 50.0F, 40.0F);
  put(WorldProp::Type::Statue, 45.0F, 40.0F);
  put(WorldProp::Type::Statue, 0.0F, 0.0F);
  auto shown = shown_on(200U);
  ASSERT_EQ(shown.size(), 3U);
  EXPECT_GT(shown[0][SculptedProp::StatueGuardian], 120) << "graves want a guardian";
  EXPECT_GT(shown[1][SculptedProp::StatueColossus], 70) << "ruins want a fallen head";
  EXPECT_EQ(shown[2][SculptedProp::StatueGuardian], 0) << "no grim figure in a town";
  EXPECT_EQ(shown[2][SculptedProp::StatueColossus], 0) << "no broken head in a town";
  EXPECT_GE(shown[2].size(), 4U) << "a town square always shows the same figures";
}

TEST_F(StatueCastingTest, EveryPeopleSetsUpItsOwn) {
  constexpr std::array k_only_roman{SculptedProp::StatueOrator,
                                    SculptedProp::StatueMinerva,
                                    SculptedProp::StatueVictory,
                                    SculptedProp::StatueWolf,
                                    SculptedProp::StatueGuardian};
  constexpr std::array k_only_punic{SculptedProp::StatueBaal,
                                    SculptedProp::StatueTanit,
                                    SculptedProp::StatuePriest,
                                    SculptedProp::StatueElephant};
  put(WorldProp::Type::Graves, -50.0F, -40.0F);
  put(WorldProp::Type::Statue, -46.0F, -40.0F);
  put(WorldProp::Type::Ruins, 50.0F, 40.0F);
  put(WorldProp::Type::Statue, 45.0F, 40.0F);
  put(WorldProp::Type::Statue, 0.0F, 0.0F);
  put(WorldProp::Type::Statue, -3.0F, 50.0F);
  put(WorldProp::Type::Statue, 3.0F, 50.0F);
  auto const seen_among = [&](std::span<const SculptedProp> figures) {
    int seen = 0;
    for (auto& place : shown_on(120U)) {
      for (SculptedProp const figure : figures) {
        seen += place[figure];
      }
    }
    return seen;
  };
  m_map.biome.heritage = Heritage::Roman;
  EXPECT_EQ(seen_among(k_only_punic), 0) << "a Punic statue on Roman land";
  EXPECT_GT(seen_among(k_only_roman), 200);
  m_map.biome.heritage = Heritage::Punic;
  EXPECT_EQ(seen_among(k_only_roman), 0) << "a Roman statue on Punic land";
  EXPECT_GT(seen_among(k_only_punic), 200);
  m_map.biome.heritage = Heritage::Shared;
  EXPECT_GT(seen_among(k_only_roman), 60);
  EXPECT_GT(seen_among(k_only_punic), 60);
}

TEST_F(StatueCastingTest, RowsOfThemOnPunicLandAreVotiveStones) {
  for (int row = 0; row < 3; ++row) {
    for (int place = 0; place < 6; ++place) {
      put(WorldProp::Type::Statue,
          -20.0F + (6.5F * static_cast<float>(place)),
          4.0F * static_cast<float>(row));
    }
  }
  constexpr std::size_t k_in_the_field = 18U;
  put(WorldProp::Type::Statue, 45.0F, 40.0F);
  auto const stones = [&](Heritage heritage) {
    m_map.biome.heritage = heritage;
    auto const statues = cast();
    return std::count_if(statues.begin(), statues.end(), [](const CastStatue& statue) {
      return statue.figure == SculptedProp::VotiveStela;
    });
  };
  EXPECT_EQ(stones(Heritage::Punic), k_in_the_field) << "the one by itself is a statue";
  EXPECT_EQ(stones(Heritage::Roman), 0);
  EXPECT_EQ(stones(Heritage::Shared), 0);
}

TEST_F(StatueCastingTest, AnUnturnedStatueLooksAtTheRoadAndStaysSquareToTheGrid) {
  m_map.roads.push_back({{0.0F, 0.0F, -60.0F}, {0.0F, 0.0F, 60.0F}, 4.0F});
  put(WorldProp::Type::Statue, -7.0F, 10.0F);
  put(WorldProp::Type::Statue, 7.0F, -25.0F);
  auto const statues = cast();
  ASSERT_EQ(statues.size(), 2U);
  // A statue looks down its own +x.
  EXPECT_NEAR(std::cos(statues[0].rotation), 1.0F, 1.0e-4F);
  EXPECT_NEAR(std::cos(statues[1].rotation), -1.0F, 1.0e-4F);
  for (auto const& statue : statues) {
    float const quarters = statue.rotation / (k_half_turn * 0.5F);
    EXPECT_NEAR(quarters, std::round(quarters), 1.0e-4F)
        << "its square plinth would leave the ground it blocks";
  }
}

TEST_F(StatueCastingTest, AnAuthoredTurnIsKept) {
  m_map.roads.push_back({{0.0F, 0.0F, -60.0F}, {0.0F, 0.0F, 60.0F}, 4.0F});
  put(WorldProp::Type::Statue, -7.0F, 10.0F, 0.85F);
  auto const statues = cast();
  ASSERT_EQ(statues.size(), 1U);
  EXPECT_FLOAT_EQ(statues[0].rotation, 0.85F);
}

} // namespace
