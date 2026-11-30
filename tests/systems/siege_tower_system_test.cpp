#include <cmath>
#include <gtest/gtest.h>
#include <memory>

#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/wall_walk_geometry.h"
#include "core/world.h"
#include "map/map_transformer.h"
#include "map/terrain_service.h"
#include "systems/building_collision_registry.h"
#include "systems/movement/command_service.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/wall_walk_orders.h"
#include "systems/navigation/wall_walk_path.h"
#include "systems/owner_registry.h"
#include "systems/siege_tower_system.h"
#include "units/factory.h"
#include "units/spawn_type.h"

using namespace Engine::Core;
using namespace Game::Systems;

namespace {

constexpr int k_defender = 1;
constexpr int k_attacker = 2;

class SiegeTowerSystemTest : public ::testing::Test {
protected:
  void SetUp() override {
    BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    NavGrid::initialize(33, 33);
    auto& owners = OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(k_defender, OwnerType::Player, "Defender");
    owners.register_owner_with_id(k_attacker, OwnerType::AI, "Attacker");
    owners.set_owner_team(k_defender, 1);
    owners.set_owner_team(k_attacker, 2);
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);
    Game::Map::MapTransformer::setFactoryRegistry(m_factory);
  }

  void TearDown() override {
    Game::Map::MapTransformer::setFactoryRegistry(nullptr);
    OwnerRegistry::instance().clear();
    BuildingCollisionRegistry::instance().clear();
  }

  static auto
  make_wall(World& world, float x, float z, int owner, bool stair = false) -> Entity* {
    auto* entity = world.create_entity();
    entity->add_component<TransformComponent>(x, 0.0F, z);
    entity->add_component<RenderableComponent>();
    auto* unit = entity->add_component<UnitComponent>(800, 800, 0.0F, 0.0F);
    unit->owner_id = owner;
    unit->spawn_type = Game::Units::SpawnType::WallSegment;
    entity->add_component<BuildingComponent>();
    auto* wall = entity->add_component<WallSegmentComponent>();
    wall->connection_mask = 0b1010U;
    wall->inner_z = 1;
    wall->has_stair = stair;
    return entity;
  }

  auto make_swordsman(World& world, float x, float z, int owner) -> Entity* {
    Game::Units::SpawnParams params;
    params.position = QVector3D(x, 0.0F, z);
    params.player_id = owner;
    params.spawn_type = Game::Units::SpawnType::Swordsman;
    params.nation_id = Game::Systems::NationID::RomanRepublic;
    params.is_initial_spawn = false;
    auto unit = m_factory->create(params.spawn_type, world, params);
    return unit ? world.get_entity(unit->id()) : nullptr;
  }

  auto make_tower(World& world, float x, float z) -> Entity* {
    Game::Units::SpawnParams params;
    params.position = QVector3D(x, 0.0F, z);
    params.player_id = k_attacker;
    params.spawn_type = Game::Units::SpawnType::SiegeTower;
    params.nation_id = Game::Systems::NationID::Carthage;
    params.is_initial_spawn = false;
    auto unit = m_factory->create(params.spawn_type, world, params);
    return unit ? world.get_entity(unit->id()) : nullptr;
  }

  static auto find_walker(World& world) -> Entity* {
    auto walkers = world.view<WallWalkerComponent>();
    if (walkers.begin() == walkers.end()) {
      return nullptr;
    }
    auto [id, walker] = *walkers.begin();
    (void)walker;
    return world.get_entity(id);
  }

  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
};

} // namespace

namespace WW = Game::Systems::WallWalk;

TEST_F(SiegeTowerSystemTest, TowerDrivesUpBetweenTwoPostsAndDropsItsBridge) {
  World world;
  for (int i = 0; i < 6; ++i) {
    make_wall(world, -6.0F + 2.0F * static_cast<float>(i), 0.0F, k_defender);
  }
  auto* tower = make_tower(world, -3.2F, -4.0F);
  ASSERT_NE(tower, nullptr);

  SiegeTowerSystem system;
  system.update(&world, 0.1F);

  auto* state = tower->get_component<SiegeTowerComponent>();
  ASSERT_NE(state, nullptr);
  EXPECT_EQ(state->state, SiegeTowerComponent::State::Approaching);
  EXPECT_NEAR(state->dock_x, -3.0F, 1.0e-4F);
  EXPECT_NEAR(state->dock_z, -1.8F, 1.0e-4F);
  EXPECT_TRUE(state->garrison_aboard);
  EXPECT_EQ(find_walker(world), nullptr);

  auto* transform = tower->get_component<TransformComponent>();
  transform->position.x = state->dock_x;
  transform->position.z = state->dock_z;
  system.update(&world, 0.1F);
  EXPECT_EQ(state->state, SiegeTowerComponent::State::Docked);

  for (int i = 0; i < 40; ++i) {
    system.update(&world, 0.1F);
  }
  EXPECT_FLOAT_EQ(state->ramp, 1.0F);
  EXPECT_FALSE(state->garrison_aboard);

  EXPECT_EQ(find_walker(world), nullptr);
}

