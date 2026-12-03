#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cstdint>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

#include "game/core/component_combat.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/save/serialization.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/combat_system/target_rules.h"
#include "game/systems/default_content.h"
#include "game/systems/forest_cover_system.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/owner_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"

namespace {

using Engine::Core::AttackComponent;
using Engine::Core::AttackTargetComponent;
using Engine::Core::EntityID;
using Engine::Core::ForestCoverComponent;
using Engine::Core::TransformComponent;
using Game::Session::SessionContext;
using Game::Systems::NavGrid;
using Game::Systems::Point;

constexpr int k_player = 1;
constexpr int k_enemy = 2;
constexpr int k_enemy_ally = 3;
constexpr int k_hider = k_enemy;
constexpr int k_watcher = k_player;
constexpr int k_map = 64;
constexpr int k_wood_x = 20;
constexpr int k_wood_z = 32;

class ForestCoverTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::initialize_default_content(
        Game::Systems::NationRegistry::instance());
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);

    Game::Map::MapDefinition map;
    map.grid.width = k_map;
    map.grid.height = k_map;
    map.grid.tile_size = 1.0F;
    map.biome.procedural_boulders_enabled = false;
    map.biome.procedural_iron_ore_enabled = false;
    map.biome.procedural_trees_enabled = false;
    Game::Map::Forest wood;
    wood.id = QStringLiteral("test_wood");
    wood.x = static_cast<float>(k_wood_x);
    wood.z = static_cast<float>(k_wood_z);
    wood.radius = 9.0F;
    map.forests.push_back(wood);
    author(map);

    m_session = std::make_unique<SessionContext>();
    m_session->world().set_presentation_enabled(false);
    m_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
    m_session->owners().register_owner_with_id(
        k_player, Game::Systems::OwnerType::Player, "carthage");
    m_session->owners().set_owner_team(k_player, 1);
    m_session->owners().register_owner_with_id(
        k_enemy, Game::Systems::OwnerType::AI, "rome");
    m_session->owners().set_owner_team(k_enemy, 2);
    m_session->owners().register_owner_with_id(
        k_enemy_ally, Game::Systems::OwnerType::AI, "rome");
    m_session->owners().set_owner_team(k_enemy_ally, 2);
    Game::Systems::initialize_default_content(m_session->nations());
    Game::Systems::register_runtime_systems(m_session->world());
    m_session->terrain().initialize(map);
    NavGrid::initialize(map.grid.width, map.grid.height);
    if (auto* pathfinder = NavGrid::get_pathfinder()) {
      pathfinder->mark_navigation_grid_dirty();
      pathfinder->update_navigation_grid();
    }
  }

  // Lets a fixture add to the map before the session is built.
  virtual void author(Game::Map::MapDefinition& map) { (void)map; }

  void TearDown() override {
    m_scope.reset();
    m_session.reset();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
  }

  static auto world_of(int grid_x, int grid_z) -> QVector3D {
    return NavGrid::grid_to_world(Point(grid_x, grid_z));
  }

  static auto in_forest_at(const QVector3D& position) -> bool {
    const Point cell = NavGrid::world_to_grid(position.x(), position.z());
    return NavGrid::get_pathfinder()->is_forest(cell.x, cell.y);
  }

  static auto region_at(const QVector3D& position) -> std::uint32_t {
    const Point cell = NavGrid::world_to_grid(position.x(), position.z());
    return NavGrid::get_pathfinder()->forest_region(cell.x, cell.y);
  }

  // The last forest cell walking east from the middle of the wood: the tree
  // line, wherever the lobed outline happens to put it on this row.
  static auto east_edge_of_the_wood() -> int {
    int edge = k_wood_x;
    while (NavGrid::get_pathfinder()->is_forest(edge + 1, k_wood_z)) {
      ++edge;
    }
    return edge;
  }

  auto
  spawn(Game::Units::SpawnType type, const QVector3D& position, int owner) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = position;
    params.player_id = owner;
    params.spawn_type = type;
    params.nation_id = owner == k_player ? Game::Systems::NationID::Carthage
                                         : Game::Systems::NationID::RomanRepublic;
    auto unit = m_factory->create(type, m_session->world(), params);
    return unit ? unit->id() : 0;
  }

  void run_for(double seconds) {
    const double step = m_session->clock().tick_seconds();
    for (double elapsed = 0.0; elapsed < seconds; elapsed += step) {
      m_session->clock().advance(step);
      while (m_session->clock().consume_tick()) {
        m_session->world().update(static_cast<float>(step));
      }
    }
  }

  auto entity(EntityID id) -> Engine::Core::Entity* {
    return m_session->world().get_entity(id);
  }

  auto cover_of(EntityID id) -> const ForestCoverComponent* {
    auto* found = entity(id);
    return found != nullptr ? found->get_component<ForestCoverComponent>() : nullptr;
  }

  auto hidden_from(EntityID id, int owner) -> bool {
    const auto* cover = cover_of(id);
    return cover != nullptr && cover->hidden_from(owner);
  }

  auto position_of(EntityID id) -> QVector3D {
    const auto& position = entity(id)->get_component<TransformComponent>()->position;
    return {position.x, position.y, position.z};
  }

  // Health as a share of the most the unit can have: stance and formation
  // bonuses raise max_health in play and scale health with it.
  auto health_of(EntityID id) -> float {
    const auto* unit = entity(id)->get_component<Engine::Core::UnitComponent>();
    return static_cast<float>(unit->health) /
           static_cast<float>(std::max(1, unit->max_health));
  }

  auto target_of(EntityID id) -> EntityID {
    auto* found = entity(id);
    const auto* target =
        found != nullptr ? found->get_component<AttackTargetComponent>() : nullptr;
    return target != nullptr ? target->target_id : 0;
  }

  void teleport(EntityID id, const QVector3D& position) {
    auto* transform = entity(id)->get_component<TransformComponent>();
    transform->position.x = position.x();
    transform->position.z = position.z();
  }

  // Keeps a unit where it was put: no chasing, no drifting into the wood.
  void hold(EntityID id) {
    auto* hold_mode =
        Engine::Core::get_or_add_component<Engine::Core::HoldModeComponent>(entity(id));
    hold_mode->active = true;
  }

  std::unique_ptr<SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
};

} // namespace

