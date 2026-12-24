

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <gtest/gtest.h>
#include <ios>
#include <limits>
#include <memory>
#include <numbers>
#include <utility>
#include <vector>

#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/formation/traversal_layout_policy.h"
#include "game/map/map_definition.h"
#include "game/map/scatter/world_prop_clearance_index.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/default_content.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/movement/unit_traversal_layout_system.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/navigation/walkability.h"
#include "game/systems/navigation/wall_network_service.h"
#include "game/systems/owner_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"

namespace {

using Engine::Core::EntityID;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Game::Session::SessionContext;
using Game::Systems::CommandService;
using Game::Systems::NavGrid;
using Game::Systems::Point;

constexpr int k_owner = 1;

constexpr int k_bare_field = 31;
constexpr int k_map = 48;

class TightGapNavigationTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::initialize_default_content(
        Game::Systems::NationRegistry::instance());
    NavGrid::initialize(k_map, k_map);
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);
  }

  void TearDown() override {
    m_scope.reset();
    m_session.reset();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
  }

  auto open_field(int size = k_map) -> SessionContext& {
    Game::Map::MapDefinition map;
    map.grid.width = size;
    map.grid.height = size;
    map.grid.tile_size = 1.0F;
    map.biome.procedural_boulders_enabled = false;
    map.biome.procedural_iron_ore_enabled = false;
    map.biome.procedural_trees_enabled = false;
    return match(map);
  }

  auto match(const Game::Map::MapDefinition& map) -> SessionContext& {
    m_scope.reset();
    m_session.reset();
    m_session = std::make_unique<SessionContext>();
    m_session->world().set_presentation_enabled(false);
    m_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
    m_session->owners().register_owner_with_id(
        k_owner, Game::Systems::OwnerType::Player, "carthage");
    m_session->owners().set_owner_team(k_owner, 1);
    Game::Systems::initialize_default_content(m_session->nations());
    Game::Systems::register_runtime_systems(m_session->world());
    m_session->terrain().initialize(map);
    NavGrid::initialize(map.grid.width, map.grid.height);
    m_grid_size = map.grid.width;
    return *m_session;
  }

  // As the camp at the Ticino has them: 28 cm from the one to the other. Returns where
  // the first stands.
  auto two_tents_close_together() -> QVector3D {
    open_field();
    Game::Map::WorldProp tent;
    tent.type = Game::Map::WorldProp::Type::Tent;
    auto const first = world_of(24, 24);
    for (auto const& at : {first, first + QVector3D(-3.08F, 0.0F, 5.68F)}) {
      EXPECT_NE(m_session->terrain().add_world_prop_at_world(tent, at.x(), at.z()), 0U);
    }
    refresh_grid();
    return first;
  }

  static auto world_of(int grid_x, int grid_z) -> QVector3D {
    return NavGrid::grid_to_world(Point(grid_x, grid_z));
  }

  static auto cell_of(const QVector3D& position) -> Point {
    return NavGrid::world_to_grid(position.x(), position.z());
  }

  auto spawn(Game::Units::SpawnType type,
             const QVector3D& position,
             float rotation_y = 0.0F) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = position;
    params.player_id = k_owner;
    params.spawn_type = type;
    params.rotation_y = rotation_y;
    params.nation_id = Game::Systems::NationID::Carthage;
    auto unit = m_factory->create(type, m_session->world(), params);
    return unit ? unit->id() : 0;
  }

  void block_cell(int grid_x, int grid_z) {
    const auto position = world_of(grid_x, grid_z);
    auto* entity = m_session->world().create_entity();
    entity->add_component<TransformComponent>(position.x(), 0.0F, position.z());
    auto* unit = entity->add_component<UnitComponent>(400, 400, 0.0F, 0.0F);
    unit->owner_id = k_owner;
    unit->spawn_type = Game::Units::SpawnType::WallSegment;
    entity->add_component<Engine::Core::BuildingComponent>();
    Game::Systems::BuildingCollisionRegistry::instance().register_footprint(
        {position.x(), position.z(), 1.0F, 1.0F, k_owner, entity->get_id(), 0.0F});
  }

  void wall_off_corridor(int centre_z, int clear_cells, int from_x, int to_x) {
    int const half = (clear_cells - 1) / 2;
    for (int grid_x = from_x; grid_x <= to_x; ++grid_x) {
      block_cell(grid_x, centre_z - half - 1);
      block_cell(grid_x, centre_z + half + 1);
    }
    refresh_grid();
  }

  struct CrossingObservation {
    bool entered{false};
    std::uint32_t normal_files{0};
    std::uint32_t narrowest_files{std::numeric_limits<std::uint32_t>::max()};
    float narrowest_scale{1.0F};
    float narrowest_corridor{0.0F};
    float closest_pair{std::numeric_limits<float>::infinity()};
    int mode_changes{0};
    float final_error{0.0F};
    float final_x{0.0F};
  };

  auto watch_crossing(EntityID id, double seconds) -> CrossingObservation {
    CrossingObservation seen;
    auto* entity = m_session->world().get_entity(id);
    EXPECT_NE(entity, nullptr);
    auto previous_mode = Engine::Core::TraversalLayoutMode::Normal;
    double const step = m_session->clock().tick_seconds();
    for (double elapsed = 0.0; elapsed < seconds; elapsed += step) {
      run_for(step);
      auto const* traversal =
          entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
      if (traversal == nullptr) {
        continue;
      }
      seen.normal_files = traversal->normal_files;
      if (traversal->mode != previous_mode) {
        ++seen.mode_changes;
        previous_mode = traversal->mode;
      }
      if (!traversal->active) {
        continue;
      }
      seen.entered = true;
      seen.narrowest_files = std::min(seen.narrowest_files, traversal->target_files);
      seen.narrowest_scale = std::min(seen.narrowest_scale, traversal->lateral_scale);
      seen.narrowest_corridor = traversal->available_half_width;
      for (std::size_t left = 0; left < traversal->slot_states.size(); ++left) {
        auto const& first = traversal->slot_states[left];
        if (!first.alive) {
          continue;
        }
        for (std::size_t right = left + 1; right < traversal->slot_states.size();
             ++right) {
          auto const& second = traversal->slot_states[right];
          if (!second.alive) {
            continue;
          }
          seen.closest_pair =
              std::min(seen.closest_pair,
                       std::hypot(first.current_local_x - second.current_local_x,
                                  first.current_local_z - second.current_local_z));
        }
      }
    }
    auto const* traversal =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    if (traversal != nullptr) {
      for (auto const& slot : traversal->slot_states) {
        if (!slot.alive) {
          continue;
        }
        seen.final_error =
            std::max(seen.final_error,
                     std::hypot(slot.current_local_x - slot.target_local_x,
                                slot.current_local_z - slot.target_local_z));
      }
    }
    seen.final_x = position_of(id).x();
    return seen;
  }

  void refresh_grid() {
    pathfinder().mark_navigation_grid_dirty();
    pathfinder().update_navigation_grid();
  }

  void wall_off_column(int grid_x, int gap_start_z, int gap_width = 1) {
    for (int grid_z = 0; grid_z < m_grid_size; ++grid_z) {
      if (grid_z >= gap_start_z && grid_z < gap_start_z + gap_width) {
        continue;
      }
      block_cell(grid_x, grid_z);
    }
    refresh_grid();
  }

  static auto pathfinder() -> Game::Systems::Pathfinding& {
    auto* pf = NavGrid::get_pathfinder();
    EXPECT_NE(pf, nullptr);
    return *pf;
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

  auto position_of(EntityID id) -> QVector3D {
    auto* entity = m_session->world().get_entity(id);
    if (entity == nullptr) {
      return {};
    }
    const auto* transform = entity->get_component<TransformComponent>();
    return transform == nullptr
               ? QVector3D()
               : QVector3D(transform->position.x, 0.0F, transform->position.z);
  }

  auto march_east(const std::vector<EntityID>& army,
                  const QVector3D& target,
                  double seconds) -> int {
    std::vector<QVector3D> targets(army.size(), target);
    CommandService::move_units(m_session->world(), army, targets);
    run_for(seconds);
    int arrived = 0;
    for (const auto id : army) {
      if (position_of(id).x() > target.x() - 4.0F) {
        arrived++;
      }
    }
    return arrived;
  }

  int m_grid_size{k_map};
  std::unique_ptr<SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
};

