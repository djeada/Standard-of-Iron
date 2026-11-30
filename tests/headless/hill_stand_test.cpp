#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <numbers>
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
#include "tests/support/hill_plateaus.h"

namespace {

using Engine::Core::EntityID;
using Game::Session::SessionContext;
using Game::Systems::CommandService;
using Game::Systems::NavGrid;
using Game::Units::SpawnType;

constexpr int k_owner = 1;
constexpr int k_grid = 160;
constexpr float k_off_top_drop = 0.6F;
constexpr float k_crushed_gap = 0.15F;

struct HillCase {
  const char* name;
  Game::Map::HillShape shape;
  float radius;
  float extent;
  float thickness;
};

constexpr std::array<HillCase, 4> k_hills{{
    {"broad", Game::Map::HillShape::Blob, 22.0F, 0.0F, 0.0F},
    {"small", Game::Map::HillShape::Blob, 11.0F, 0.0F, 0.0F},
    {"ridge", Game::Map::HillShape::Corridor, 26.0F, 60.0F, 16.0F},
    {"ring", Game::Map::HillShape::Ring, 26.0F, 60.0F, 14.0F},
}};

struct Footing {
  int men{0};
  int off_top{0};
  float worst_drop{0.0F};
  float closest_pair{std::numeric_limits<float>::max()};
};

class HillStandTest : public ::testing::Test {
protected:
  void SetUp() override {
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Systems::initialize_default_content(
        Game::Systems::NationRegistry::instance());
    m_factory = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*m_factory);
  }

  void TearDown() override {
    m_scope.reset();
    m_session.reset();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
  }

  void raise(const HillCase& hill_case) {
    m_scope.reset();
    m_session.reset();
    Game::Map::MapDefinition map;
    map.grid.width = k_grid;
    map.grid.height = k_grid;
    map.grid.tile_size = 1.0F;
    map.coordSystem = Game::Map::CoordSystem::World;
    map.biome.procedural_boulders_enabled = false;
    map.biome.procedural_iron_ore_enabled = false;
    map.biome.procedural_trees_enabled = false;

    Game::Map::TerrainFeature hill;
    hill.type = Game::Map::TerrainType::Hill;
    hill.radius = hill_case.radius;
    hill.height = 6.0F;
    hill.shape = hill_case.shape;
    if (hill_case.shape != Game::Map::HillShape::Blob) {
      hill.width = hill_case.extent;
      hill.depth = hill_case.extent;
      hill.thickness = hill_case.thickness;
    }
    hill.entrances.emplace_back(-(hill_case.radius + 4.0F), 0.0F, 0.0F);
    map.terrain.push_back(hill);

    m_session = std::make_unique<SessionContext>();
    m_session->world().set_presentation_enabled(true);
    m_scope = std::make_unique<Game::Session::ScopedSession>(*m_session);
    m_session->owners().register_owner_with_id(
        k_owner, Game::Systems::OwnerType::Player, "carthage");
    m_session->owners().set_owner_team(k_owner, 1);
    Game::Systems::initialize_default_content(m_session->nations());
    Game::Systems::register_runtime_systems(m_session->world());
    m_session->terrain().initialize(map);
    NavGrid::initialize(k_grid, k_grid);
    NavGrid::get_pathfinder()->update_navigation_grid();
  }

  [[nodiscard]] auto crown_cells() const -> std::vector<QVector3D> {
    std::vector<QVector3D> cells;
    auto const plateaus = TestSupport::hill_plateaus(k_grid);
    if (plateaus.empty()) {
      return cells;
    }
    auto const* heights = m_session->terrain().get_height_map();
    for (auto const& cell : TestSupport::crown_of(plateaus.front(), *heights, 0.9F)) {
      cells.push_back(NavGrid::grid_to_world(cell));
    }
    return cells;
  }

  [[nodiscard]] static auto farthest_along(const std::vector<QVector3D>& cells,
                                           const QVector3D& from,
                                           float bearing) -> QVector3D {
    QVector3D const out(std::cos(bearing), 0.0F, std::sin(bearing));
    QVector3D best = from;
    float best_reach = -std::numeric_limits<float>::max();
    for (auto const& cell : cells) {
      QVector3D const away = cell - from;
      float const along = QVector3D::dotProduct(away, out);
      float const aside = (away - out * along).length();
      if (aside < 1.5F && along > best_reach) {
        best_reach = along;
        best = cell;
      }
    }
    return best;
  }

