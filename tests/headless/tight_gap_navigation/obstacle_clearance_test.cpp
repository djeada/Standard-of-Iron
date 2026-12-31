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

TEST_F(TightGapNavigationTest, ACommanderBodyStopsAtTentsAndRuinColumns) {
  open_field();
  // Turned props are where the footprint once disagreed with the drawing: the
  // shaders turn a model by +rotation and the footprint was turned by -rotation.
  Game::Systems::BodyProfile commander;
  commander.radius = Game::Systems::k_person_body_radius;
  commander.stops_at_building_facade = true;
  Game::Systems::BodyProfile soldier;
  soldier.radius = Game::Systems::k_person_body_radius;

  const std::array<std::pair<Game::Map::WorldProp::Type, Point>, 2> props{
      {{Game::Map::WorldProp::Type::Tent, Point(16, 24)},
       {Game::Map::WorldProp::Type::Ruins, Point(34, 24)}}};
  constexpr float k_eighth_turn = 0.7853982F;
  for (const auto& [type, cell] : props) {
    Game::Map::WorldProp prop;
    prop.type = type;
    prop.scale = 1.0F;
    prop.rotation = k_eighth_turn;
    const auto at = world_of(cell.x, cell.y);
    ASSERT_NE(m_session->terrain().add_world_prop_at_world(prop, at.x(), at.z()), 0U);
  }
  refresh_grid();

  for (const auto& [type, cell] : props) {
    const auto centre = world_of(cell.x, cell.y);
    const bool open_centre = type == Game::Map::WorldProp::Type::Ruins;
    EXPECT_EQ(Game::Systems::Walkability::can_stand(centre, commander), open_centre)
        << "unexpected commander clearance at the centre of prop "
        << static_cast<int>(type);
    EXPECT_FALSE(Game::Systems::Walkability::can_stand(centre, soldier));
    const auto beside = world_of(cell.x, cell.y + 7);
    EXPECT_TRUE(Game::Systems::Walkability::can_stand(beside, commander));
  }

  // The footprint turns with the drawn model: a point on the model's long
  // axis, carried into the world the way the prop shaders carry it
  // (world = [[c, s], [-s, c]] * local), lies inside the prop.
  const auto extents = Game::Map::world_prop_ground_half_extents(
      Game::Map::WorldProp::Type::Ruins, 1.0F);
  const float along = extents.x * 0.9F;
  const float c = std::cos(k_eighth_turn);
  const float s = std::sin(k_eighth_turn);
  EXPECT_GT(Game::Map::world_prop_overlap_depth(Game::Map::WorldProp::Type::Ruins,
                                                1.0F,
                                                0.0F,
                                                0.0F,
                                                k_eighth_turn,
                                                c * along,
                                                -s * along,
                                                0.0F),
            0.0F);

  // In model coordinates the centre of the left column is at x = -0.54.
  const float column_x =
      -0.54F * Game::Map::world_prop_render_scale(Game::Map::WorldProp::Type::Ruins);
  const QVector3D column_offset(c * column_x, 0.0F, -s * column_x);
  const auto& ruins_cell = props.back().second;
  const auto column_at = world_of(ruins_cell.x, ruins_cell.y) + column_offset;
  EXPECT_FALSE(Game::Systems::Walkability::can_stand(column_at, commander));
}

TEST_F(TightGapNavigationTest, ACommanderIsNotLedBetweenTentsHeDoesNotFitBetween) {
  auto const tent = two_tents_close_together();
  auto const id = spawn(Game::Units::SpawnType::CarthageSpearCommander,
                        tent + QVector3D(-7.0F, 0.0F, 1.5F));
  ASSERT_NE(id, 0U);
  auto const behind_the_tents = tent + QVector3D(3.0F, 0.0F, 4.5F);
  CommandService::move_unit(m_session->world(), id, behind_the_tents);
  run_for(12.0);
  EXPECT_LT((position_of(id) - behind_the_tents).length(), 1.5F)
      << "he stands at (" << position_of(id).x() - tent.x() << ", "
      << position_of(id).z() - tent.z() << ") from the first tent";
}

TEST_F(TightGapNavigationTest, ACommanderCaughtBetweenTwoTentsComesBackOut) {
  auto const tent = two_tents_close_together();
  auto const id = spawn(Game::Units::SpawnType::CarthageSpearCommander,
                        tent + QVector3D(-2.41F, 0.0F, 2.63F));
  ASSERT_NE(id, 0U);
  auto const behind_the_tents = tent + QVector3D(16.0F, 0.0F, 8.0F);
  CommandService::move_unit(m_session->world(), id, behind_the_tents);
  run_for(25.0);
  EXPECT_LT((position_of(id) - behind_the_tents).length(), 1.5F)
      << "he is still wedged between them at (" << position_of(id).x() - tent.x()
      << ", " << position_of(id).z() - tent.z() << ") from the first";
}