using FormationMovementRegressionTest = TightGapNavigationTest;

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

TEST_F(TightGapNavigationTest, AnArmyGoesThroughAGapTogetherWithoutReplanning) {

  open_field();
  constexpr int k_gap_z = 24;
  wall_off_column(24, k_gap_z);

  std::vector<EntityID> army;
  for (int i = 0; i < 20; ++i) {
    const EntityID id = spawn(Game::Units::SpawnType::Spearman,
                              world_of(10 + (i / 9), k_gap_z - 4 + (i % 9)));
    ASSERT_NE(id, 0U);
    army.push_back(id);
  }
  std::vector<QVector3D> const targets(army.size(), world_of(36, k_gap_z));
  CommandService::move_units(m_session->world(), army, targets);

  std::map<EntityID, std::uint32_t> most_repaths;
  std::map<EntityID, double> stopped_seconds;
  const double step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 40.0; elapsed += step) {
    run_for(step);
    for (auto const id : army) {
      auto* entity = m_session->world().get_entity(id);
      auto const* facts =
          entity != nullptr
              ? entity->get_component<Engine::Core::MovementFactsComponent>()
              : nullptr;
      if (facts == nullptr) {
        continue;
      }
      most_repaths[id] = std::max(most_repaths[id], facts->progress.repath_count);
      if (facts->progress.state == Engine::Core::MovementOrderState::LocallyBlocked) {
        stopped_seconds[id] += step;
      }
    }
  }

  for (auto const id : army) {
    EXPECT_LE(most_repaths[id], 1U)
        << "unit " << id << " replanned " << most_repaths[id] << " times";
    EXPECT_LT(stopped_seconds[id], 1.0) << "unit " << id << " was held up at the gap";
    EXPECT_GT(position_of(id).x(), world_of(28, k_gap_z).x())
        << "unit " << id << " never got through the gap";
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

TEST_F(TightGapNavigationTest, AnArmyFunnelsThroughAOneCellGap) {
  open_field();
  constexpr int k_gap_z = 24;
  wall_off_column(24, k_gap_z);

  std::vector<EntityID> army;
  for (int i = 0; i < 20; ++i) {
    const int row = k_gap_z - 4 + (i % 9);
    const int column = 10 + (i / 9);
    const EntityID id = spawn(Game::Units::SpawnType::Spearman, world_of(column, row));
    ASSERT_NE(id, 0U);
    army.push_back(id);
  }

  const int arrived = march_east(army, world_of(36, k_gap_z), 90.0);
  EXPECT_GE(arrived, static_cast<int>(army.size()))
      << arrived << " of " << army.size() << " made it through the gap";
}

TEST_F(FormationMovementRegressionTest,
       CompressionPublishesOneLayoutAndRestoresItsGaps) {
  open_field();
  m_session->world().set_presentation_enabled(true);
  wall_off_column(24, 24);
  auto const id = spawn(Game::Units::SpawnType::Spearman, world_of(14, 24), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  auto const authored = Game::Systems::FormationCombat::resolve_layout(*entity);
  auto* transform = entity->get_component<TransformComponent>();
  auto const original_scale = transform->scale;
  CommandService::move_unit(m_session->world(), id, world_of(38, 24));
  bool compressed = false;
  constexpr float k_wall_reach = 10.5F;
  double const step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 20.0; elapsed += step) {
    run_for(step);
    auto const* state =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    auto const* presentation =
        entity->get_component<Engine::Core::FormationPresentationComponent>();
    ASSERT_NE(state, nullptr);
    ASSERT_NE(presentation, nullptr);
    compressed = compressed || state->lateral_scale < 1.0F;
    EXPECT_EQ(state->current_files, state->normal_files);
    EXPECT_GE(state->lateral_scale, state->minimum_lateral_scale);
    EXPECT_FLOAT_EQ(transform->scale.x, original_scale.x);
    EXPECT_FLOAT_EQ(transform->scale.z, original_scale.z);
    for (auto const& soldier : presentation->soldiers) {
      auto const* slot = state->slot_for(soldier.slot_index);
      ASSERT_NE(slot, nullptr);
      if (std::abs(position_of(id).x() - world_of(24, 24).x()) > k_wall_reach) {
        EXPECT_NEAR(soldier.local_x, slot->current_local_x, 1e-5F);
        EXPECT_NEAR(soldier.local_z, slot->current_local_z, 1e-5F);
      } else {
        // A man held up at the wall walks his own way round its end and
        // through the gap, and may stand this much further from the centre
        // than his slot while he does (1.0 m measured).
        EXPECT_LE(std::hypot(soldier.local_x, soldier.local_z),
                  std::hypot(slot->current_local_x, slot->current_local_z) + 1.2F);
        if (soldier.world_motion_valid) {
          auto const cell =
              pathfinder().world_to_grid(soldier.world_x, soldier.world_z);
          EXPECT_FALSE(cell.x == 24 && cell.y != 24)
              << "a soldier stands inside the wall at z " << soldier.world_z;
        }
      }
      EXPECT_EQ(soldier.row, slot->row);
      EXPECT_EQ(soldier.col, slot->col);
    }
    auto const current = Game::Systems::FormationCombat::resolve_layout(*entity);
    ASSERT_EQ(current.all_slots.size(), authored.all_slots.size());
    for (std::size_t index = 0; index < authored.all_slots.size(); ++index) {
      EXPECT_FLOAT_EQ(current.all_slots[index].local_x,
                      authored.all_slots[index].local_x);
      EXPECT_FLOAT_EQ(current.all_slots[index].local_z,
                      authored.all_slots[index].local_z);
    }
  }
  EXPECT_TRUE(compressed);
  EXPECT_GT(position_of(id).x(), world_of(34, 24).x());
  auto const* state =
      entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  EXPECT_FLOAT_EQ(state->lateral_scale, 1.0F);
  EXPECT_FALSE(state->active);
}

TEST_F(FormationMovementRegressionTest,
       ATroopMarchingAlongAWallKeepsEveryManOnItsOwnSide) {
  open_field();
  m_session->world().set_presentation_enabled(true);
  constexpr int k_wall_z = 26;
  for (int grid_x = 4; grid_x <= 44; ++grid_x) {
    block_cell(grid_x, k_wall_z);
  }
  refresh_grid();
  float const wall_face = world_of(0, k_wall_z).z() - 0.5F;
  auto const id = spawn(Game::Units::SpawnType::Spearman, world_of(10, 24), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*entity);
  ASSERT_GT(Game::Systems::FormationCombat::formation_lateral_half_extent(layout),
            wall_face - world_of(10, 24).z())
      << "the formation is too narrow to reach the wall; the test proves nothing";
  CommandService::move_unit(m_session->world(), id, world_of(38, 24));
  float nearest = -100.0F;
  float longest_step = 0.0F;
  std::vector<QVector3D> last;
  double const step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 30.0; elapsed += step) {
    run_for(step);
    auto const* presentation =
        entity->get_component<Engine::Core::FormationPresentationComponent>();
    ASSERT_NE(presentation, nullptr);
    std::vector<QVector3D> now;
    for (auto const& soldier : presentation->soldiers) {
      if (!soldier.alive || !soldier.world_motion_valid) {
        continue;
      }
      nearest = std::max(nearest, soldier.world_z - wall_face);
      now.emplace_back(soldier.world_x, 0.0F, soldier.world_z);
    }
    if (now.size() == last.size()) {
      for (std::size_t index = 0; index < now.size(); ++index) {
        longest_step = std::max(longest_step, (now[index] - last[index]).length());
      }
    }
    last = std::move(now);
  }
  EXPECT_GT(position_of(id).x(), world_of(36, 24).x()) << "the troop never arrived";
  EXPECT_LT(nearest, -0.15F) << "a soldier stood " << nearest
                             << " m past the wall face";
  EXPECT_LT(longest_step, 0.25F) << "a soldier jumped instead of walking";
}

