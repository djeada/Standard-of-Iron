#include "game/systems/navigation/gate_service.h"
#include "game/systems/navigation/wall_network_service.h"
#include "tests/headless/tight_gap_navigation/fixture.h"

namespace TestSupport::Navigation {

TEST_F(TightGapNavigationTest, ScratchGateLineHalfCell) {
  open_field(30);
  auto& pf = pathfinder();
  auto place = [&](Game::Units::SpawnType type, float x, float z) {
    Game::Units::SpawnParams params;
    params.position = QVector3D(x, 0.0F, z);
    params.player_id = k_owner;
    params.spawn_type = type;
    params.nation_id = Game::Systems::NationID::RomanRepublic;
    ASSERT_NE(m_factory->create(type, m_session->world(), params), nullptr);
  };
  for (float x : {-7.0F, -5.0F, -3.0F, -1.0F, 7.0F, 9.0F, 11.0F, 13.0F}) {
    place(Game::Units::SpawnType::WallSegment, x, 0.0F);
  }
  place(Game::Units::SpawnType::WallGate, 0.0F, 0.0F);
  Game::Systems::WallNetworkService::refresh_world(m_session->world());
  pf.mark_navigation_grid_dirty();
  pf.update_navigation_grid();

  const auto origin = cell_of(QVector3D(0.0F, 0.0F, 0.0F));
  const auto lane = Game::Systems::GateService::lane_center(0.0F, 0.0F);
  EXPECT_EQ(lane, NavGrid::grid_to_world(origin));
  EXPECT_TRUE(pf.is_walkable(origin.x, origin.y));
  EXPECT_FALSE(pf.is_walkable(origin.x - 1, origin.y));
  EXPECT_FALSE(pf.is_walkable(origin.x + 1, origin.y));
}

} // namespace TestSupport::Navigation
