#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <memory>
#include <string>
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

namespace {

using Engine::Core::EntityID;
using Game::Systems::CommandService;
using Game::Systems::NavGrid;
using Game::Systems::Point;
using Type = Game::Units::SpawnType;

constexpr int k_map = 64;
constexpr int k_owner = 1;
constexpr int k_ally = 2;
// Two men nearer than this stand in one another.
constexpr float k_bodies_touch = 0.26F;

struct Troop {
  Type type{Type::Swordsman};
  Point from;
  Point to;
  int owner{k_owner};
};

struct Man {
  EntityID company{0};
  float x{0.0F};
  float z{0.0F};
};

// What a march of several companies came to.
struct March {
  int arrived{0};
  float slowest_seconds{0.0F};
  // The share of the men who stood in a man of another company, over the whole march
  // and when it was over.
  float inside_share{0.0F};
  float inside_at_end{0.0F};
};

class FriendlyPassageTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::initialize_default_content(
        Game::Systems::NationRegistry::instance());
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);
    open_field();
  }

  void TearDown() override {
    m_units.clear();
    m_scope.reset();
    m_session.reset();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
  }

  void open_field() {
    Game::Map::MapDefinition map;
    map.grid.width = k_map;
    map.grid.height = k_map;
    map.grid.tile_size = 1.0F;
    map.biome.procedural_boulders_enabled = false;
    map.biome.procedural_iron_ore_enabled = false;
    map.biome.procedural_trees_enabled = false;
    m_units.clear();
    m_scope.reset();
    m_session = std::make_unique<Game::Session::SessionContext>();
    // The men are what this is about.
    m_session->world().set_presentation_enabled(true);
    m_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
    for (int const owner : {k_owner, k_ally}) {
      m_session->owners().register_owner_with_id(
          owner, Game::Systems::OwnerType::Player, "carthage");
      m_session->owners().set_owner_team(owner, 1);
    }
    Game::Systems::initialize_default_content(m_session->nations());
    Game::Systems::register_runtime_systems(m_session->world());
    m_session->terrain().initialize(map);
    NavGrid::initialize(k_map, k_map);
  }

  void wall_with_a_gap(int column, int first_open, int open_cells) {
    for (int row = 0; row < k_map; ++row) {
      if (row >= first_open && row < first_open + open_cells) {
        continue;
      }
      auto const at = NavGrid::grid_to_world(Point(column, row));
      auto* entity = m_session->world().create_entity();
      entity->add_component<Engine::Core::TransformComponent>(at.x(), 0.0F, at.z());
      auto* unit =
          entity->add_component<Engine::Core::UnitComponent>(400, 400, 0.0F, 0.0F);
      unit->owner_id = k_owner;
      unit->spawn_type = Type::WallSegment;
      entity->add_component<Engine::Core::BuildingComponent>();
      Game::Systems::BuildingCollisionRegistry::instance().register_footprint(
          {at.x(), at.z(), 1.0F, 1.0F, k_owner, entity->get_id(), 0.0F});
    }
    auto* pathfinder = NavGrid::get_pathfinder();
    pathfinder->mark_navigation_grid_dirty();
    pathfinder->update_navigation_grid();
  }

  void advance(float seconds) {
    double const tick = m_session->clock().tick_seconds();
    for (double passed = 0.0; passed < seconds; passed += tick) {
      m_session->clock().advance(tick);
      while (m_session->clock().consume_tick()) {
        m_session->world().update(static_cast<float>(tick));
      }
    }
  }

  auto spawn(const Troop& troop) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = NavGrid::grid_to_world(troop.from);
    params.player_id = troop.owner;
    params.spawn_type = troop.type;
    params.rotation_y = troop.to.x >= troop.from.x ? 90.0F : 270.0F;
    params.nation_id = Game::Systems::NationID::Carthage;
    m_units.push_back(m_factory->create(troop.type, m_session->world(), params));
    return m_units.back()->id();
  }

  [[nodiscard]] auto
  inside_another(const std::vector<EntityID>& companies) const -> float {
    std::vector<Man> men;
    for (auto const id : companies) {
      auto const* ranks =
          m_session->world().try_get<Engine::Core::FormationPresentationComponent>(id);
      for (auto const& soldier : ranks->soldiers) {
        men.push_back({.company = id, .x = soldier.world_x, .z = soldier.world_z});
      }
    }
    auto const inside = std::ranges::count_if(men, [&](const Man& one) {
      return std::ranges::any_of(men, [&](const Man& other) {
        return one.company != other.company &&
               std::hypot(one.x - other.x, one.z - other.z) < k_bodies_touch;
      });
    });
    return static_cast<float>(inside) / static_cast<float>(men.size());
  }

  auto march(const std::vector<Troop>& troops, float seconds) -> March {
    constexpr float k_look = 0.1F;
    std::vector<EntityID> ids;
    for (auto const& troop : troops) {
      ids.push_back(spawn(troop));
    }
    advance(1.0F);
    for (std::size_t i = 0; i < troops.size(); ++i) {
      if (troops[i].from != troops[i].to) {
        CommandService::move_unit(
            m_session->world(), ids[i], NavGrid::grid_to_world(troops[i].to));
      }
    }
    March result;
    std::vector<bool> home(troops.size());
    int looks = 0;
    for (float passed = 0.0F; passed < seconds; passed += k_look) {
      advance(k_look);
      for (std::size_t i = 0; i < troops.size(); ++i) {
        auto const& at = m_session->world()
                             .try_get<Engine::Core::TransformComponent>(ids[i])
                             ->position;
        auto const goal = NavGrid::grid_to_world(troops[i].to);
        if (!home[i] && std::hypot(at.x - goal.x(), at.z - goal.z()) < 1.0F) {
          home[i] = true;
          ++result.arrived;
          result.slowest_seconds = passed;
        }
      }
      result.inside_share += inside_another(ids);
      ++looks;
    }
    result.inside_share /= static_cast<float>(looks);
    result.inside_at_end = inside_another(ids);
    return result;
  }

  std::unique_ptr<Game::Session::SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
  std::vector<std::unique_ptr<Game::Units::Unit>> m_units;
};

