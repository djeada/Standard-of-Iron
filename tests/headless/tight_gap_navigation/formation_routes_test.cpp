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

TEST_F(TightGapNavigationTest, AGangOrderedBehindItselfFacesAboutAndSetsOffAtOnce) {

  open_field();
  m_session->world().set_presentation_enabled(true);
  const EntityID gang = spawn(Game::Units::SpawnType::Builder, world_of(20, 20), 0.0F);
  ASSERT_NE(gang, 0U);
  run_for(2.0);

  auto* entity = m_session->world().get_entity(gang);
  ASSERT_NE(entity, nullptr);
  const float walk_speed = entity->get_component<UnitComponent>()->speed;
  const auto soldiers = [&] {
    std::vector<std::pair<std::uint16_t, QVector3D>> result;
    for (const auto& anchor :
         Game::Systems::FormationCombat::soldier_spatial_anchors(*entity)) {
      result.emplace_back(anchor.slot_index,
                          QVector3D(anchor.world_x, 0.0F, anchor.world_z));
    }
    return result;
  };
  ASSERT_GT(soldiers().size(), 4U);

  const QVector3D start = position_of(gang);
  const QVector3D behind = world_of(20, 8);
  const auto plan =
      CommandService::plan_ground_move(m_session->world(), {gang}, behind);
  Game::Command::Move move;
  move.units = {gang};
  move.targets = plan.target_positions();
  move.facing_angles = plan.facing_angles();
  move.kind = Game::Systems::MoveOrderKind::PlayerMove;
  move.preserve_formation_mode = plan.preserve_formation_mode;
  Game::Command::submit(
      m_session->world(), Game::Command::Source::LocalPlayer, k_owner, std::move(move));

  const double step = m_session->clock().tick_seconds();
  auto last = soldiers();
  double set_off = -1.0;
  float fastest_soldier = 0.0F;
  for (double elapsed = step; elapsed <= 1.5 + 1e-6; elapsed += step) {
    run_for(step);
    if (set_off < 0.0 && (position_of(gang) - start).length() > 0.3F) {
      set_off = elapsed;
    }
    const auto now = soldiers();
    for (const auto& [slot, position] : now) {
      for (const auto& [previous_slot, previous] : last) {
        if (previous_slot == slot) {
          fastest_soldier =
              std::max(fastest_soldier,
                       (position - previous).length() / static_cast<float>(step));
        }
      }
    }
    last = now;
  }

  EXPECT_GE(set_off, 0.0) << "the gang had not moved 0.3 m after 1.5 s";
  EXPECT_LE(set_off, 0.4) << "the gang stood turning for " << set_off
                          << " s before it walked away from its own back";
  EXPECT_LE(fastest_soldier, walk_speed + 0.75F)
      << "a builder was swept round the gang at " << fastest_soldier
      << " m/s while it turned (walking pace " << walk_speed << " m/s)";
}

TEST_F(TightGapNavigationTest, AGangOrderedWellRoundItsShoulderSetsOffAtOnce) {

  open_field();
  m_session->world().set_presentation_enabled(true);
  const EntityID gang = spawn(Game::Units::SpawnType::Builder, world_of(20, 20), 0.0F);
  ASSERT_NE(gang, 0U);
  run_for(2.0);

  const QVector3D start = position_of(gang);
  const float bearing = 125.0F * std::numbers::pi_v<float> / 180.0F;
  const QVector3D destination =
      start + QVector3D(std::sin(bearing), 0.0F, std::cos(bearing)) * 12.0F;
  const auto plan =
      CommandService::plan_ground_move(m_session->world(), {gang}, destination);
  Game::Command::Move move;
  move.units = {gang};
  move.targets = plan.target_positions();
  move.facing_angles = plan.facing_angles();
  move.kind = Game::Systems::MoveOrderKind::PlayerMove;
  move.preserve_formation_mode = plan.preserve_formation_mode;
  Game::Command::submit(
      m_session->world(), Game::Command::Source::LocalPlayer, k_owner, std::move(move));

  const double step = m_session->clock().tick_seconds();
  double set_off = -1.0;
  for (double elapsed = step; elapsed <= 1.5 + 1e-6 && set_off < 0.0; elapsed += step) {
    run_for(step);
    if ((position_of(gang) - start).length() > 0.3F) {
      set_off = elapsed;
    }
  }
  EXPECT_GE(set_off, 0.0) << "the gang had not moved 0.3 m after 1.5 s";
  EXPECT_LE(set_off, 0.4) << "the gang stood turning for " << set_off
                          << " s before it walked off round its shoulder";
}