  [[nodiscard]] static auto nearest_to(const std::vector<QVector3D>& cells,
                                       const QVector3D& wanted) -> QVector3D {
    return *std::min_element(
        cells.begin(), cells.end(), [&](auto const& a, auto const& b) {
          return (a - wanted).lengthSquared() < (b - wanted).lengthSquared();
        });
  }

  auto spawn(SpawnType type, const QVector3D& at) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = at;
    params.player_id = k_owner;
    params.spawn_type = type;
    params.nation_id = Game::Systems::NationID::Carthage;
    auto unit = m_factory->create(type, m_session->world(), params);
    return unit ? unit->id() : 0;
  }

  void run(double seconds) {
    double const step = m_session->clock().tick_seconds();
    for (double elapsed = 0.0; elapsed < seconds; elapsed += step) {
      m_session->clock().advance(step);
      while (m_session->clock().consume_tick()) {
        m_session->world().update(static_cast<float>(step));
      }
    }
  }

  void judge(EntityID id, Footing& footing) {
    auto& world = m_session->world();
    auto const* transform = world.try_get<Engine::Core::TransformComponent>(id);
    auto const* presentation =
        world.try_get<Engine::Core::FormationPresentationComponent>(id);
    if (transform == nullptr || presentation == nullptr) {
      return;
    }
    auto const* heights = m_session->terrain().get_height_map();
    float const top =
        heights->get_height_at(transform->position.x, transform->position.z);
    std::vector<QVector3D> men;
    for (auto const& soldier : presentation->soldiers) {
      if (soldier.alive && soldier.world_motion_valid) {
        men.emplace_back(soldier.world_x, 0.0F, soldier.world_z);
      }
    }
    for (std::size_t i = 0; i < men.size(); ++i) {
      ++footing.men;
      float const drop = top - heights->get_height_at(men[i].x(), men[i].z());
      footing.worst_drop = std::max(footing.worst_drop, drop);
      footing.off_top += drop > k_off_top_drop ? 1 : 0;
      for (std::size_t j = i + 1; j < men.size(); ++j) {
        footing.closest_pair =
            std::min(footing.closest_pair, (men[i] - men[j]).length());
      }
    }
  }

  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
  std::unique_ptr<SessionContext> m_session;
  std::unique_ptr<Game::Session::ScopedSession> m_scope;
};

TEST_F(HillStandTest, ACompanyStandingOnAHilltopKeepsEveryManOnTheTop) {
  constexpr int k_bearings = 8;
  for (auto const& hill_case : k_hills) {
    for (auto const type : {SpawnType::Swordsman,
                            SpawnType::Spearman,
                            SpawnType::Archer,
                            SpawnType::MountedSwordsman}) {
      Footing footing;
      for (int bearing = 0; bearing < k_bearings; ++bearing) {
        raise(hill_case);
        auto const crown = crown_cells();
        ASSERT_FALSE(crown.empty()) << hill_case.name;
        QVector3D middle;
        for (auto const& cell : crown) {
          middle += cell;
        }
        middle /= static_cast<float>(crown.size());
        QVector3D const start = nearest_to(crown, middle);
        QVector3D const rim = farthest_along(crown,
                                             start,
                                             static_cast<float>(bearing) * 2.0F *
                                                 std::numbers::pi_v<float> /
                                                 static_cast<float>(k_bearings));
        auto const troop = spawn(type, start);
        ASSERT_NE(troop, 0U);
        run(3.0);
        CommandService::move_unit(m_session->world(), troop, rim);
        run(25.0);
        judge(troop, footing);
      }
      EXPECT_EQ(footing.off_top, 0)
          << hill_case.name << " type " << static_cast<int>(type) << ": "
          << footing.off_top << " of " << footing.men
          << " men stood below the hilltop, the lowest " << footing.worst_drop << " m";
      EXPECT_GT(footing.closest_pair, k_crushed_gap)
          << hill_case.name << " type " << static_cast<int>(type)
          << ": men stood inside one another";
    }
  }
}

} // namespace
