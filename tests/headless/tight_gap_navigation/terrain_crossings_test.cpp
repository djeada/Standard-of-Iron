#include <array>
#include <ios>
#include <numbers>

#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/formation/traversal_layout_policy.h"
#include "game/map/scatter/world_prop_clearance_index.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/movement/unit_traversal_layout_system.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/navigation/wall_network_service.h"
#include "tests/headless/tight_gap_navigation/fixture.h"

namespace TestSupport::Navigation {

auto bridged_river() -> Game::Map::MapDefinition {
  Game::Map::MapDefinition map;
  map.grid.width = k_map;
  map.grid.height = k_map;
  map.grid.tile_size = 1.0F;
  map.coordSystem = Game::Map::CoordSystem::World;
  map.rivers.push_back(
      {QVector3D(0.0F, 0.0F, -24.0F), QVector3D(0.0F, 0.0F, 24.0F), 6.0F});
  map.bridges.push_back(
      {QVector3D(-6.0F, 0.0F, 0.0F), QVector3D(6.0F, 0.0F, 0.0F), 3.0F, 0.6F});
  return map;
}

TEST_F(TightGapNavigationTest, ACollapsedBridgeLeavesAnIdleUnitWalkingToShoreOnce) {
  auto map = bridged_river();
  auto& session = match(map);
  const auto id = spawn(Game::Units::SpawnType::Spearman, {-1.5F, 0.0F, 0.0F});
  ASSERT_NE(id, 0U);
  const auto* movement = session.world().try_get<Engine::Core::MovementComponent>(id);
  ASSERT_NE(movement, nullptr);
  const auto speed = session.world().try_get<UnitComponent>(id)->speed;
  const auto deck = position_of(id);
  ASSERT_TRUE(session.terrain().is_on_bridge(deck.x(), deck.z()));
  ASSERT_TRUE(NavGrid::is_world_position_walkable(deck));

  map.bridges.clear();
  session.terrain().initialize(map);
  ASSERT_FALSE(NavGrid::is_world_position_walkable(deck));

  const double step = session.clock().tick_seconds();
  auto previous = deck;
  for (double elapsed = 0.0; elapsed < 4.0; elapsed += step) {
    run_for(step);
    const auto here = position_of(id);
    ASSERT_LE((here - previous).length(), speed * step + 1.0e-4);
    ASSERT_FALSE(movement->get_has_target());
    previous = here;
  }
  EXPECT_TRUE(NavGrid::is_world_position_walkable(previous));
  EXPECT_LT(previous.x(), deck.x());
  run_for(1.0);
  EXPECT_EQ(position_of(id), previous);
  EXPECT_FALSE(movement->is_under_way());
}

TEST_F(TightGapNavigationTest, AnArmyCrossesARiverOnTheBridgeDeck) {
  const auto map = bridged_river();
  match(map);

  auto& terrain = Game::Map::TerrainService::instance();
  auto& pf = pathfinder();
  pf.update_navigation_grid();

  const Point deck = cell_of(QVector3D(0.0F, 0.0F, 0.0F));
  ASSERT_TRUE(pf.is_walkable(deck.x, deck.y)) << "the bridge deck must be walkable";

  const float over_water =
      Game::Map::river_drawn_cross_section(map.rivers.front(), 0.5F).half_width;

  std::vector<EntityID> army;
  for (int i = 0; i < 12; ++i) {
    const QVector3D start(
        -14.0F - static_cast<float>(i / 6), 0.0F, static_cast<float>(-3 + (i % 6)));
    const EntityID id = spawn(Game::Units::SpawnType::Spearman, start);
    ASSERT_NE(id, 0U);
    army.push_back(id);
  }

  std::vector<QVector3D> targets(army.size(), QVector3D(14.0F, 0.0F, 0.0F));
  CommandService::move_units(m_session->world(), army, targets);

  int drowned = 0;
  std::vector<bool> crossed_centerline(army.size(), false);
  std::vector<float> max_centerline_offset(army.size(), 0.0F);
  const double step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 90.0; elapsed += step) {
    run_for(step);
    for (std::size_t index = 0; index < army.size(); ++index) {
      const QVector3D position = position_of(army[index]);
      const auto cell = cell_of(position);
      const bool on_water =
          Game::Map::is_water_terrain(terrain.get_terrain_type(cell.x, cell.y));
      const auto* height_map = terrain.get_height_map();
      const bool on_deck =
          height_map != nullptr && (height_map->isBridgeCell(cell.x, cell.y) ||
                                    height_map->isBridgeCenterline(cell.x, cell.y));
      if (on_water && !on_deck) {
        drowned++;
      }
      if (on_deck && std::abs(position.x()) < over_water) {
        crossed_centerline[index] = true;
        max_centerline_offset[index] =
            std::max(max_centerline_offset[index], std::abs(position.z()));
      }
    }
  }
  EXPECT_EQ(drowned, 0) << "units stood in the river instead of on the deck";
  EXPECT_TRUE(std::all_of(crossed_centerline.begin(),
                          crossed_centerline.end(),
                          [](bool crossed) { return crossed; }))
      << "not every unit traversed the bridge centerline independently";
  for (std::size_t index = 0; index < army.size(); ++index) {
    EXPECT_LE(max_centerline_offset[index], 0.75F)
        << "unit " << index << " drifted off the bridge centerline";
  }

