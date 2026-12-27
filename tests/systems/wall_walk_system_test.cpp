#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/wall_walk_geometry.h"
#include "systems/movement/command_service.h"
#include "systems/navigation/wall_network_service.h"
#include "systems/navigation/wall_walk_orders.h"
#include "tests/support/walled_field.h"
#include "units/spawn_type.h"

using Engine::Core::EntityID;
using Engine::Core::MovementComponent;
using Engine::Core::WallWalkerComponent;
using Game::Systems::CommandService;
using Game::Systems::PlanarPoint;
using Game::Units::SpawnType;
using TestSupport::WalledField;

namespace WW = Game::Systems::WallWalk;

namespace {

constexpr int k_owner = WalledField::k_defender;
constexpr float k_up = WW::k_deck_height;
constexpr float k_down = 0.0F;

// The owner's wall along x, his town behind it.
class WallWalkSystemTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_field.place(SpawnType::Home, {.x = 0.0F, .z = 20.0F}, k_owner);
  }

  // A place on the walk behind the piece of wall at this x.
  static auto on_the_walk(float x) -> PlanarPoint {
    return {.x = x, .z = WW::k_deck_lane};
  }
  // The only place from where the walk is reached.
  auto the_stair() -> const Game::Systems::WallWalkNetwork::Place& {
    auto const& places = m_field.walks().places();
    return *std::ranges::find_if(
        places, [](const auto& place) { return place.piece.has_access(); });
  }
  auto all_arrive(EntityID company, float height, float seconds) -> bool {
    return m_field.runs_until(seconds, [&] {
      auto const& movement = *m_field.world().try_get<MovementComponent>(company);
      return m_field.all_stand_at(company, height) && !movement.get_sent_to();
    });
  }

  WalledField m_field;
};

} // namespace

TEST_F(WallWalkSystemTest, ACompanyGoesUpTheStairOfItsOwnWall) {
  m_field.wall_along_x({.x = -10.0F, .z = 0.0F}, 14, k_owner);
  auto const company =
      m_field.place(SpawnType::Swordsman, {.x = 3.0F, .z = 9.0F}, k_owner);
  m_field.send(company, on_the_walk(8.0F));

  EXPECT_TRUE(all_arrive(company, k_up, 12.0F));
  EXPECT_NEAR(m_field.at(company).x, 8.0F, 0.6F);
  EXPECT_NEAR(m_field.at(company).z, WW::k_deck_lane, 0.05F);
}

TEST_F(WallWalkSystemTest, ArchersCentreOnTheStairAndFollowANearbyNewOrder) {
  m_field.wall_along_x({.x = -10.0F, .z = 0.0F}, 14, k_owner);
  auto const archers =
      m_field.place(SpawnType::Archer, {.x = 3.0F, .z = 9.0F}, k_owner);
  m_field.runs_for(0.5F);
  // The wall face, the boards behind it and the seam between two
  // pieces are all places a player can click.
  m_field.send(archers, {.x = 0.0F, .z = 0.0F});
  ASSERT_TRUE(all_arrive(archers, k_up, 10.0F));
  EXPECT_NEAR(m_field.at(archers).x, 0.0F, 0.4F);
  for (auto const& man : m_field.men(archers)) {
    EXPECT_NEAR(man.world_z, WW::k_deck_lane, 0.05F);
    EXPECT_LT(std::abs(man.world_x), 3.4F);
  }
  m_field.send(archers, on_the_walk(2.0F));
  ASSERT_TRUE(all_arrive(archers, k_up, 3.0F));
  EXPECT_NEAR(m_field.at(archers).x, 2.0F, 0.4F);
  CommandService::send_company(m_field.world(),
                               {archers},
                               QVector3D(3.0F, 0.0F, 0.0F),
                               Game::Systems::MoveOrderKind::PlayerMove);
  ASSERT_TRUE(all_arrive(archers, k_up, 3.0F));
  EXPECT_NEAR(m_field.at(archers).x, 3.0F, 0.4F);
}