TEST_F(FormationMovementRegressionTest, ATroopMarchingPastABoulderFlowsRoundIt) {
  open_field();
  m_session->world().set_presentation_enabled(true);
  Game::Map::WorldProp boulder;
  boulder.type = Game::Map::WorldProp::Type::Boulder;
  boulder.scale = 1.2F;
  auto const rock = world_of(24, 26);
  ASSERT_NE(m_session->terrain().add_world_prop_at_world(boulder, rock.x(), rock.z()),
            0U);
  refresh_grid();
  auto const props = Game::Map::shared_world_prop_clearance_index();
  ASSERT_TRUE(props->overlaps(rock.x(), rock.z(), 0.1F));

  auto const id = spawn(Game::Units::SpawnType::Spearman, world_of(10, 24), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  CommandService::move_unit(m_session->world(), id, world_of(38, 24));
  float deepest = 0.0F;
  float furthest_astray = 0.0F;
  float longest_step = 0.0F;
  bool crossed = false;
  std::vector<QVector3D> last;
  double const step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 30.0; elapsed += step) {
    run_for(step);
    auto const* presentation =
        entity->get_component<Engine::Core::FormationPresentationComponent>();
    auto const* state =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    ASSERT_NE(presentation, nullptr);
    ASSERT_NE(state, nullptr);
    std::vector<QVector3D> now;
    for (auto const& soldier : presentation->soldiers) {
      if (!soldier.alive || !soldier.world_motion_valid) {
        continue;
      }
      auto const* slot = state->slot_for(soldier.slot_index);
      ASSERT_NE(slot, nullptr);
      deepest = std::max(deepest,
                         props->overlap_depth(soldier.world_x, soldier.world_z, 0.2F));
      furthest_astray = std::max(furthest_astray,
                                 std::hypot(soldier.local_x - slot->current_local_x,
                                            soldier.local_z - slot->current_local_z));
      crossed = crossed || std::hypot(soldier.world_x - rock.x(),
                                      soldier.world_z - rock.z()) < 2.0F;
      now.emplace_back(soldier.world_x, 0.0F, soldier.world_z);
    }
    if (now.size() == last.size()) {
      for (std::size_t index = 0; index < now.size(); ++index) {
        longest_step = std::max(longest_step, (now[index] - last[index]).length());
      }
    }
    last = std::move(now);
  }
  EXPECT_GT(position_of(id).x(), world_of(36, 24).x()) << "the troop never arrived";
  EXPECT_TRUE(crossed) << "no file passed the boulder; the test proves nothing";
  EXPECT_LT(deepest, 0.05F) << "a soldier walked into the boulder";
  EXPECT_LT(furthest_astray, 2.0F) << "a soldier fell behind at the boulder";
  EXPECT_LT(longest_step, 0.25F) << "a soldier jumped instead of walking";
  m_session->world().update(0.0F);
  auto const* state =
      entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
  auto const* presentation =
      entity->get_component<Engine::Core::FormationPresentationComponent>();
  for (auto const& soldier : presentation->soldiers) {
    auto const* slot = state->slot_for(soldier.slot_index);
    ASSERT_NE(slot, nullptr);
    EXPECT_NEAR(soldier.local_x, slot->current_local_x, 0.05F);
    EXPECT_NEAR(soldier.local_z, slot->current_local_z, 0.05F);
  }
}