TEST_F(TightGapNavigationTest, RouteTakesTheMiddleOfAWideCorridor) {
  open_field(k_bare_field);
  constexpr int k_corridor_z = 15;

  for (int grid_x = 10; grid_x <= 20; ++grid_x) {
    for (int grid_z = 0; grid_z < k_bare_field; ++grid_z) {
      if (grid_z >= k_corridor_z - 1 && grid_z <= k_corridor_z + 1) {
        continue;
      }
      block_cell(grid_x, grid_z);
    }
  }
  refresh_grid();

  const auto path = pathfinder().find_path({4, k_corridor_z}, {26, k_corridor_z});
  ASSERT_FALSE(path.empty());
  ASSERT_EQ(path.back().x, 26);

  for (const auto& cell : path) {
    if (cell.x < 10 || cell.x > 20) {
      continue;
    }
    EXPECT_EQ(cell.y, k_corridor_z)
        << "route left the free middle of the corridor at x=" << cell.x;
  }
}

TEST_F(TightGapNavigationTest, FormationUsesTheSameShortGapAsAnIndividual) {
  open_field();
  constexpr int k_wall_x = 24;
  constexpr int k_gap_z = 24;
  for (int grid_z = 14; grid_z <= 34; ++grid_z) {
    if (grid_z != k_gap_z) {
      block_cell(k_wall_x, grid_z);
    }
  }
  refresh_grid();

  auto const short_route =
      pathfinder().find_path({14, k_gap_z},
                             {34, k_gap_z},
                             Game::Systems::Pathfinding::Passability::Light,
                             0.0F);
  auto const wide_route =
      pathfinder().find_path({14, k_gap_z},
                             {34, k_gap_z},
                             Game::Systems::Pathfinding::Passability::Light,
                             6.0F);
  ASSERT_FALSE(short_route.empty());
  ASSERT_FALSE(wide_route.empty());
  EXPECT_NE(std::find(short_route.begin(), short_route.end(), Point{k_wall_x, k_gap_z}),
            short_route.end());
  EXPECT_NE(std::find(wide_route.begin(), wide_route.end(), Point{k_wall_x, k_gap_z}),
            wide_route.end());
  EXPECT_EQ(wide_route.back(), Point(34, k_gap_z));
  EXPECT_EQ(wide_route, short_route);
}

TEST_F(FormationMovementRegressionTest,
       FormationCompressesThroughAGapInsteadOfTakingTheOpenDetour) {
  open_field();
  m_session->world().set_presentation_enabled(true);
  constexpr int k_wall_x = 24;
  constexpr int k_gap_z = 24;
  for (int z = 14; z <= 34; ++z) {
    if (z != k_gap_z) {
      block_cell(k_wall_x, z);
    }
  }
  refresh_grid();

  auto const id = spawn(Game::Units::SpawnType::Spearman, world_of(14, 20), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  ASSERT_NE(entity, nullptr);
  CommandService::move_unit(m_session->world(), id, world_of(38, 24));

  bool crossed_gap = false;
  bool compressed = false;
  double const step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 30.0; elapsed += step) {
    run_for(step);
    auto const cell = cell_of(position_of(id));
    crossed_gap = crossed_gap || cell == Point(k_wall_x, k_gap_z);
    auto const* state =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    compressed = compressed || (state != nullptr && state->lateral_scale < 1.0F);
  }
  EXPECT_TRUE(crossed_gap);
  EXPECT_TRUE(compressed);
  EXPECT_GT(position_of(id).x(), world_of(34, 24).x());
  auto const* state =
      entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  ASSERT_NE(state, nullptr);
  EXPECT_FLOAT_EQ(state->lateral_scale, 1.0F);
}

TEST_F(TightGapNavigationTest, RouteKeepsClearOfAWallItRunsAlong) {
  open_field();
  constexpr int k_wall_z = 24;
  for (int grid_x = 10; grid_x <= 38; ++grid_x) {
    block_cell(grid_x, k_wall_z);
  }
  refresh_grid();

  const auto path = pathfinder().find_path({6, k_wall_z + 2}, {42, k_wall_z + 2});
  ASSERT_FALSE(path.empty());
  ASSERT_EQ(path.back().x, 42);

  for (const auto& cell : path) {
    if (cell.x < 10 || cell.x > 38) {
      continue;
    }
    EXPECT_GT(cell.y, k_wall_z + 1) << "route scraped along the wall at x=" << cell.x
                                    << " instead of keeping clear";
  }
}

TEST_F(FormationMovementRegressionTest, FormationDoesNotSqueezeAlongASingleWall) {
  open_field();
  m_session->world().set_presentation_enabled(true);
  constexpr int k_wall_z = 24;
  for (int grid_x = 10; grid_x <= 38; ++grid_x) {
    block_cell(grid_x, k_wall_z);
  }
  refresh_grid();

  const EntityID id =
      spawn(Game::Units::SpawnType::Spearman, world_of(6, k_wall_z + 2), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  ASSERT_NE(entity, nullptr);
  CommandService::move_unit(m_session->world(), id, world_of(42, k_wall_z + 2));

  bool squeezed = false;
  const double step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 30.0; elapsed += step) {
    run_for(step);
    auto const* traversal =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    squeezed =
        squeezed || (traversal != nullptr && traversal->target_lateral_scale < 0.999F);
  }

  EXPECT_FALSE(squeezed) << "a wall on only one side was mistaken for a tight corridor";
  EXPECT_GT(position_of(id).x(), world_of(38, k_wall_z + 2).x());
}