TEST_F(ForestCoverTest, AnEnemyAtTheTreeLineCannotPickOutAManJustInside) {
  const int edge = east_edge_of_the_wood();
  const QVector3D inside = world_of(edge, k_wood_z) + QVector3D(0.3F, 0.0F, 0.0F);
  const QVector3D outside = world_of(edge + 1, k_wood_z) - QVector3D(0.2F, 0.0F, 0.0F);
  ASSERT_TRUE(in_forest_at(inside));
  ASSERT_FALSE(in_forest_at(outside));
  ASSERT_LT((outside - inside).length(), 1.0F);

  const EntityID hidden = spawn(Game::Units::SpawnType::Builder, inside, k_hider);
  const EntityID watcher = spawn(Game::Units::SpawnType::Spearman, outside, k_watcher);
  ASSERT_NE(hidden, 0U);
  ASSERT_NE(watcher, 0U);
  hold(watcher);
  run_for(3.0);
  ASSERT_TRUE(in_forest_at(position_of(hidden)));
  ASSERT_FALSE(in_forest_at(position_of(watcher)));

  const auto* cover = cover_of(hidden);
  ASSERT_NE(cover, nullptr) << "a unit standing in a forest must be given cover";
  EXPECT_TRUE(cover->concealed);
  EXPECT_TRUE(cover->hidden_from(k_watcher))
      << "from outside the wood nothing inside it can be seen, however close";
  EXPECT_NE(target_of(watcher), hidden);
  EXPECT_EQ(Game::Systems::Combat::evaluate_target(
                m_session->owners(),
                k_watcher,
                entity(hidden),
                {.intent = Game::Systems::Combat::EngagementIntent::Ordered}),
            Game::Systems::Combat::TargetRefusal::Concealed)
      << "not even an explicit order may target him";
}