TEST_F(SiegeTowerSystemTest, EscortClimbsTheDockedTowerAndCrossesTheBridge) {
  World world;
  for (int i = 0; i < 6; ++i) {
    make_wall(world, -6.0F + 2.0F * static_cast<float>(i), 0.0F, k_defender);
  }
  auto* tower = make_tower(world, -3.0F, -1.8F);
  ASSERT_NE(tower, nullptr);
  auto* escort = make_swordsman(world, -3.0F, -7.0F, k_attacker);
  ASSERT_NE(escort, nullptr);

  SiegeTowerSystem towers;
  WallWalkSystem walks;
  for (int i = 0; i < 40; ++i) {
    towers.update(&world, 0.1F);
  }
  auto* state = tower->get_component<SiegeTowerComponent>();
  ASSERT_EQ(state->state, SiegeTowerComponent::State::Docked);
  EXPECT_FLOAT_EQ(state->ramp, 1.0F);

  auto const* approach = escort->get_component<WallWalkerComponent>();
  ASSERT_NE(approach, nullptr);
  EXPECT_EQ(approach->phase, WallWalkerComponent::Phase::Approaching);
  EXPECT_EQ(approach->tower_id, tower->get_id());

  auto* transform = escort->get_component<TransformComponent>();
  transform->position.x = -3.0F;
  transform->position.z = -1.8F - 2.1F;
  escort->get_component<MovementComponent>()->stop();
  walks.update(&world, 0.1F);

  auto const* boarding = escort->get_component<WallWalkerComponent>();
  ASSERT_NE(boarding, nullptr);
  EXPECT_EQ(boarding->phase, WallWalkerComponent::Phase::Boarding);
  EXPECT_NEAR(boarding->crest_x, -3.0F, 1.0e-3F);
  EXPECT_NEAR(boarding->crest_z, 0.0F, 1.0e-3F);

  EXPECT_LT(boarding->base_z, boarding->door_z);
  EXPECT_NEAR(transform->position.z, WW::k_deck_lane, 1.0e-3F);
  ASSERT_FALSE(boarding->path.empty());
  EXPECT_TRUE(WW::segment_is_steep(boarding->path[boarding->path.size() - 4]));

  int walkers = 0;
  for (auto [id, w] : world.view<WallWalkerComponent>()) {
    (void)id;
    (void)w;
    ++walkers;
  }
  EXPECT_EQ(walkers, 1);
}

TEST_F(SiegeTowerSystemTest, TroopClimbsALadderWhereTheWallHasNoStair) {
  World world;
  for (int i = 0; i < 8; ++i) {
    make_wall(world, -8.0F + 2.0F * static_cast<float>(i), 0.0F, k_defender);
  }

  auto* ladder = world.create_entity();
  ladder->add_component<TransformComponent>(
      -2.0F, 0.0F, WW::k_deck_outer_edge + WW::k_ladder_run * 0.5F);
  auto* ladder_unit = ladder->add_component<UnitComponent>(160, 160, 0.0F, 0.0F);
  ladder_unit->owner_id = k_defender;
  ladder_unit->spawn_type = Game::Units::SpawnType::WallLadder;
  for (auto [id, wall, wt] :
       world.view<WallSegmentComponent, const TransformComponent>()) {
    (void)id;
    if (std::abs(wt.position.x + 2.0F) < 0.1F) {
      wall.ladder = WallSegmentComponent::Ladder::Standing;
      wall.ladder_id = ladder->get_id();
    }
  }
  auto* troop = make_swordsman(world, -2.0F, 6.0F, k_defender);
  ASSERT_NE(troop, nullptr);
  CommandService::move_unit(world, troop->get_id(), {-2.0F, 0.0F, WW::k_deck_lane});

  WallWalkSystem walks;
  walks.update(&world, 0.1F);
  auto const* walker = troop->get_component<WallWalkerComponent>();
  ASSERT_NE(walker, nullptr);
  EXPECT_EQ(walker->phase, WallWalkerComponent::Phase::Approaching);
  auto const approach = WW::ladder_approach(-2.0F, 0.0F, 0, 1);
  EXPECT_NEAR(troop->get_component<MovementComponent>()->get_requested_goal_z(),
              approach.z,
              0.01F);

  auto* transform = troop->get_component<TransformComponent>();
  transform->position.x = approach.x;
  transform->position.z = approach.z;
  troop->get_component<MovementComponent>()->stop();
  bool steep_seen = false;
  float highest = 0.0F;
  for (int i = 0; i < 120; ++i) {
    walks.update(&world, 0.1F);
    auto const* w = troop->get_component<WallWalkerComponent>();
    ASSERT_NE(w, nullptr);
    highest = std::max(highest, w->elevation);
    auto const point =
        WW::project_onto_path(w->path, transform->position.x, transform->position.z);
    steep_seen = steep_seen || point.steep;
  }
  EXPECT_TRUE(steep_seen);
  EXPECT_FLOAT_EQ(highest, WW::k_deck_height);
  EXPECT_EQ(troop->get_component<WallWalkerComponent>()->phase,
            WallWalkerComponent::Phase::OnDeck);
}