TEST_F(FormationMovementRegressionTest,
       OpenFootprintIgnoresDistantPinchesAndBlockedSteps) {
  open_field(80);
  wall_off_column(35, 40);
  auto const id = spawn(Game::Units::SpawnType::Spearman, world_of(30, 40), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  CommandService::move_unit(m_session->world(), id, world_of(65, 40));
  auto* facts =
      Engine::Core::get_or_add_component<Engine::Core::MovementFactsComponent>(entity);
  Game::Systems::UnitTraversalLayoutSystem spacing;
  for (int frame = 0; frame < 300; ++frame) {
    facts->progress.blocked_steps = frame < 150 ? 0U : 100U;
    facts->desired.valid = true;
    facts->desired.tangent_x = frame % 2 == 0 ? 1.0F : -1.0F;
    facts->desired.tangent_z = frame % 3 == 0 ? 1.0F : 0.0F;
    spacing.update(&m_session->world(), 1.0F / 60.0F);
    auto const* state =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    ASSERT_NE(state, nullptr);
    EXPECT_FLOAT_EQ(state->lateral_scale, 1.0F);
    EXPECT_FLOAT_EQ(state->target_lateral_scale, 1.0F);
    EXPECT_FALSE(state->active);
  }
}

TEST_F(FormationMovementRegressionTest,
       StationaryBlockedFootprintHasStableNonOverlappingSlots) {
  open_field(80);
  wall_off_column(40, 40);
  auto const id = spawn(Game::Units::SpawnType::Spearman, world_of(40, 40), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*entity);
  Engine::Core::get_or_add_component<Engine::Core::MovementFactsComponent>(entity);
  auto* state = Engine::Core::get_or_add_component<
      Engine::Core::UnitTraversalLayoutStateComponent>(entity);
  state->lateral_scale = 0.0F;
  Game::Systems::UnitTraversalLayoutSystem spacing;
  spacing.update(&m_session->world(), 1.0F / 60.0F);
  float const target = state->target_lateral_scale;
  EXPECT_GE(target, 0.82F);
  for (int frame = 0; frame < 300; ++frame) {
    spacing.update(&m_session->world(), 1.0F / 60.0F);
    EXPECT_FLOAT_EQ(state->target_lateral_scale, target);
    EXPECT_GE(state->lateral_scale, state->minimum_lateral_scale);
    for (auto const& a : state->slot_states) {
      for (auto const& b : state->slot_states) {
        if (a.slot_index != b.slot_index) {
          EXPECT_GE(std::hypot(a.current_local_x - b.current_local_x,
                               a.current_local_z - b.current_local_z),
                    layout.body_radius * 2.0F);
        }
      }
    }
  }
  auto* transform = entity->get_component<TransformComponent>();
  auto const open = world_of(25, 25);
  transform->position = {open.x(), 0.0F, open.z()};
  for (int frame = 0; frame < 120; ++frame) {
    float const previous = state->lateral_scale;
    spacing.update(&m_session->world(), 1.0F / 60.0F);
    EXPECT_FLOAT_EQ(state->target_lateral_scale, 1.0F);
    EXPECT_GE(state->lateral_scale, previous);
  }
  EXPECT_FLOAT_EQ(state->lateral_scale, 1.0F);
  EXPECT_FALSE(state->active);
}

TEST_F(FormationMovementRegressionTest, ACorridorThatFitsTheBlockLeavesItAlone) {
  constexpr int k_size = 80;
  constexpr int k_lane_z = 40;
  open_field(k_size);
  m_session->world().set_presentation_enabled(true);
  wall_off_corridor(k_lane_z, 13, 30, 52);

  EntityID const id =
      spawn(Game::Units::SpawnType::Spearman, world_of(24, k_lane_z), 90.0F);
  auto* transform =
      m_session->world().get_entity(id)->get_component<TransformComponent>();
  transform->rotation.y = 0.0F;
  CommandService::move_unit(m_session->world(), id, world_of(58, k_lane_z));
  double const step = m_session->clock().tick_seconds();
  float previous_yaw = transform->rotation.y;
  for (double elapsed = 0.0; elapsed < 3.0; elapsed += step) {
    run_for(step);
    EXPECT_NEAR(transform->position.z, world_of(24, k_lane_z).z(), 0.05F);
    EXPECT_GE(transform->rotation.y, previous_yaw - 0.001F);
    EXPECT_LE(transform->rotation.y - previous_yaw, 75.0F * step + 0.01F);
    auto const* traversal =
        m_session->world()
            .get_entity(id)
            ->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    ASSERT_NE(traversal, nullptr);
    EXPECT_FLOAT_EQ(traversal->lateral_scale, 1.0F);
    previous_yaw = transform->rotation.y;
  }

  auto const seen = watch_crossing(id, 30.0);
  EXPECT_FALSE(seen.entered)
      << "a lane wider than the block was mistaken for a narrow crossing; scale="
      << seen.narrowest_scale << " width=" << seen.narrowest_corridor;
  EXPECT_LE(seen.mode_changes, 1);
  EXPECT_GT(seen.final_x, world_of(54, k_lane_z).x());
}

TEST_F(FormationMovementRegressionTest, AModerateCorridorClosesRanksAndKeepsEveryFile) {
  constexpr int k_size = 80;
  constexpr int k_lane_z = 40;
  constexpr int k_lane_width = 5;
  open_field(k_size);
  m_session->world().set_presentation_enabled(true);
  wall_off_corridor(k_lane_z, k_lane_width, 30, 52);

  EntityID const id =
      spawn(Game::Units::SpawnType::Spearman, world_of(24, k_lane_z), 90.0F);
  auto const layout = Game::Systems::FormationCombat::resolve_layout(
      *m_session->world().get_entity(id));
  ASSERT_GT(2.0F *
                Game::Systems::FormationCombat::formation_lateral_half_extent(layout),
            static_cast<float>(k_lane_width));
  CommandService::move_unit(m_session->world(), id, world_of(58, k_lane_z));

  auto const seen = watch_crossing(id, 34.0);
  ASSERT_TRUE(seen.entered) << "the block ignored a lane narrower than itself";
  EXPECT_EQ(seen.narrowest_files, seen.normal_files)
      << "the block gave up files in a lane that could hold them; corridor="
      << seen.narrowest_corridor;
  EXPECT_LT(seen.narrowest_scale, 0.999F) << "the block never closed ranks";
  EXPECT_GE(seen.closest_pair,
            Game::Formation::TraversalPolicy::k_minimum_soldier_separation *
                Game::Formation::TraversalPolicy::k_transit_separation_scale *
                Game::Formation::TraversalPolicy::k_cover_priority_scale);
  EXPECT_LE(seen.mode_changes, 2) << "the layout mode flickered inside one lane";
  EXPECT_GT(seen.final_x, world_of(54, k_lane_z).x());
  EXPECT_LT(seen.final_error, 0.6F) << "the block never re-formed after the lane";
}

TEST_F(FormationMovementRegressionTest,
       WholeFormationCrossesOneCellGapWithoutCollapsing) {
  open_field(80);
  m_session->world().set_presentation_enabled(true);
  wall_off_column(40, 40);
  EntityID const id = spawn(Game::Units::SpawnType::Spearman, world_of(30, 40), 90.0F);
  auto* entity = m_session->world().get_entity(id);
  entity->get_component<UnitComponent>()->render_individuals_per_unit_override = 30;
  auto const layout = Game::Systems::FormationCombat::resolve_layout(*entity);
  CommandService::move_unit(m_session->world(), id, world_of(58, 40));
  double const step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 30.0; elapsed += step) {
    run_for(step);
    auto const* traversal =
        entity->get_component<Engine::Core::UnitTraversalLayoutStateComponent>();
    ASSERT_NE(traversal, nullptr);
    EXPECT_EQ(traversal->target_files, traversal->normal_files);
    EXPECT_GE(traversal->lateral_scale, traversal->minimum_lateral_scale);
    float const sign = traversal->about_faced ? -1.0F : 1.0F;
    for (auto const& slot : layout.all_slots) {
      auto const* placed = traversal->slot_for(slot.index);
      ASSERT_NE(placed, nullptr);
      EXPECT_EQ(placed->row, slot.row);
      EXPECT_EQ(placed->col, slot.col);
      EXPECT_NEAR(placed->current_local_x,
                  sign * slot.local_x * traversal->lateral_scale,
                  1e-5F);
      EXPECT_NEAR(placed->current_local_z,
                  sign * slot.local_z * traversal->lateral_scale,
                  1e-5F);
    }
  }

  EXPECT_GT(position_of(id).x(), world_of(54, 40).x());
  for (auto const& anchor :
       Game::Systems::FormationCombat::soldier_spatial_anchors(*entity)) {
    EXPECT_GT(anchor.world_x, world_of(40, 40).x());
  }
}