TEST_F(ForestCoverTest, AScoutInsideTheSameWoodFindsHimNearby) {
  const EntityID hidden =
      spawn(Game::Units::SpawnType::Archer, world_of(k_wood_x, k_wood_z), k_hider);
  const EntityID scout = spawn(
      Game::Units::SpawnType::Archer, world_of(k_wood_x + 4, k_wood_z), k_watcher);
  ASSERT_NE(hidden, 0U);
  ASSERT_NE(scout, 0U);
  ASSERT_TRUE(in_forest_at(position_of(scout)));
  run_for(6.0);

  EXPECT_FALSE(hidden_from(hidden, k_watcher))
      << "within " << Game::Systems::k_forest_spot_distance
      << " m among the same trees he is found";
  EXPECT_EQ(target_of(scout), hidden);
}

TEST_F(ForestCoverTest, AScoutDeepInTheWoodDoesNotSeeAcrossAllOfIt) {
  const EntityID hidden =
      spawn(Game::Units::SpawnType::Builder, world_of(k_wood_x, k_wood_z), k_hider);
  const EntityID scout = spawn(
      Game::Units::SpawnType::Archer, world_of(k_wood_x + 7, k_wood_z), k_watcher);
  ASSERT_NE(hidden, 0U);
  ASSERT_NE(scout, 0U);
  hold(scout);
  ASSERT_TRUE(in_forest_at(position_of(scout)))
      << "the scout must stand in the wood for this to prove anything";
  run_for(6.0);

  EXPECT_TRUE(hidden_from(hidden, k_watcher))
      << "entering one edge of a wood does not reveal everyone in it";
  EXPECT_NE(target_of(scout), hidden)
      << "an archer in bow range shot at a man it cannot see among the trees";
}

TEST_F(ForestCoverTest, HisOwnSideAndAlliesAlwaysSeeHimAndOnlyTheyAreShownHeHides) {
  const EntityID hidden =
      spawn(Game::Units::SpawnType::Archer, world_of(k_wood_x, k_wood_z), k_hider);
  ASSERT_NE(hidden, 0U);
  run_for(2.0);

  const auto* cover = cover_of(hidden);
  ASSERT_NE(cover, nullptr);
  EXPECT_FALSE(cover->hidden_from(k_hider)) << "a side always sees its own men";
  EXPECT_FALSE(cover->hidden_from(k_enemy_ally)) << "and its allies see them too";
  EXPECT_TRUE(cover->hidden_from(k_watcher));
  EXPECT_TRUE(cover->shelters_for(k_hider));
  EXPECT_TRUE(cover->shelters_for(k_enemy_ally));
  EXPECT_FALSE(cover->shelters_for(k_watcher));

  const EntityID scout = spawn(
      Game::Units::SpawnType::Velites, world_of(k_wood_x + 3, k_wood_z), k_watcher);
  ASSERT_NE(scout, 0U);
  hold(scout);
  run_for(1.0);
  ASSERT_FALSE(cover_of(hidden)->hidden_from(k_watcher));
  EXPECT_FALSE(cover_of(hidden)->shelters_for(k_watcher))
      << "an enemy that has found him is still never shown the friendly marker";
}

TEST_F(ForestCoverTest, ShootingFromTheWoodDoesNotGiveHimAway) {
  const int edge = east_edge_of_the_wood();
  const QVector3D bow_line = world_of(edge - 2, k_wood_z);
  const QVector3D road = world_of(edge + 3, k_wood_z);
  ASSERT_TRUE(in_forest_at(bow_line));
  ASSERT_FALSE(in_forest_at(road));

  const EntityID archer = spawn(Game::Units::SpawnType::Archer, bow_line, k_hider);
  const EntityID column = spawn(Game::Units::SpawnType::Spearman, road, k_watcher);
  ASSERT_NE(archer, 0U);
  ASSERT_NE(column, 0U);
  hold(archer);
  hold(column);
  const float before = health_of(column);

  bool ever_seen = false;
  for (int step = 0; step < 16; ++step) {
    run_for(0.5);
    ever_seen = ever_seen || !hidden_from(archer, k_watcher);
  }
  EXPECT_LT(health_of(column), before)
      << "the archer never shot, so this proves nothing";
  EXPECT_FALSE(ever_seen) << "loosing arrows from the trees must not mark him";
  EXPECT_TRUE(cover_of(archer)->concealed);
  EXPECT_NE(target_of(column), archer) << "the column cannot answer what it cannot see";
}