TEST_F(SiegeTowerSystemTest, TowerIgnoresItsOwnWalls) {
  World world;
  for (int i = 0; i < 4; ++i) {
    make_wall(world, -4.0F + 2.0F * static_cast<float>(i), 0.0F, k_attacker);
  }
  auto* tower = make_tower(world, -3.0F, -2.6F);
  ASSERT_NE(tower, nullptr);
  SiegeTowerSystem system;
  system.update(&world, 0.1F);
  EXPECT_EQ(tower->get_component<SiegeTowerComponent>()->state,
            SiegeTowerComponent::State::Rolling);
  EXPECT_EQ(find_walker(world), nullptr);
}

TEST_F(SiegeTowerSystemTest, TowerInsideTheTownDoesNotDock) {
  World world;
  for (int i = 0; i < 4; ++i) {
    make_wall(world, -4.0F + 2.0F * static_cast<float>(i), 0.0F, k_defender);
  }
  auto* tower = make_tower(world, -3.0F, 2.6F);
  ASSERT_NE(tower, nullptr);
  SiegeTowerSystem system;
  system.update(&world, 0.1F);
  EXPECT_EQ(tower->get_component<SiegeTowerComponent>()->state,
            SiegeTowerComponent::State::Rolling);
}

TEST_F(SiegeTowerSystemTest, WallWalkerFollowsTheBalconyAndLeavesByTheStair) {
  World world;
  for (int i = 0; i < 8; ++i) {
    make_wall(world, -8.0F + 2.0F * static_cast<float>(i), 0.0F, k_defender, i == 6);
  }
  auto* troop = make_swordsman(world, -6.0F, WW::k_deck_lane, k_defender);
  ASSERT_NE(troop, nullptr);
  auto* walker = troop->add_component<WallWalkerComponent>();
  walker->wall_id = 0;
  for (auto [id, unit] : world.view<UnitComponent>()) {
    if (unit.spawn_type == Game::Units::SpawnType::WallSegment &&
        std::abs(world.try_get<TransformComponent>(id)->position.x + 6.0F) < 0.01F) {
      walker->wall_id = id;
    }
  }
  ASSERT_NE(walker->wall_id, 0U);

  WallWalkSystem walkers;
  auto* movement = troop->get_component<MovementComponent>();
  auto* transform = troop->get_component<TransformComponent>();
  movement->engage_manual_move(2.0F, WW::k_deck_lane);
  for (int i = 0; i < 200; ++i) {
    walkers.update(&world, 0.1F);
  }
  EXPECT_NEAR(transform->position.x, 2.0F, 0.05F);
  EXPECT_NEAR(transform->position.z, WW::k_deck_lane, 0.01F);
  EXPECT_FLOAT_EQ(troop->get_component<WallWalkerComponent>()->elevation,
                  WW::k_deck_height);
  EXPECT_EQ(troop->get_component<UnitComponent>()->formation_files_override, 0)
      << "a walker that never climbed keeps whatever files it was given";

  Game::Systems::CommandService::move_unit(world, troop->get_id(), {4.0F, 0.0F, 14.0F});
  bool descended = false;
  bool leaving = false;
  float lowest = WW::k_deck_height;

  for (int i = 0; i < 800 && troop->has_component<WallWalkerComponent>(); ++i) {
    walkers.update(&world, 0.1F);
    if (auto const* w = troop->get_component<WallWalkerComponent>()) {
      descended = descended || w->phase == WallWalkerComponent::Phase::Descending;
      leaving = leaving || w->phase == WallWalkerComponent::Phase::Leaving;
      lowest = std::min(lowest, w->elevation);
    }
  }
  EXPECT_TRUE(descended);
  EXPECT_TRUE(leaving);
  EXPECT_FALSE(troop->has_component<WallWalkerComponent>());
  EXPECT_LT(lowest, 0.2F);
  auto const foot = WW::stair_foot(4.0F, 0.0F, 0, 1);
  EXPECT_NEAR(transform->position.x, foot.x, 0.05F);
  EXPECT_NEAR(transform->position.z, foot.z, 0.05F);
}