TEST_F(TightGapNavigationTest, ADiagonalWallOneCellThickIsStillAWall) {
  open_field(k_bare_field);
  constexpr int k_anti_diagonal = 30;
  for (int grid_x = 0; grid_x <= k_anti_diagonal; ++grid_x) {
    block_cell(grid_x, k_anti_diagonal - grid_x);
  }
  refresh_grid();

  const Point near_corner{14, 15};
  const Point far_corner{15, 16};
  ASSERT_TRUE(pathfinder().is_walkable(near_corner.x, near_corner.y));
  ASSERT_TRUE(pathfinder().is_walkable(far_corner.x, far_corner.y));
  ASSERT_FALSE(pathfinder().is_walkable(far_corner.x, near_corner.y));
  ASSERT_FALSE(pathfinder().is_walkable(near_corner.x, far_corner.y));

  EXPECT_FALSE(pathfinder().is_world_segment_walkable(
      world_of(near_corner.x, near_corner.y), world_of(far_corner.x, far_corner.y)))
      << "a straight line squeezed between two corners that touch";

  const auto path = pathfinder().find_path({4, 4}, {26, 26});
  ASSERT_FALSE(path.empty());
  EXPECT_FALSE(path.back().x == 26 && path.back().y == 26)
      << "the search found a way through a wall with no gap in it";

  for (std::size_t i = 1; i < path.size(); ++i) {
    const auto& previous = path[i - 1];
    const auto& cell = path[i];
    if (previous.x == cell.x || previous.y == cell.y) {
      continue;
    }
    EXPECT_TRUE(pathfinder().is_walkable(cell.x, previous.y) &&
                pathfinder().is_walkable(previous.x, cell.y))
        << "route cut the corner from (" << previous.x << "," << previous.y << ") to ("
        << cell.x << "," << cell.y << ")";
  }
}

TEST_F(TightGapNavigationTest, NobodyWalksThroughADiagonalWall) {
  open_field(k_bare_field);
  constexpr int k_anti_diagonal = 30;
  for (int grid_x = 0; grid_x <= k_anti_diagonal; ++grid_x) {
    block_cell(grid_x, k_anti_diagonal - grid_x);
  }
  refresh_grid();

  std::vector<EntityID> army;
  for (int i = 0; i < 8; ++i) {
    const EntityID id =
        spawn(Game::Units::SpawnType::Spearman, world_of(4 + (i % 4), 4 + (i / 4)));
    ASSERT_NE(id, 0U);
    army.push_back(id);
  }

  std::vector<QVector3D> targets(army.size(), world_of(26, 26));
  CommandService::move_units(m_session->world(), army, targets);
  run_for(60.0);

  for (const auto id : army) {
    const auto cell = cell_of(position_of(id));
    EXPECT_LT(cell.x + cell.y, k_anti_diagonal)
        << "a unit got through a wall with no gap in it, at (" << cell.x << ","
        << cell.y << ")";
    EXPECT_TRUE(pathfinder().is_walkable(cell.x, cell.y))
        << "a unit stood on a blocked cell at (" << cell.x << "," << cell.y << ")";
  }
}

TEST_F(TightGapNavigationTest, EveryUnitFitsThroughTheSameOneCellGap) {
  open_field();
  constexpr int k_gap_z = 24;
  wall_off_column(24, k_gap_z);

  ASSERT_TRUE(pathfinder().is_walkable(24, k_gap_z));

  for (const auto type : {Game::Units::SpawnType::Spearman,
                          Game::Units::SpawnType::Elephant,
                          Game::Units::SpawnType::Catapult,
                          Game::Units::SpawnType::HorseSpearman}) {
    const EntityID id = spawn(type, world_of(14, k_gap_z));
    ASSERT_NE(id, 0U);
    CommandService::move_unit(m_session->world(), id, world_of(34, k_gap_z));
    run_for(30.0);
    EXPECT_GT(position_of(id).x(), world_of(30, k_gap_z).x())
        << "a unit of type " << static_cast<int>(type)
        << " could not use a gap the grid says is open";
    m_session->world().destroy_entity(id);
    run_for(0.2);
  }
}