TEST_F(ForestCoverTest, LeavingTheWoodGivesTheCoverUp) {
  const EntityID hidden =
      spawn(Game::Units::SpawnType::Archer, world_of(k_wood_x, k_wood_z), k_hider);
  const EntityID watcher = spawn(
      Game::Units::SpawnType::Archer, world_of(k_wood_x + 16, k_wood_z), k_watcher);
  ASSERT_NE(hidden, 0U);
  ASSERT_NE(watcher, 0U);
  ASSERT_FALSE(in_forest_at(position_of(watcher)));
  run_for(6.0);
  ASSERT_NE(cover_of(hidden), nullptr);
  ASSERT_TRUE(cover_of(hidden)->hidden_from(k_watcher));

  const QVector3D open_ground = world_of(east_edge_of_the_wood() + 2, k_wood_z);
  ASSERT_FALSE(in_forest_at(open_ground));
  teleport(hidden, open_ground);
  run_for(2.0);
  EXPECT_FALSE(cover_of(hidden)->in_forest);
  EXPECT_FALSE(cover_of(hidden)->concealed);
  EXPECT_FALSE(cover_of(hidden)->shelters_for(k_hider));
  EXPECT_EQ(target_of(watcher), hidden)
      << "out on open ground the archer should find him at once";
}

TEST_F(ForestCoverTest, ATargetThatSlipsIntoTheWoodIsLostEvenOnAnOrder) {
  const QVector3D open_ground = world_of(east_edge_of_the_wood() + 3, k_wood_z);
  ASSERT_FALSE(in_forest_at(open_ground));
  const EntityID prey = spawn(Game::Units::SpawnType::Builder, open_ground, k_hider);
  const EntityID hunter = spawn(Game::Units::SpawnType::Spearman,
                                open_ground + QVector3D(6.0F, 0.0F, 0.0F),
                                k_watcher);
  ASSERT_NE(prey, 0U);
  ASSERT_NE(hunter, 0U);
  Game::Systems::CommandService::attack_target(m_session->world(), {hunter}, prey);
  run_for(0.5);
  ASSERT_EQ(target_of(hunter), prey);

  teleport(prey, world_of(k_wood_x, k_wood_z));
  run_for(1.0);
  EXPECT_TRUE(hidden_from(prey, k_watcher));
  EXPECT_NE(target_of(hunter), prey)
      << "a player's attack order must not keep tracking a man the side cannot see";
}

TEST_F(ForestCoverTest, OnlyTheLightTroopsMayEnterTheWood) {
  using Game::Units::SpawnType;
  for (const auto type : {SpawnType::Archer, SpawnType::Slinger, SpawnType::Velites}) {
    EXPECT_TRUE(Game::Units::can_enter_forest(type))
        << Game::Units::spawn_type_name(type);
  }
  for (const auto type : {SpawnType::Swordsman,
                          SpawnType::Spearman,
                          SpawnType::MountedSwordsman,
                          SpawnType::HorseArcher,
                          SpawnType::HorseSpearman,
                          SpawnType::Elephant,
                          SpawnType::Catapult,
                          SpawnType::Ballista,
                          SpawnType::Ram,
                          SpawnType::SiegeTower}) {
    EXPECT_FALSE(Game::Units::can_enter_forest(type))
        << Game::Units::spawn_type_name(type)
        << " is line infantry, horse or an engine and must stay out of the woods";
  }

  const EntityID swordsman =
      spawn(SpawnType::Swordsman, world_of(k_wood_x - 16, k_wood_z), k_player);
  ASSERT_NE(swordsman, 0U);
  EXPECT_FALSE(entity(swordsman)
                   ->get_component<Engine::Core::MovementComponent>()
                   ->get_can_enter_forest());
}