TEST_F(WallWalkSystemTest, AShortWallKeepsTheWholeFileOffTheLanding) {
  m_field.wall_along_x({.x = 0.0F, .z = 0.0F}, 3, k_owner);
  auto const archers =
      m_field.place(SpawnType::Archer, {.x = 1.0F, .z = 9.0F}, k_owner);
  m_field.runs_for(0.5F);
  m_field.send(archers, {.x = 1.0F, .z = 0.0F});
  ASSERT_TRUE(all_arrive(archers, k_up, 10.0F));
  EXPECT_NEAR(m_field.at(archers).x, 2.0F, 0.4F);
  for (auto const& man : m_field.men(archers)) {
    EXPECT_GE(man.world_z, WW::k_deck_inner_edge);
    EXPECT_LE(man.world_z, WW::k_deck_outer_edge);
  }
}

TEST_F(WallWalkSystemTest, AnIsolatedPanelUsesTheAvailableWidthOfTheBoards) {
  m_field.wall_along_x({.x = 0.0F, .z = 0.0F}, 1, k_owner);
  auto const company =
      m_field.place(SpawnType::Archer, {.x = 3.0F, .z = 9.0F}, k_owner);
  m_field.runs_for(0.5F);
  m_field.send(company, on_the_walk(0.0F));
  ASSERT_TRUE(all_arrive(company, k_up, 10.0F));
  m_field.runs_for(0.5F);
  auto const soldiers = m_field.men(company);
  ASSERT_GT(soldiers.size(), 1U);
  for (auto const& man : soldiers) {
    EXPECT_LT(std::abs(man.world_x), WW::k_piece_half_length);
    EXPECT_GE(man.world_z, WW::k_deck_inner_edge);
    EXPECT_LE(man.world_z, WW::k_deck_outer_edge);
    for (auto const& other : soldiers) {
      if (other.slot_index < man.slot_index) {
        EXPECT_GT(std::hypot(man.world_x - other.world_x, man.world_z - other.world_z),
                  0.18F);
      }
    }
  }
}

TEST_F(WallWalkSystemTest, NobodyJumpsOnTheWayUpAndDown) {
  constexpr float k_fastest_step = 0.45F;
  m_field.wall_along_x({.x = -10.0F, .z = 0.0F}, 14, k_owner);
  auto const company =
      m_field.place(SpawnType::Archer, {.x = 3.0F, .z = 9.0F}, k_owner);
  m_field.runs_for(0.5F);

  std::map<std::uint16_t, Engine::Core::FormationSoldierPresentation> before;
  float furthest = 0.0F;
  auto const look = [&] {
    for (auto const& man : m_field.men(company)) {
      if (auto const last = before.find(man.slot_index); last != before.end()) {
        furthest = std::max(furthest,
                            std::hypot(man.world_x - last->second.world_x,
                                       man.world_z - last->second.world_z,
                                       man.elevation - last->second.elevation));
      }
      before.insert_or_assign(man.slot_index, man);
    }
    return false;
  };
  m_field.send(company, on_the_walk(8.0F));
  m_field.runs_until(45.0F, look);
  EXPECT_TRUE(m_field.all_stand_at(company, k_up));
  m_field.send(company, {.x = 0.0F, .z = 14.0F});
  m_field.runs_until(45.0F, look);
  EXPECT_TRUE(m_field.all_stand_at(company, k_down));
  EXPECT_LT(furthest, k_fastest_step);
}

TEST_F(WallWalkSystemTest, ItWalksAlongTheWallAndLeavesItWhereItsOrderLeads) {
  m_field.wall_along_x({.x = -16.0F, .z = 0.0F}, 17, k_owner);
  auto const company =
      m_field.place(SpawnType::Swordsman, on_the_walk(-12.0F), k_owner);
  m_field.world().emplace<WallWalkerComponent>(company);
  m_field.runs_for(0.5F);
  ASSERT_TRUE(m_field.all_stand_at(company, k_up)) << "whoever is put on a wall is up";

  m_field.send(company, on_the_walk(8.0F));
  ASSERT_TRUE(all_arrive(company, k_up, 40.0F));
  EXPECT_NEAR(m_field.at(company).x, 8.0F, 0.6F);

  m_field.send(company, {.x = 4.0F, .z = 16.0F});
  EXPECT_TRUE(all_arrive(company, k_down, 60.0F));
  EXPECT_FALSE(m_field.world().has<WallWalkerComponent>(company));
  EXPECT_LT(planar_length(m_field.at(company) - PlanarPoint{.x = 4.0F, .z = 16.0F}),
            3.0F);
}

