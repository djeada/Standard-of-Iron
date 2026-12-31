#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include "game/core/component.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/default_content.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/pathfinding.h"
#include "game/systems/owner_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"

namespace TestSupport::Navigation {

using Engine::Core::EntityID;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;
using Game::Session::SessionContext;
using Game::Systems::CommandService;
using Game::Systems::NavGrid;
using Game::Systems::Point;

inline constexpr int k_owner = 1;

inline constexpr int k_bare_field = 31;
inline constexpr int k_map = 48;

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

} // namespace TestSupport::Navigation