TEST_F(ForestCoverTest, AMixedCompanyOrderedIntoTheWoodLeavesItsSwordsmenOutside) {
  const EntityID archer = spawn(
      Game::Units::SpawnType::Archer, world_of(k_wood_x - 18, k_wood_z - 2), k_player);
  const EntityID swordsman = spawn(Game::Units::SpawnType::Swordsman,
                                   world_of(k_wood_x - 18, k_wood_z + 2),
                                   k_player);
  ASSERT_NE(archer, 0U);
  ASSERT_NE(swordsman, 0U);
  Game::Systems::CommandService::move_units(
      m_session->world(),
      {archer, swordsman},
      {world_of(k_wood_x, k_wood_z - 2), world_of(k_wood_x, k_wood_z + 2)});

  bool swordsman_entered = false;
  for (int step = 0; step < 40; ++step) {
    run_for(0.5);
    swordsman_entered = swordsman_entered || in_forest_at(position_of(swordsman));
  }
  EXPECT_FALSE(swordsman_entered)
      << "a group order must not carry a swordsman into the trees";
}

TEST_F(ForestCoverTest, ALoadedSaveCannotCarryASwordsmanIntoTheWood) {
  const EntityID swordsman = spawn(
      Game::Units::SpawnType::Swordsman, world_of(k_wood_x - 16, k_wood_z), k_player);
  ASSERT_NE(swordsman, 0U);
  QJsonObject saved = Engine::Core::Serialization::serialize_entity(entity(swordsman));
  QJsonObject movement = saved.value(QStringLiteral("movement")).toObject();
  ASSERT_FALSE(movement.isEmpty());
  movement[QStringLiteral("can_enter_forest")] = true;
  saved[QStringLiteral("movement")] = movement;

  auto* restored = m_session->world().create_entity();
  Engine::Core::Serialization::deserialize_entity(restored, saved);
  const auto* restored_movement =
      restored->get_component<Engine::Core::MovementComponent>();
  ASSERT_NE(restored_movement, nullptr);
  EXPECT_FALSE(restored_movement->get_can_enter_forest())
      << "the spawn type, not an old save, decides who may enter a wood";
}

TEST_F(ForestCoverTest, ALoadedSaveKeepsItsWoodsAndWhoHidesInThem) {
  const EntityID hidden =
      spawn(Game::Units::SpawnType::Archer, world_of(k_wood_x, k_wood_z), k_hider);
  ASSERT_NE(hidden, 0U);
  run_for(1.0);
  ASSERT_TRUE(hidden_from(hidden, k_watcher));

  const QJsonDocument saved =
      Engine::Core::Serialization::serialize_world(&m_session->world());
  m_session->world().clear();
  m_session->terrain().clear();
  Engine::Core::Serialization::deserialize_world(&m_session->world(), saved);
  NavGrid::initialize(k_map, k_map);
  auto* pathfinder = NavGrid::get_pathfinder();
  ASSERT_NE(pathfinder, nullptr);
  pathfinder->mark_navigation_grid_dirty();
  pathfinder->update_navigation_grid();

  EXPECT_TRUE(pathfinder->is_forest(k_wood_x, k_wood_z))
      << "the woods must come back with the save, or loading strips every ambush";
  run_for(1.0);
  EXPECT_TRUE(hidden_from(hidden, k_watcher)) << "and he is hidden in them again";
}

// The wood of the fixture with a road cut clean through it, north to south.
class ForestCoverRoadTest : public ForestCoverTest {
protected:
  void author(Game::Map::MapDefinition& map) override {
    // Roads are authored in world space; a grid map's world is centred on
    // the middle of the grid, as the map loader places it.
    constexpr float k_half = (static_cast<float>(k_map) * 0.5F) - 0.5F;
    const float road_x = static_cast<float>(k_wood_x) - k_half;
    Game::Map::RoadSegment road;
    road.start = QVector3D(road_x, 0.0F, -k_half);
    road.end = QVector3D(road_x, 0.0F, k_half);
    road.width = 4.0F;
    map.roads.push_back(road);
  }
};