TEST_F(FriendlyPassageTest, TwoArmiesChangePlacesAsFastAsOneCompanyAlone) {
  float const alone =
      march({{.from = Point(18, 32), .to = Point(46, 32)}}, 25.0F).slowest_seconds;
  open_field();
  std::vector<Troop> troops;
  for (int const column : {14, 18}) {
    for (int row = 24; row <= 40; row += 4) {
      Point const west(column, row);
      Point const east(column + 28, row);
      troops.push_back({.from = west, .to = east});
      troops.push_back(
          {.type = Type::Spearman, .from = east, .to = west, .owner = k_ally});
    }
  }
  auto const result = march(troops, 25.0F);
  EXPECT_EQ(result.arrived, static_cast<int>(troops.size()));
  EXPECT_LT(result.slowest_seconds, alone * 1.1F);
  EXPECT_LT(result.inside_share, 0.05F);
  EXPECT_EQ(result.inside_at_end, 0.0F);
}

TEST_F(FriendlyPassageTest, ACompanyWalksThroughRestingFriendsWhoTakeTheirPlacesAgain) {
  std::vector<Troop> troops{{.from = Point(18, 32), .to = Point(46, 32)}};
  for (int const column : {28, 32, 36}) {
    for (int const row : {28, 32, 36}) {
      troops.push_back({.type = Type::Spearman,
                        .from = Point(column, row),
                        .to = Point(column, row)});
    }
  }
  auto const result = march(troops, 25.0F);
  // Those who only stood there are home from the first look on.
  EXPECT_EQ(result.arrived, static_cast<int>(troops.size()));
  EXPECT_LT(result.inside_share, 0.02F);
  EXPECT_EQ(result.inside_at_end, 0.0F);
}

TEST_F(FriendlyPassageTest, TwoCompaniesPassInANarrowGate) {
  wall_with_a_gap(32, 32, 2);
  auto const result =
      march({{.from = Point(20, 32), .to = Point(44, 32)},
             {.type = Type::Spearman, .from = Point(44, 32), .to = Point(20, 32)}},
            30.0F);
  EXPECT_EQ(result.arrived, 2);
  EXPECT_EQ(result.inside_at_end, 0.0F);
}

} // namespace