TEST_F(FormationMovementRegressionTest,
       SingleBodyCrossesOneCellGapWithoutChangingSize) {
  open_field();
  m_session->world().set_presentation_enabled(true);
  m_session->world().request_render_snapshots();
  wall_off_column(24, 24);
  auto const id = spawn(Game::Units::SpawnType::Elephant, world_of(14, 24));
  auto* entity = m_session->world().get_entity(id);
  auto const scale = entity->get_component<TransformComponent>()->scale;
  CommandService::move_unit(m_session->world(), id, world_of(34, 24));
  double const step = m_session->clock().tick_seconds();
  for (double elapsed = 0.0; elapsed < 30.0; elapsed += step) {
    run_for(step);
    auto const snapshot = m_session->world().acquire_render_snapshot();
    auto const* rendered = snapshot != nullptr ? snapshot->get_entity(id) : nullptr;
    ASSERT_NE(rendered, nullptr);
    auto const* transform = rendered->get_component<TransformComponent>();
    ASSERT_NE(transform, nullptr);
    EXPECT_FLOAT_EQ(transform->scale.x, scale.x);
    EXPECT_FLOAT_EQ(transform->scale.z, scale.z);
  }
  EXPECT_GT(position_of(id).x(), world_of(30, 24).x());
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

} // namespace