TEST_F(ForestCoverRoadTest, ARoadThroughTheWoodIsOpenGroundAndSplitsIt) {
  const QVector3D on_road = world_of(k_wood_x, k_wood_z);
  const QVector3D west = world_of(k_wood_x - 4, k_wood_z);
  const QVector3D east = world_of(k_wood_x + 4, k_wood_z);
  ASSERT_FALSE(in_forest_at(on_road)) << "a road through a wood stays open ground";
  ASSERT_TRUE(in_forest_at(west));
  ASSERT_TRUE(in_forest_at(east));
  EXPECT_NE(region_at(west), region_at(east))
      << "a road cut clean through a wood leaves two woods";
  EXPECT_EQ(region_at(on_road), 0U);

  const EntityID hidden = spawn(Game::Units::SpawnType::Builder, east, k_hider);
  const EntityID on_the_road = spawn(
      Game::Units::SpawnType::Archer, world_of(k_wood_x + 1, k_wood_z), k_watcher);
  ASSERT_NE(hidden, 0U);
  ASSERT_NE(on_the_road, 0U);
  hold(on_the_road);
  run_for(2.0);
  ASSERT_FALSE(in_forest_at(position_of(on_the_road)));
  EXPECT_TRUE(hidden_from(hidden, k_watcher))
      << "a column on the forest road cannot see into the trees beside it";
}

// The fixture's wood with a second one overlapping its east side, and a
// copse well apart from both.
class ForestCoverTwinWoodsTest : public ForestCoverTest {
protected:
  void author(Game::Map::MapDefinition& map) override {
    Game::Map::Forest twin;
    twin.id = QStringLiteral("twin_wood");
    twin.x = static_cast<float>(k_wood_x + 12);
    twin.z = static_cast<float>(k_wood_z);
    twin.radius = 6.0F;
    map.forests.push_back(twin);
    Game::Map::Forest copse;
    copse.id = QStringLiteral("copse");
    copse.x = 52.0F;
    copse.z = 8.0F;
    copse.radius = 4.0F;
    map.forests.push_back(copse);
  }
};

TEST_F(ForestCoverTwinWoodsTest, OverlappingWoodsAreOneWoodAndACopseApartIsAnother) {
  const auto* pathfinder = NavGrid::get_pathfinder();
  const std::uint32_t wood = pathfinder->forest_region(k_wood_x, k_wood_z);
  ASSERT_NE(wood, 0U);
  EXPECT_EQ(pathfinder->forest_region(k_wood_x + 12, k_wood_z), wood)
      << "two authored forests that overlap are one wood to the men in them";
  const std::uint32_t copse = pathfinder->forest_region(52, 8);
  ASSERT_NE(copse, 0U);
  EXPECT_NE(copse, wood);
  EXPECT_EQ(pathfinder->forest_region(2, 60), 0U) << "open ground belongs to no wood";

  const EntityID hidden = spawn(
      Game::Units::SpawnType::Builder, world_of(k_wood_x + 14, k_wood_z), k_hider);
  const EntityID scout = spawn(
      Game::Units::SpawnType::Velites, world_of(k_wood_x + 10, k_wood_z), k_watcher);
  ASSERT_NE(hidden, 0U);
  ASSERT_NE(scout, 0U);
  hold(scout);
  run_for(1.0);
  EXPECT_FALSE(hidden_from(hidden, k_watcher))
      << "a scout across the seam of two overlapping woods is still in the same wood";
}

TEST_F(ForestCoverTest, TreesStopAShareOfTheArrowsLoosedIntoTheWood) {
  auto damage_taken = [this](int standoff_from_wood_centre) {
    const EntityID target =
        spawn(Game::Units::SpawnType::Builder,
              world_of(k_wood_x + standoff_from_wood_centre, k_wood_z),
              k_hider);
    const EntityID shooter =
        spawn(Game::Units::SpawnType::Archer,
              world_of(k_wood_x + standoff_from_wood_centre + 5, k_wood_z),
              k_watcher);

    m_session->world().get_entity(target)->remove_component<AttackComponent>();
    auto* unit = m_session->world()
                     .get_entity(target)
                     ->get_component<Engine::Core::UnitComponent>();
    const int before = unit->health;
    run_for(8.0);
    const int taken = before - unit->health;
    m_session->world().destroy_entity(target);
    m_session->world().destroy_entity(shooter);
    run_for(0.5);
    return taken;
  };

  const int in_the_open = damage_taken(14);
  const int among_the_trees = damage_taken(0);
  ASSERT_GT(in_the_open, 0) << "the archer never shot, so this proves nothing";
  EXPECT_LT(among_the_trees, in_the_open * 3 / 4)
      << "open ground took " << in_the_open << ", the wood " << among_the_trees;
}
