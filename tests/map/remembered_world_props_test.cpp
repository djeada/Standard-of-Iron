#include <QVector3D>

#include <algorithm>
#include <gtest/gtest.h>
#include <vector>

#include "game/map/map_definition.h"
#include "game/map/remembered_world_props.h"
#include "game/map/visibility_service.h"

namespace {

using Game::Map::RememberedWorldProps;
using Game::Map::VisibilityService;
using Game::Map::VisibilityState;
using Game::Map::WorldProp;

// Ten one-metre cells along x, centred on the origin: cell i covers
// world x in [i - 5.5, i - 4.5).
auto strip(std::vector<VisibilityState> states,
           std::uint64_t version) -> VisibilityService::Snapshot {
  VisibilityService::Snapshot snapshot;
  snapshot.initialized = true;
  snapshot.version = version;
  snapshot.width = static_cast<int>(states.size());
  snapshot.height = 1;
  snapshot.tile_size = 1.0F;
  snapshot.half_width = static_cast<float>(states.size()) * 0.5F - 0.5F;
  snapshot.half_height = 0.0F;
  for (const auto state : states) {
    snapshot.cells.push_back(static_cast<std::uint8_t>(state));
  }
  return snapshot;
}

auto prop(std::uint64_t id, WorldProp::Type type, float x) -> WorldProp {
  WorldProp p;
  p.id = id;
  p.type = type;
  p.x = x;
  return p;
}

auto position_of(const WorldProp& p) -> QVector3D {
  return {p.x, 0.0F, p.z};
}

auto ids(const std::vector<WorldProp>& props) -> std::vector<std::uint64_t> {
  std::vector<std::uint64_t> out;
  for (const auto& p : props) {
    out.push_back(p.id);
  }
  std::sort(out.begin(), out.end());
  return out;
}

constexpr auto V = VisibilityState::Visible;
constexpr auto E = VisibilityState::Explored;
constexpr auto U = VisibilityState::Unseen;

class RememberedWorldPropsTest : public ::testing::Test {
protected:
  // Cells 0-1 seen now, 2-3 explored earlier, 4-5 never seen.
  VisibilityService::Snapshot m_view = strip({V, V, E, E, U, U}, 1);
  // A tree in each band: x = -2.5 (seen), -0.5 (explored), 1.5 (unexplored).
  std::vector<WorldProp> m_live = {prop(1, WorldProp::Type::PineTree, -2.5F),
                                   prop(2, WorldProp::Type::OliveTree, -0.5F),
                                   prop(3, WorldProp::Type::IronOre, 1.5F)};
  RememberedWorldProps m_memory;

  auto sync(std::uint64_t revision, std::uint64_t map = 1) -> bool {
    return m_memory.sync(m_live, revision, map, &m_view, position_of);
  }
};

TEST_F(RememberedWorldPropsTest, AResourceWorkedOutOfSightStaysDrawnUntilSeen) {
  ASSERT_TRUE(sync(10));
  EXPECT_EQ(ids(m_memory.props()), (std::vector<std::uint64_t>{1, 2, 3}));

  std::erase_if(m_live, [](const WorldProp& p) { return p.id == 2; });
  EXPECT_TRUE(sync(11));
  EXPECT_EQ(ids(m_memory.props()), (std::vector<std::uint64_t>{1, 2, 3}))
      << "the olive tree was felled where the player cannot see; the fog must not "
         "tell them";
  EXPECT_EQ(m_memory.remembered_count(), 1U);

  EXPECT_FALSE(sync(11)) << "nothing changed: no rebuild";

  m_view = strip({V, V, V, V, U, U}, 2);
  EXPECT_TRUE(sync(11));
  EXPECT_EQ(ids(m_memory.props()), (std::vector<std::uint64_t>{1, 3}))
      << "once the stump is in sight the tree is gone";
  EXPECT_EQ(m_memory.remembered_count(), 0U);
}

TEST_F(RememberedWorldPropsTest, AResourceWorkedInSightDisappearsAtOnce) {
  ASSERT_TRUE(sync(10));
  std::erase_if(m_live, [](const WorldProp& p) { return p.id == 1; });
  EXPECT_TRUE(sync(11));
  EXPECT_EQ(ids(m_memory.props()), (std::vector<std::uint64_t>{2, 3}));
  EXPECT_EQ(m_memory.remembered_count(), 0U);
}

TEST_F(RememberedWorldPropsTest, APropRaisedOutOfSightStaysHiddenUntilSeen) {
  ASSERT_TRUE(sync(10));
  m_live.push_back(prop(9, WorldProp::Type::MagicShrine, -0.5F));
  EXPECT_TRUE(sync(11));
  EXPECT_EQ(ids(m_memory.props()), (std::vector<std::uint64_t>{1, 2, 3}))
      << "a shrine raised behind the fog must not appear through it";

  m_view = strip({V, V, V, V, U, U}, 2);
  EXPECT_TRUE(sync(11));
  EXPECT_EQ(ids(m_memory.props()), (std::vector<std::uint64_t>{1, 2, 3, 9}));
}

TEST_F(RememberedWorldPropsTest, ANewMapForgetsTheOldMemory) {
  ASSERT_TRUE(sync(10));
  std::erase_if(m_live, [](const WorldProp& p) { return p.id == 2; });
  ASSERT_TRUE(sync(11));
  ASSERT_EQ(m_memory.remembered_count(), 1U);

  m_live = {prop(20, WorldProp::Type::PineTree, -2.5F)};
  EXPECT_TRUE(sync(30, 2));
  EXPECT_EQ(ids(m_memory.props()), (std::vector<std::uint64_t>{20}))
      << "the old map's felled tree must not haunt the new one";
  EXPECT_EQ(m_memory.remembered_count(), 0U);
}

TEST_F(RememberedWorldPropsTest, WithoutFogTheLiveListIsDrawnAsIs) {
  m_view.initialized = false;
  ASSERT_TRUE(sync(10));
  std::erase_if(m_live, [](const WorldProp& p) { return p.id == 3; });
  EXPECT_TRUE(sync(11));
  EXPECT_EQ(ids(m_memory.props()), (std::vector<std::uint64_t>{1, 2}));
  EXPECT_EQ(m_memory.remembered_count(), 0U);
}

TEST_F(RememberedWorldPropsTest, OnlyHarvestableLandscapeIsRemembered) {
  m_live.push_back(prop(7, WorldProp::Type::Tent, -0.5F));
  ASSERT_TRUE(sync(10));
  std::erase_if(m_live, [](const WorldProp& p) { return p.id == 7; });
  EXPECT_TRUE(sync(11));
  EXPECT_EQ(m_memory.remembered_count(), 0U)
      << "a struck tent is not landscape; only felled or mined resources linger";
}

} // namespace