  int crossed = 0;
  for (const auto id : army) {
    if (position_of(id).x() > 6.0F) {
      crossed++;
    }
  }
  EXPECT_EQ(crossed, static_cast<int>(army.size()))
      << crossed << " of " << army.size() << " crossed the bridge";
}

// Every new road used to start on the axis of the bridge. A commander just off its end
// was led back onto it, and out again, for ever.
TEST_F(TightGapNavigationTest, ACompanyLeavesABridgeForASpotBesideItAndStaysOff) {
  using Game::Units::SpawnType;
  constexpr float k_bridge_end = 6.0F;
  constexpr double k_limit_seconds = 25.0;
  const double step = match(bridged_river()).clock().tick_seconds();
  for (const float end : {-1.0F, 1.0F}) {
    for (const float flank : {-1.0F, 1.0F}) {
      for (const float ahead : {0.0F, 4.0F}) {
        SCOPED_TRACE("end " + std::to_string(end) + " flank " + std::to_string(flank) +
                     " ahead " + std::to_string(ahead));
        auto& session = match(bridged_river());
        std::vector<EntityID> company;
        float behind = 1.2F;
        for (const auto type : {SpawnType::CarthageSwordCommander,
                                SpawnType::Swordsman,
                                SpawnType::Slinger}) {
          company.push_back(spawn(
              type, {end * (k_bridge_end - behind), 0.0F, flank * (behind - 2.5F)}));
          behind += 2.0F;
        }
        run_for(10 * step);
        const QVector3D spot(end * (k_bridge_end + ahead), 0.0F, flank * 14.0F);
        ASSERT_TRUE(NavGrid::is_world_position_walkable(spot));
        CommandService::send_company(
            session.world(), company, spot, Game::Systems::MoveOrderKind::PlayerMove);

        auto last = position_of(company.front());
        QVector3D heading;
        int turned_back = 0;
        double elapsed = 0.0;
        const auto walking = [&] {
          return std::ranges::any_of(company, [&](EntityID id) {
            return session.world()
                .try_get<Engine::Core::MovementComponent>(id)
                ->get_has_target();
          });
        };
        while (walking() && elapsed < k_limit_seconds) {
          run_for(step);
          elapsed += step;
          const auto way = position_of(company.front()) - last;
          if (way.length() > 0.25F) {
            turned_back += QVector3D::dotProduct(way.normalized(), heading) < -0.5F;
            heading = way.normalized();
            last += way;
          }
        }
        EXPECT_LT(elapsed, k_limit_seconds) << "somebody never came to rest";
        EXPECT_EQ(turned_back, 0) << "the commander walked to and fro";
        EXPECT_LT((position_of(company.front()) - spot).length(), 6.0F);
      }
    }
  }
}

