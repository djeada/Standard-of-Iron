#pragma once

#include <cmath>
#include <gtest/gtest.h>
#include <memory>

#include "core/component.h"
#include "core/entity.h"
#include "core/world.h"
#include "game/command/command_queue.h"
#include "game/map/terrain_service.h"
#include "game/session/session_context.h"
#include "game/systems/building_collision_registry.h"
#include "game/systems/default_content.h"
#include "game/systems/formation_combat_geometry.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/nav_grid.h"
#include "game/systems/owner_registry.h"
#include "units/factory.h"
#include "units/unit.h"

namespace TestSupport::Melee {

using Engine::Core::AttackComponent;
using Engine::Core::CreaturePresentationComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;

class MeleeEngagementTest : public ::testing::Test {
protected:
  // Standalone worlds use the active session for navigation and army orders.
  // Keep those registries local to the fight, even when entity IDs are reused.
  Game::Session::SessionContext m_session;
  Game::Session::ScopedSession m_active_session{m_session};
  Game::Command::ScopedImmediateDispatch immediate_orders;

  void SetUp() override {
    auto& owners = Game::Systems::OwnerRegistry::instance();
    owners.clear();
    owners.register_owner_with_id(1, Game::Systems::OwnerType::Player, "Player");
    owners.set_owner_team(1, 1);
    owners.register_owner_with_id(2, Game::Systems::OwnerType::AI, "Enemy");
    owners.set_owner_team(2, 2);
    owners.set_local_player_id(1);

    auto& nations = Game::Systems::NationRegistry::instance();
    nations.clear();
    Game::Systems::initialize_default_content(nations);

    Game::Map::MapDefinition map_definition;
    map_definition.grid.width = 48;
    map_definition.grid.height = 48;
    map_definition.grid.tile_size = 1.0F;
    map_definition.biome.procedural_boulders_enabled = false;
    map_definition.biome.procedural_iron_ore_enabled = false;
    map_definition.biome.procedural_trees_enabled = false;
    Game::Map::TerrainService::instance().initialize(map_definition);
    Game::Systems::NavGrid::initialize(48, 48);

    registry = std::make_shared<Game::Units::UnitFactoryRegistry>();
    Game::Units::register_built_in_units(*registry);
  }

  void TearDown() override {
    Game::Systems::BuildingCollisionRegistry::instance().clear();
    Game::Map::TerrainService::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::OwnerRegistry::instance().clear();
  }

  auto spawn(Engine::Core::World& world,
             Game::Units::SpawnType type,
             int owner_id,
             const QVector3D& position,
             Game::Systems::NationID nation) -> Engine::Core::Entity* {
    auto* entity = spawn_formation(world, type, owner_id, position, nation);
    if (entity != nullptr) {
      if (auto* unit_comp = entity->get_component<UnitComponent>()) {
        unit_comp->render_individuals_per_unit_override = 1;
      }
    }
    return entity;
  }

  auto spawn_formation(Engine::Core::World& world,
                       Game::Units::SpawnType type,
                       int owner_id,
                       const QVector3D& position,
                       Game::Systems::NationID nation) -> Engine::Core::Entity* {
    Game::Units::SpawnParams params;
    params.position = position;
    params.player_id = owner_id;
    params.spawn_type = type;
    params.nation_id = nation;
    params.is_initial_spawn = true;
    auto unit = registry->create(type, world, params);
    if (!unit) {
      return nullptr;
    }
    return world.get_entity(unit->id());
  }

  static void order_attack(Engine::Core::Entity& attacker,
                           const Engine::Core::Entity& target) {
    auto* attack_target = attacker.add_component<Engine::Core::AttackTargetComponent>();
    attack_target->target_id = target.get_id();
    attack_target->should_chase = true;
  }

  static auto separation(const Engine::Core::Entity& first,
                         const Engine::Core::Entity& second) -> float {
    const auto* from = first.get_component<TransformComponent>();
    const auto* to = second.get_component<TransformComponent>();
    if (from == nullptr || to == nullptr) {
      return 0.0F;
    }
    return std::hypot(to->position.x - from->position.x,
                      to->position.z - from->position.z);
  }

  static auto strike_distance(const Engine::Core::Entity& attacker,
                              const Engine::Core::Entity& target) -> float {
    auto const geometry =
        Game::Systems::FormationCombat::contact_geometry(attacker, target);
    return Game::Systems::FormationCombat::single_combat_strike_distance(
        attacker, target, geometry);
  }

  std::shared_ptr<Game::Units::UnitFactoryRegistry> registry;
};

} // namespace TestSupport::Melee