TEST_F(SiegeTowerSystemTest, TroopOrderedOntoItsOwnWallClimbsTheStair) {
  World world;
  for (int i = 0; i < 8; ++i) {
    make_wall(world, -8.0F + 2.0F * static_cast<float>(i), 0.0F, k_defender, i == 2);
  }
  auto* troop = make_swordsman(world, 3.0F, 6.0F, k_defender);
  ASSERT_NE(troop, nullptr);
  Game::Systems::CommandService::move_unit(
      world, troop->get_id(), {3.0F, 0.0F, WW::k_deck_lane});

  WallWalkSystem walkers;
  walkers.update(&world, 0.1F);
  auto* walker = troop->get_component<WallWalkerComponent>();
  ASSERT_NE(walker, nullptr);
  EXPECT_EQ(walker->phase, WallWalkerComponent::Phase::Approaching);

  auto const foot = WW::stair_foot(-4.0F, 0.0F, 0, 1);
  auto* transform = troop->get_component<TransformComponent>();
  transform->position.x = foot.x;
  transform->position.z = foot.z;
  walkers.update(&world, 0.1F);
  EXPECT_EQ(walker->phase, WallWalkerComponent::Phase::Climbing);
  EXPECT_EQ(troop->get_component<UnitComponent>()->formation_files_override, 1);

  for (int i = 0; i < 300; ++i) {
    walkers.update(&world, 0.1F);
  }
  walker = troop->get_component<WallWalkerComponent>();
  ASSERT_NE(walker, nullptr);
  EXPECT_EQ(walker->phase, WallWalkerComponent::Phase::OnDeck);
  EXPECT_FLOAT_EQ(walker->elevation, WW::k_deck_height);
  EXPECT_NEAR(transform->position.x, 2.0F, 0.15F);
  EXPECT_NEAR(transform->position.z, WW::k_deck_lane, 0.01F);
}

TEST_F(SiegeTowerSystemTest, TwoCompaniesOrderedTogetherBothHeadForTheStair) {
  World world;
  for (int i = 0; i < 8; ++i) {
    make_wall(world, -8.0F + 2.0F * static_cast<float>(i), 0.0F, k_defender, i == 2);
  }
  auto* first = make_swordsman(world, 1.0F, 8.0F, k_defender);
  auto* second = make_swordsman(world, 5.0F, 8.0F, k_defender);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  std::vector<EntityID> const units{first->get_id(), second->get_id()};

  auto const plan =
      CommandService::plan_ground_move(world, units, {5.0F, 0.0F, WW::k_deck_lane});
  ASSERT_EQ(plan.member_slots.size(), 2U);
  for (auto const& slot : plan.member_slots) {
    EXPECT_NEAR(slot.position.z(), WW::k_deck_lane, 0.01F);
    EXPECT_GE(slot.position.x(), -9.05F);
    EXPECT_LE(slot.position.x(), 7.05F) << "a post fell off the end of the wall";
  }
  CommandService::move_units(
      world,
      units,
      plan.target_positions(),
      {.kind = MoveOrderKind::FormationMove, .prefer_own_routes = true});

  WallWalkSystem walkers;
  walkers.update(&world, 0.1F);
  EXPECT_TRUE(first->has_component<WallWalkerComponent>());
  EXPECT_TRUE(second->has_component<WallWalkerComponent>());
}