TEST_F(TightGapNavigationTest, ASoldierSweptIntoCoverWalksOutInsteadOfPopping) {

  open_field();
  constexpr int k_gap_z = 24;
  wall_off_column(24, k_gap_z);

  const EntityID id = spawn(Game::Units::SpawnType::Spearman, world_of(14, k_gap_z));
  ASSERT_NE(id, 0U);
  auto* entity = m_session->world().get_entity(id);
  ASSERT_NE(entity, nullptr);
  CommandService::move_unit(m_session->world(), id, world_of(34, k_gap_z));

  const double step = m_session->clock().tick_seconds();
  constexpr float k_recovery_pace = 4.5F;
  float worst_step = 0.0F;
  float closest_pair = std::numeric_limits<float>::infinity();
  int slot_samples = 0;
  for (double elapsed = 0.0; elapsed < 30.0; elapsed += step) {
    run_for(step);
    auto const* traversal =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    if (traversal == nullptr) {
      continue;
    }
    for (std::size_t left = 0; left < traversal->slot_states.size(); ++left) {
      auto const& slot = traversal->slot_states[left];
      if (!slot.alive) {
        continue;
      }
      ++slot_samples;
      worst_step = std::max(worst_step,
                            std::hypot(slot.current_local_x - slot.previous_local_x,
                                       slot.current_local_z - slot.previous_local_z));
      for (std::size_t right = left + 1; right < traversal->slot_states.size();
           ++right) {
        auto const& other = traversal->slot_states[right];
        if (!other.alive) {
          continue;
        }
        closest_pair =
            std::min(closest_pair,
                     std::hypot(slot.current_local_x - other.current_local_x,
                                slot.current_local_z - other.current_local_z));
      }
    }
  }
  ASSERT_GT(slot_samples, 0);
  EXPECT_GT(closest_pair, 0.2F)
      << "two soldiers were stacked " << closest_pair
      << " m apart: slots swept into cover collapsed onto the root";
  EXPECT_LE(worst_step, k_recovery_pace * static_cast<float>(step) + 0.01F)
      << "a soldier's slot moved " << worst_step << " m in one tick";
  EXPECT_GT(position_of(id).x(), world_of(30, k_gap_z).x())
      << "the block never made it through the gap, so the bound proves little";
}

TEST_F(TightGapNavigationTest, TwoBodiesConvergingOnOneGapDoNotWaitForEachOther) {

  open_field();
  constexpr int k_gap_z = 24;
  wall_off_column(24, k_gap_z);

  const EntityID north =
      spawn(Game::Units::SpawnType::Spearman, world_of(21, k_gap_z + 2));
  const EntityID south =
      spawn(Game::Units::SpawnType::Spearman, world_of(21, k_gap_z - 2));
  ASSERT_NE(north, 0U);
  ASSERT_NE(south, 0U);
  std::vector<EntityID> const pair{north, south};
  std::vector<QVector3D> const targets(2, world_of(34, k_gap_z));
  CommandService::move_units(m_session->world(), pair, targets);
  run_for(30.0);

  for (auto const id : pair) {
    EXPECT_GT(position_of(id).x(), world_of(28, k_gap_z).x())
        << "unit " << id << " never got through the gap it shared";
  }
}

TEST_F(TightGapNavigationTest, AnIdleBodyDoesNotKeepAnOverlapItNoLongerHas) {

  open_field();
  const EntityID standing = spawn(Game::Units::SpawnType::Elephant, world_of(20, 24));
  const EntityID mover = spawn(Game::Units::SpawnType::Elephant, world_of(20, 24));
  ASSERT_NE(standing, 0U);
  ASSERT_NE(mover, 0U);
  CommandService::move_unit(m_session->world(), mover, world_of(40, 24));

  auto const* facts = m_session->world()
                          .get_entity(standing)
                          ->get_component<Engine::Core::MovementFactsComponent>();
  float deepest = 0.0F;
  const double step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 1.0; elapsed += step) {
    run_for(step);
    facts = m_session->world()
                .get_entity(standing)
                ->get_component<Engine::Core::MovementFactsComponent>();
    if (facts != nullptr) {
      deepest = std::max(deepest, facts->steering.body_overlap);
    }
  }
  ASSERT_GT(deepest, 0.0F)
      << "the two units never touched; the test is not testing contact";

  run_for(8.0);
  ASSERT_GT(position_of(mover).x() - position_of(standing).x(), 6.0F)
      << "the mover never left";
  facts = m_session->world()
              .get_entity(standing)
              ->get_component<Engine::Core::MovementFactsComponent>();
  ASSERT_NE(facts, nullptr);
  EXPECT_EQ(facts->steering.body_overlap, 0.0F)
      << "the standing unit still reports the overlap of a unit " << std::fixed
      << position_of(mover).x() - position_of(standing).x() << " m away";
}

TEST_F(TightGapNavigationTest, NobodyEverStandsOnABlockedCell) {
  open_field();
  constexpr int k_gap_z = 24;
  wall_off_column(24, k_gap_z);

  std::vector<EntityID> army;
  for (int i = 0; i < 16; ++i) {
    const EntityID id = spawn(Game::Units::SpawnType::Spearman,
                              world_of(12 + (i / 8), k_gap_z - 4 + (i % 8)));
    ASSERT_NE(id, 0U);
    army.push_back(id);
  }

  std::vector<QVector3D> targets(army.size(), world_of(36, k_gap_z));
  CommandService::move_units(m_session->world(), army, targets);

  int trespasses = 0;
  const double step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 60.0; elapsed += step) {
    run_for(step);
    for (const auto id : army) {
      const auto cell = cell_of(position_of(id));
      if (!pathfinder().is_walkable(cell.x, cell.y)) {
        trespasses++;
      }
    }
  }

  EXPECT_EQ(trespasses, 0) << "units stood inside the barrier while squeezing through";
}

} // namespace TestSupport::Navigation