TEST_F(WallWalkSystemTest, OneCompanyAfterTheOtherTakesTheStair) {
  m_field.wall_along_x({.x = -7.0F, .z = 0.0F}, 11, k_owner);
  ASSERT_EQ(
      std::ranges::count_if(m_field.walks().places(),
                            [](const auto& place) { return place.piece.has_access(); }),
      1);
  std::vector<EntityID> const companies{
      m_field.place(SpawnType::Swordsman, {.x = 0.0F, .z = 9.0F}, k_owner),
      m_field.place(SpawnType::Swordsman, {.x = 5.0F, .z = 9.0F}, k_owner)};
  CommandService::send_company(m_field.world(),
                               companies,
                               QVector3D(6.0F, 0.0F, WW::k_deck_lane),
                               Game::Systems::MoveOrderKind::PlayerMove);

  auto const all_up = [&] {
    return std::ranges::all_of(companies, [&](EntityID company) {
      return m_field.all_stand_at(company, k_up);
    });
  };
  EXPECT_TRUE(m_field.runs_until(20.0F, all_up));
  EXPECT_GT(planar_length(m_field.at(companies[0]) - m_field.at(companies[1])), 5.0F)
      << "two companies stand on the same boards";
}

TEST_F(WallWalkSystemTest, SeparateOrdersReserveTheBoardsBeforeAnyoneReachesTheStair) {
  m_field.wall_along_x({.x = -10.0F, .z = 0.0F}, 14, k_owner);
  auto const first = m_field.place(SpawnType::Archer, {.x = 0.0F, .z = 13.0F}, k_owner);
  auto const second =
      m_field.place(SpawnType::Archer, {.x = 6.0F, .z = 13.0F}, k_owner);
  auto const target = QVector3D(0.0F, 0.0F, WW::k_deck_lane);
  CommandService::send_company(
      m_field.world(), {first}, target, Game::Systems::MoveOrderKind::PlayerMove);
  auto const plan = CommandService::plan_ground_move(m_field.world(), {second}, target);
  ASSERT_EQ(plan.wall_climbing, 1U);
  ASSERT_EQ(plan.member_slots.size(), 1U);
  EXPECT_GE(std::abs(plan.member_slots.front().position.x()), 5.9F);
  // Repeating the first order must leave that company's own post available.
  auto const repeat =
      CommandService::plan_ground_move(m_field.world(), {first}, target);
  ASSERT_EQ(repeat.member_slots.size(), 1U);
  EXPECT_NEAR(repeat.member_slots.front().position.x(), 0.0F, 0.1F);
}

TEST_F(WallWalkSystemTest, CalledOffHalfWayUpItsMenComeDownAgain) {
  m_field.wall_along_x({.x = -10.0F, .z = 0.0F}, 14, k_owner);
  auto const company =
      m_field.place(SpawnType::Swordsman, {.x = 3.0F, .z = 9.0F}, k_owner);
  m_field.send(company, on_the_walk(8.0F));
  ASSERT_TRUE(m_field.runs_until(40.0F, [&] {
    return std::ranges::any_of(m_field.men(company),
                               [](const auto& man) { return man.elevation > 1.5F; });
  }));

  m_field.send(company, {.x = 0.0F, .z = 16.0F});
  EXPECT_TRUE(all_arrive(company, k_down, 40.0F));
}