TEST_F(SiegeTowerSystemTest, AFullWallAndRidersLeaveCompaniesWaitingAtItsFoot) {
  World world;
  // Three segments: room for one company's file, not two.
  for (int i = 0; i < 3; ++i) {
    make_wall(world, 2.0F * static_cast<float>(i), 0.0F, k_defender, i == 1);
  }
  auto* first = make_swordsman(world, 1.0F, 8.0F, k_defender);
  auto* second = make_swordsman(world, 3.0F, 8.0F, k_defender);
  Game::Units::SpawnParams params;
  params.position = QVector3D(5.0F, 0.0F, 8.0F);
  params.player_id = k_defender;
  params.spawn_type = Game::Units::SpawnType::HorseSpearman;
  params.nation_id = Game::Systems::NationID::RomanRepublic;
  params.is_initial_spawn = false;
  auto rider = m_factory->create(params.spawn_type, world, params);
  ASSERT_NE(first, nullptr);
  ASSERT_NE(second, nullptr);
  ASSERT_NE(rider, nullptr);
  std::vector<EntityID> const units{first->get_id(), second->get_id(), rider->id()};

  auto const plan =
      CommandService::plan_ground_move(world, units, {2.0F, 0.0F, WW::k_deck_lane});
  ASSERT_EQ(plan.member_slots.size(), 3U);
  EXPECT_EQ(plan.wall_climbing, 1U);
  EXPECT_EQ(plan.wall_full, 1U)
      << "the second company was stacked onto the same planks";
  EXPECT_EQ(plan.wall_cannot_climb, 1U);
  int on_deck = 0;
  for (auto const& slot : plan.member_slots) {
    if (std::abs(slot.position.z() - WW::k_deck_lane) < 0.01F) {
      ++on_deck;
    } else {
      EXPECT_GT(slot.position.z(), WW::k_deck_outer_edge + 1.0F)
          << "a company left below was not sent to the town face of the wall";
    }
  }
  EXPECT_EQ(on_deck, 1);

  EXPECT_TRUE(Game::Systems::WallWalk::wall_walk_posts(
                  world, k_defender, 2.0F, WW::k_deck_lane, 2U, {})
                  .size() == 1U);
}

TEST_F(SiegeTowerSystemTest, AWallWithNoStairSaysSo) {
  World world;
  for (int i = 0; i < 3; ++i) {
    make_wall(world, 2.0F * static_cast<float>(i), 0.0F, k_defender);
  }
  for (int i = 0; i < 3; ++i) {
    make_wall(world, 20.0F + 2.0F * static_cast<float>(i), 0.0F, k_defender, i == 1);
  }
  EXPECT_TRUE(Game::Systems::WallWalk::is_wall_walk_without_access(
      world, k_defender, 2.0F, WW::k_deck_lane));
  EXPECT_FALSE(Game::Systems::WallWalk::wall_walk_order_at(
      world, k_defender, 2.0F, WW::k_deck_lane));
  EXPECT_TRUE(Game::Systems::WallWalk::wall_walk_order_at(
      world, k_defender, 22.0F, WW::k_deck_lane));
}

TEST(WallWalkGeometryTest, BalconyOrdersCoverTheRunButNotTheFieldOutside) {
  EXPECT_TRUE(WW::is_wall_walk_order(0.0F, 0.0F, 0, 1, 0.9F, WW::k_deck_lane));
  EXPECT_TRUE(WW::is_wall_walk_order(0.0F, 0.0F, 0, 1, -0.3F, 0.1F));
  EXPECT_FALSE(WW::is_wall_walk_order(0.0F, 0.0F, 0, 1, 0.0F, -1.2F));
  EXPECT_FALSE(WW::is_wall_walk_order(0.0F, 0.0F, 0, 1, 0.0F, 2.0F));
  EXPECT_FALSE(WW::is_wall_walk_order(0.0F, 0.0F, 0, 1, 1.6F, WW::k_deck_lane));
}

TEST(WallWalkGeometryTest, ProjectionCarriesTheWalkingHeight) {
  std::vector<WallWalkSegment> path{{0.0F, 0.0F, 0.0F, 0.0F, 2.0F, 2.0F},
                                    {0.0F, 2.0F, 2.0F, 4.0F, 2.0F, 2.0F}};
  auto const mid = WW::project_onto_path(path, 0.4F, 1.0F);
  ASSERT_TRUE(mid.valid);
  EXPECT_NEAR(mid.x, 0.0F, 1.0e-5F);
  EXPECT_NEAR(mid.y, 1.0F, 1.0e-5F);
  auto const deck = WW::project_onto_path(path, 3.0F, 2.6F);
  EXPECT_NEAR(deck.z, 2.0F, 1.0e-5F);
  EXPECT_NEAR(deck.y, 2.0F, 1.0e-5F);
}