TEST_F(TightGapNavigationTest, AnArmyClimbsAHillThroughItsEntrance) {
  Game::Map::MapDefinition map;
  map.grid.width = k_map;
  map.grid.height = k_map;
  map.grid.tile_size = 1.0F;
  map.coordSystem = Game::Map::CoordSystem::World;
  Game::Map::TerrainFeature hill;
  hill.type = Game::Map::TerrainType::Hill;
  hill.center_x = 0.0F;
  hill.center_z = 0.0F;
  hill.width = 16.0F;
  hill.depth = 16.0F;
  hill.height = 5.0F;
  hill.entrances.emplace_back(-8.0F, 0.0F, 0.0F);
  map.terrain.push_back(hill);
  match(map);

  auto& terrain = Game::Map::TerrainService::instance();
  auto& pf = pathfinder();
  pf.update_navigation_grid();

  const Point crown = cell_of(QVector3D(0.0F, 0.0F, 0.0F));
  ASSERT_TRUE(pf.is_walkable(crown.x, crown.y));

  std::vector<EntityID> army;
  for (int i = 0; i < 12; ++i) {
    const QVector3D start(
        -16.0F - static_cast<float>(i / 6), 0.0F, static_cast<float>(-3 + (i % 6)));
    const EntityID id = spawn(Game::Units::SpawnType::Spearman, start);
    ASSERT_NE(id, 0U);
    army.push_back(id);
  }

  std::vector<QVector3D> targets(army.size(), QVector3D(0.0F, 0.0F, 0.0F));
  CommandService::move_units(m_session->world(), army, targets);

  std::vector<bool> used_entrance_centerline(army.size(), false);
  std::vector<float> closest_entrance_distance(army.size(),
                                               std::numeric_limits<float>::infinity());
  std::vector<float> entrance_offset(army.size(), 0.0F);
  const double step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 90.0; elapsed += step) {
    run_for(step);
    for (std::size_t index = 0; index < army.size(); ++index) {
      const QVector3D position = position_of(army[index]);
      const Point cell = cell_of(position);

      if (terrain.is_hill_entrance(cell.x, cell.y)) {
        used_entrance_centerline[index] = true;
        float const anchor_distance =
            std::abs(position.x() - hill.entrances.front().x());
        if (anchor_distance < closest_entrance_distance[index]) {
          closest_entrance_distance[index] = anchor_distance;
          entrance_offset[index] = std::abs(position.z());
        }
      }
    }
  }

  EXPECT_TRUE(std::all_of(used_entrance_centerline.begin(),
                          used_entrance_centerline.end(),
                          [](bool used) { return used; }))
      << "not every unit traversed the hill entrance independently";
  for (std::size_t index = 0; index < army.size(); ++index) {
    auto const* facts =
        m_session->world().try_get<Engine::Core::MovementFactsComponent>(army[index]);
    auto const* movement =
        m_session->world().try_get<Engine::Core::MovementComponent>(army[index]);
    EXPECT_LE(closest_entrance_distance[index], 0.25F)
        << "unit " << index << " never crossed the hill entrance throat; ended at ("
        << position_of(army[index]).x() << ", " << position_of(army[index]).z()
        << ") state "
        << (facts != nullptr ? Engine::Core::movement_state_name(facts->progress.state)
                             : "?")
        << " rung "
        << (facts != nullptr ? static_cast<int>(facts->progress.stall.rung) : -1)
        << " steer "
        << (facts != nullptr ? static_cast<int>(facts->steering.result) : -1)
        << " overlap " << (facts != nullptr ? facts->steering.body_overlap : -1.0F)
        << " target " << (movement != nullptr && movement->get_has_target());
    EXPECT_LE(entrance_offset[index], 0.75F)
        << "unit " << index << " drifted off the hill entrance centerline";
  }

  int on_the_hill = 0;
  for (const auto id : army) {
    const auto cell = cell_of(position_of(id));
    if (terrain.get_terrain_type(cell.x, cell.y) == Game::Map::TerrainType::Hill) {
      on_the_hill++;
    }
    EXPECT_TRUE(pf.is_walkable(cell.x, cell.y))
        << "a unit ended up on a cell the grid calls blocked";
  }
  EXPECT_GT(on_the_hill, 0) << "nobody found the ramp up the hill";
}

} // namespace TestSupport::Navigation