TEST_F(WallWalkSystemTest, WhenItsStairFallsNobodyIsLeftInTheAir) {
  m_field.wall_along_x({.x = -10.0F, .z = 0.0F}, 14, k_owner);
  auto const company =
      m_field.place(SpawnType::Archer, {.x = 3.0F, .z = 9.0F}, k_owner);
  m_field.send(company, on_the_walk(8.0F));
  ASSERT_TRUE(m_field.runs_until(40.0F, [&] {
    return std::ranges::any_of(m_field.men(company), [](const auto& man) {
      return man.elevation > k_up - 0.1F;
    });
  }));

  m_field.world().destroy_entity(the_stair().wall);
  Game::Systems::WallNetworkService::refresh_world(m_field.world());
  m_field.runs_for(3.0F);
  for (auto const& man : m_field.men(company)) {
    bool const on_a_step_of_another = man.elevation > 0.1F && man.elevation < k_up;
    EXPECT_TRUE(!on_a_step_of_another ||
                m_field.world().has<WallWalkerComponent>(company))
        << "man " << man.slot_index << " hangs at " << man.elevation;
  }
  EXPECT_TRUE(m_field.runs_until(90.0F, [&] {
    return m_field.all_stand_at(company, k_up);
  })) << "the rest take the next stair";
}

TEST_F(WallWalkSystemTest, ACompanyClimbsALadderWhereThereIsNoRoomForAStair) {
  // Two houses against the wall leave three metres between them.
  m_field.wall_along_x({.x = -2.0F, .z = 0.0F}, 3, k_owner);
  for (float const x : {-4.6F, 4.6F}) {
    m_field.place(SpawnType::Home, {.x = x, .z = 3.2F}, k_owner);
  }
  Game::Systems::WallNetworkService::refresh_world(m_field.world());
  ASSERT_TRUE(
      WW::is_wall_walk_without_access(m_field.world(), k_owner, on_the_walk(0.0F)));
  EXPECT_FALSE(WW::wall_walk_order_at(m_field.world(), k_owner, on_the_walk(0.0F)));

  auto const ladder = Game::Systems::WallNetworkService::find_ladder_placement(
      m_field.world(), k_owner, 0.0F, 2.4F);
  ASSERT_TRUE(ladder.valid) << ladder.failure_reason;
  m_field.place(SpawnType::WallLadder,
                {.x = ladder.x, .z = ladder.z},
                k_owner,
                ladder.rotation_y);
  EXPECT_TRUE(WW::wall_walk_order_at(m_field.world(), k_owner, on_the_walk(0.0F)));

  auto const commander =
      m_field.place(SpawnType::RomanFieldCommander, {.x = 0.0F, .z = 10.0F}, k_owner);
  m_field.send(commander, on_the_walk(0.0F));
  EXPECT_TRUE(m_field.runs_until(40.0F, [&] {
    return std::abs(
               Engine::Core::height_over_ground(m_field.world().registry(), commander) -
               k_up) < 0.05F;
  }));
}

TEST_F(WallWalkSystemTest, AFullWallAndRidersLeaveCompaniesWaitingAtItsFoot) {
  // Room for one company, not for two.
  m_field.wall_along_x({.x = 0.0F, .z = 0.0F}, 3, k_owner);
  std::vector<EntityID> const units{
      m_field.place(SpawnType::Swordsman, {.x = 1.0F, .z = 12.0F}, k_owner),
      m_field.place(SpawnType::Swordsman, {.x = 5.0F, .z = 12.0F}, k_owner),
      m_field.place(SpawnType::HorseSpearman, {.x = 9.0F, .z = 12.0F}, k_owner)};

  auto const plan = CommandService::plan_ground_move(
      m_field.world(), units, QVector3D(2.0F, 0.0F, WW::k_deck_lane));
  ASSERT_EQ(plan.member_slots.size(), 3U);
  EXPECT_EQ(plan.wall_climbing, 1U);
  EXPECT_EQ(plan.wall_full, 1U);
  EXPECT_EQ(plan.wall_cannot_climb, 1U);
  for (auto const& slot : plan.member_slots) {
    bool const on_the_wall = std::abs(slot.position.z() - WW::k_deck_lane) < 0.01F;
    EXPECT_TRUE(on_the_wall || slot.position.z() > WW::k_deck_outer_edge + 1.0F)
        << "a company left below was not sent to the town side of the wall";
  }
}