TEST_F(TightGapNavigationTest, ScratchGateLineHalfCell) {
  open_field(30);
  auto& pf = pathfinder();
  auto place = [&](Game::Units::SpawnType type, float x, float z) {
    Game::Units::SpawnParams params;
    params.position = QVector3D(x, 0.0F, z);
    params.player_id = k_owner;
    params.spawn_type = type;
    params.nation_id = Game::Systems::NationID::RomanRepublic;
    m_factory->create(type, m_session->world(), params);
  };
  for (float x : {-7.0F, -5.0F, -3.0F, -1.0F, 7.0F, 9.0F, 11.0F, 13.0F}) {
    place(Game::Units::SpawnType::WallSegment, x, 0.0F);
  }
  place(Game::Units::SpawnType::WallGate, 0.0F, 0.0F);
  Game::Systems::WallNetworkService::refresh_world(m_session->world());
  pf.mark_navigation_grid_dirty();
  pf.update_navigation_grid();

  const auto origin = cell_of(QVector3D(0.0F, 0.0F, 0.0F));
  std::printf("origin cell (%d,%d) -> world (%.2f,%.2f)\n",
              origin.x,
              origin.y,
              NavGrid::grid_to_world(origin).x(),
              NavGrid::grid_to_world(origin).z());
  for (int dz = -5; dz <= 4; ++dz) {
    std::string row;
    for (int dx = -8; dx <= 8; ++dx) {
      row += pf.is_walkable(origin.x + dx, origin.y + dz) ? '.' : '#';
    }
    std::printf("z=%6.1f %s\n",
                NavGrid::grid_to_world({origin.x, origin.y + dz}).z(),
                row.c_str());
  }
  for (float z : {-3.5F, -2.5F, -1.5F}) {
    for (float x : {0.5F, 1.5F}) {
      std::printf("walkable(%.1f,%.1f)=%d\n",
                  x,
                  z,
                  static_cast<int>(pf.is_world_position_walkable(QVector3D(x, 0, z))));
    }
  }
}
