#pragma once

#include <QVector3D>

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>

#include "game/core/component.h"
#include "game/core/height_over_ground.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/map_transformer.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/default_content.h"
#include "game/systems/movement/command_service.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/navigation/navigation_service.h"
#include "game/systems/navigation/wall_walk_network.h"
#include "game/systems/owner_registry.h"
#include "game/systems/runtime_system_registry.h"
#include "game/units/factory.h"
#include "game/units/spawn_type.h"
#include "game/util/planar_math.h"

namespace TestSupport {

// A flat field that two hostile towns share. Whatever stands on it was built the way
// the game builds it, and time passes on it as it does in a match.
class WalledField {
public:
  using EntityID = Engine::Core::EntityID;
  using PlanarPoint = Game::Systems::PlanarPoint;
  using SpawnType = Game::Units::SpawnType;

  static constexpr int k_defender = 1;
  static constexpr int k_attacker = 2;

  WalledField()
      : m_active(m_session)
      , m_factory(std::make_shared<Game::Units::UnitFactoryRegistry>()) {
    constexpr int k_size = 97;
    Game::Map::MapDefinition map;
    map.grid.width = k_size;
    map.grid.height = k_size;
    map.grid.tile_size = 1.0F;
    map.biome.procedural_boulders_enabled = false;
    map.biome.procedural_iron_ore_enabled = false;
    map.biome.procedural_trees_enabled = false;
    for (int const owner : {k_defender, k_attacker}) {
      m_session.owners().register_owner_with_id(
          owner, Game::Systems::OwnerType::Player, "town");
      m_session.owners().set_owner_team(owner, owner);
    }
    Game::Systems::initialize_default_content(m_session.nations());
    Game::Systems::register_runtime_systems(world());
    Game::Units::register_built_in_units(*m_factory);
    Game::Map::MapTransformer::setFactoryRegistry(m_factory);
    m_session.terrain().initialize(map);
    Game::Systems::NavGrid::initialize(k_size, k_size);
  }
  ~WalledField() { Game::Map::MapTransformer::setFactoryRegistry(nullptr); }
  WalledField(const WalledField&) = delete;
  auto operator=(const WalledField&) -> WalledField& = delete;
  WalledField(WalledField&&) = delete;
  auto operator=(WalledField&&) -> WalledField& = delete;

  [[nodiscard]] auto world() -> Engine::Core::World& { return m_session.world(); }
  [[nodiscard]] auto walks() -> const Game::Systems::WallWalkNetwork& {
    return m_session.navigation().wall_walks();
  }

  auto place(SpawnType type,
             PlanarPoint at,
             int owner,
             float facing_degrees = 0.0F) -> EntityID {
    Game::Units::SpawnParams params;
    params.position = QVector3D(at.x, 0.0F, at.z);
    params.rotation_y = facing_degrees;
    params.player_id = owner;
    params.spawn_type = type;
    auto const unit = m_factory->create(type, world(), params);
    return unit != nullptr ? unit->id() : 0U;
  }

  // Pieces of wall end to end along x, the first of them here.
  auto wall_along_x(PlanarPoint from, int pieces, int owner) -> std::vector<EntityID> {
    constexpr float k_apart = 2.0F;
    std::vector<EntityID> wall;
    for (int piece = 0; piece < pieces; ++piece) {
      wall.push_back(
          place(SpawnType::WallSegment,
                {.x = from.x + (k_apart * static_cast<float>(piece)), .z = from.z},
                owner));
    }
    return wall;
  }

  void send(EntityID company, PlanarPoint to) {
    Game::Systems::CommandService::move_unit(
        world(), company, QVector3D(to.x, 0.0F, to.z));
  }

  // Lets time pass until this holds, and says whether it did before `seconds` were
  // over.
  template <typename Done>
  auto runs_until(float seconds, Done&& done) -> bool {
    auto const step = static_cast<float>(m_session.clock().tick_seconds());
    for (float passed = 0.0F; passed < seconds && !done(); passed += step) {
      world().update(step);
    }
    return done();
  }
  void runs_for(float seconds) {
    runs_until(seconds, [] { return false; });
  }

  [[nodiscard]] auto at(EntityID id) -> PlanarPoint {
    auto const& place = world().try_get<Engine::Core::TransformComponent>(id)->position;
    return {.x = place.x, .z = place.z};
  }
  [[nodiscard]] auto
  men(EntityID company) -> std::vector<Engine::Core::FormationSoldierPresentation> {
    auto const* ranks =
        world().try_get<Engine::Core::FormationPresentationComponent>(company);
    std::vector<Engine::Core::FormationSoldierPresentation> alive;
    if (ranks != nullptr) {
      std::ranges::copy_if(ranks->soldiers,
                           std::back_inserter(alive),
                           [](const auto& soldier) { return soldier.alive; });
    }
    return alive;
  }
  // Whether every man of a company stands this high, give or take a hand's breadth.
  [[nodiscard]] auto all_stand_at(EntityID company, float height) -> bool {
    constexpr float k_a_hand = 0.1F;
    auto const soldiers = men(company);
    return !soldiers.empty() && std::ranges::all_of(soldiers, [&](const auto& soldier) {
      return std::abs(soldier.elevation - height) < k_a_hand;
    });
  }

private:
  Game::Session::SessionContext m_session;
  Game::Session::ScopedSession m_active;
  std::shared_ptr<Game::Units::UnitFactoryRegistry> m_factory;
};

} // namespace TestSupport