TEST_F(TightGapNavigationTest, SiegeBodyTurnsAtABoundedRateBeforeFullSpeed) {
  open_field();
  const QVector3D start = world_of(14, 24);
  const EntityID id = spawn(Game::Units::SpawnType::Catapult, start, 0.0F);
  auto* entity = m_session->world().get_entity(id);
  ASSERT_NE(entity, nullptr);
  auto* transform = entity->get_component<TransformComponent>();
  auto const* unit = entity->get_component<UnitComponent>();
  ASSERT_NE(transform, nullptr);
  ASSERT_NE(unit, nullptr);

  CommandService::move_unit(m_session->world(), id, world_of(34, 24));
  float const step = static_cast<float>(m_session->clock().tick_seconds());
  m_session->world().update(step);

  EXPECT_GT(transform->rotation.y, 0.0F);
  EXPECT_LE(transform->rotation.y, 100.0F * step + 0.01F);
  EXPECT_LT(
      std::hypot(transform->position.x - start.x(), transform->position.z - start.z()),
      unit->speed * step * 0.5F);

  run_for(3.0);
  EXPECT_GT(transform->rotation.y, 75.0F);
  EXPECT_LT(transform->rotation.y, 95.0F);
  EXPECT_GT(transform->position.x, start.x() + 0.5F);
}

TEST_F(FormationMovementRegressionTest,
       BlocksMarchingShoulderToShoulderHoldTheirHeading) {

  open_field();
  const EntityID north =
      spawn(Game::Units::SpawnType::Spearman, world_of(8, 25), 90.0F);
  const EntityID south =
      spawn(Game::Units::SpawnType::Spearman, world_of(8, 24), 90.0F);
  ASSERT_NE(north, 0U);
  ASSERT_NE(south, 0U);
  CommandService::move_unit(m_session->world(), north, world_of(40, 25));
  CommandService::move_unit(m_session->world(), south, world_of(40, 24));

  auto* north_transform =
      m_session->world().get_entity(north)->get_component<TransformComponent>();
  auto* south_transform =
      m_session->world().get_entity(south)->get_component<TransformComponent>();
  ASSERT_NE(north_transform, nullptr);
  ASSERT_NE(south_transform, nullptr);

  const double step = m_session->clock().tick_seconds();
  run_for(1.5);
  float north_previous = north_transform->rotation.y;
  float south_previous = south_transform->rotation.y;
  int flicker_ticks = 0;
  int ticks = 0;
  for (double elapsed = 0.0; elapsed < 6.0; elapsed += step) {
    run_for(step);
    for (auto [transform, previous] : {std::pair{north_transform, &north_previous},
                                       std::pair{south_transform, &south_previous}}) {
      float const turned = std::fabs(
          std::fmod(transform->rotation.y - *previous + 540.0F, 360.0F) - 180.0F);
      if (turned > 1.5F) {
        ++flicker_ticks;
      }
      *previous = transform->rotation.y;
      ++ticks;
    }
  }
  EXPECT_LE(flicker_ticks, ticks / 50)
      << flicker_ticks << " of " << ticks
      << " ticks turned a marching block by more than 1.5 degrees on a straight road";
  EXPECT_GT(position_of(north).x(), world_of(20, 25).x()) << "the blocks never marched";
}

TEST_F(TightGapNavigationTest, AReversedBlockWheelsFastAndStepsOffAtOnce) {

  open_field();
  const QVector3D start = world_of(24, 24);
  const EntityID id = spawn(Game::Units::SpawnType::Spearman, start);
  auto* entity = m_session->world().get_entity(id);
  ASSERT_NE(entity, nullptr);
  auto* transform = entity->get_component<TransformComponent>();
  ASSERT_NE(transform, nullptr);
  const float initial_yaw = transform->rotation.y;
  ASSERT_NEAR(initial_yaw, 0.0F, 0.5F);

  CommandService::move_unit(m_session->world(), id, world_of(24, 6));

  run_for(1.0);
  float const turned = std::fabs(
      std::fmod(transform->rotation.y - initial_yaw + 540.0F, 360.0F) - 180.0F);
  EXPECT_GE(turned, 150.0F) << "one second after a reversal the block had wheeled only "
                            << turned << " degrees";
  float const early_travel =
      std::hypot(transform->position.x - start.x(), transform->position.z - start.z());
  EXPECT_GT(early_travel, 0.1F) << "a second after a reversal the block had not moved";

  run_for(3.0);
  EXPECT_LT(transform->position.z, start.z() - 3.0F)
      << "four seconds after a reversal the block was still not on its way back";
}

} // namespace TestSupport::Navigation
