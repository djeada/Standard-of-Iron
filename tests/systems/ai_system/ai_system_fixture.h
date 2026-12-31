#pragma once

#include <gtest/gtest.h>
#include <utility>
#include <vector>

#include "game/command/command_queue.h"
#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/map/map_definition.h"
#include "game/map/terrain_service.h"
#include "game/systems/ai_system/ai_types.h"
#include "game/systems/nation_registry.h"
#include "game/systems/navigation/navigation_service.h"
#include "game/systems/owner_registry.h"
#include "game/systems/troop_profile_service.h"

namespace TestSupport {

class AISystemTest : public ::testing::Test {
protected:
  Game::Command::ScopedImmediateDispatch immediate_orders;

  static void clear_shared_state() {
    Game::Systems::OwnerRegistry::instance().clear();
    Game::Systems::NationRegistry::instance().clear();
    Game::Systems::TroopProfileService::instance().clear();
    Game::Map::TerrainService::instance().clear();
    if (auto* navigation = Game::Systems::NavigationService::active_or_null()) {
      navigation->clear();
    }
  }

  void SetUp() override { clear_shared_state(); }

  void TearDown() override { clear_shared_state(); }

  static auto make_unit(Engine::Core::EntityID id,
                        float x,
                        float z) -> Game::Systems::AI::EntitySnapshot {
    Game::Systems::AI::EntitySnapshot unit;
    unit.id = id;
    unit.spawn_type = Game::Units::SpawnType::Spearman;
    unit.owner_id = 3;
    unit.health = 100;
    unit.max_health = 100;
    unit.pos_x = x;
    unit.pos_z = z;
    unit.movement.has_component = true;
    unit.movement.has_target = false;
    return unit;
  }

  static auto make_enemy(Engine::Core::EntityID id,
                         float x,
                         float z) -> Game::Systems::AI::ContactSnapshot {
    Game::Systems::AI::ContactSnapshot enemy;
    enemy.id = id;
    enemy.owner_id = 7;
    enemy.health = 100;
    enemy.max_health = 100;
    enemy.pos_x = x;
    enemy.pos_z = z;
    enemy.spawn_type = Game::Units::SpawnType::Spearman;
    return enemy;
  }

  static auto make_enemy_building(Engine::Core::EntityID id,
                                  float x,
                                  float z) -> Game::Systems::AI::ContactSnapshot {
    auto building = make_enemy(id, x, z);
    building.is_building = true;
    building.spawn_type = Game::Units::SpawnType::Barracks;
    return building;
  }

  static auto make_builder(Engine::Core::EntityID id,
                           float x,
                           float z) -> Game::Systems::AI::EntitySnapshot {
    auto builder = make_unit(id, x, z);
    builder.spawn_type = Game::Units::SpawnType::Builder;
    builder.builder_production.has_component = true;
    return builder;
  }

  static auto make_building(Engine::Core::EntityID id,
                            float x,
                            float z,
                            Game::Units::SpawnType spawn_type)
      -> Game::Systems::AI::EntitySnapshot {
    auto building = make_unit(id, x, z);
    building.is_building = true;
    building.spawn_type = spawn_type;
    return building;
  }

  static auto
  add_world_unit(Engine::Core::World& world,
                 int owner_id,
                 float x,
                 float z,
                 float vision_range,
                 bool ai_controlled,
                 bool is_building = false,
                 Game::Units::SpawnType spawn_type = Game::Units::SpawnType::Spearman)
      -> Engine::Core::Entity* {
    auto* entity = world.create_entity();
    (void)entity->add_component<Engine::Core::TransformComponent>(x, 0.0F, z);
    auto* unit = entity->add_component<Engine::Core::UnitComponent>(
        100, 100, 1.0F, vision_range);
    unit->owner_id = owner_id;
    unit->spawn_type = spawn_type;
    if (ai_controlled) {
      (void)entity->add_component<Engine::Core::AIControlledComponent>();
    }
    if (is_building) {
      (void)entity->add_component<Engine::Core::BuildingComponent>();
    }
    return entity;
  }

  static void register_sepulcher_nation(int owner_id = 3) {
    Game::Systems::Nation nation;
    nation.id = Game::Systems::NationID::IronSepulcher;
    nation.display_name = "The Iron Sepulcher";
    nation.playable = false;
    nation.has_economy = false;
    nation.ai_profile = "sepulcher_defense";
    nation.selectable_in_skirmish = false;
    Game::Systems::NationRegistry::instance().register_nation(std::move(nation));
    Game::Systems::NationRegistry::instance().set_player_nation(
        owner_id, Game::Systems::NationID::IronSepulcher);
  }

  static void supply_barracks(Game::Systems::AI::AISnapshot& snapshot) {
    snapshot.has_resource_snapshot = true;
    snapshot.resources.set(Game::Systems::ResourceType::Wood, 120);
    snapshot.resources.set(Game::Systems::ResourceType::Iron, 60);
  }

  static void register_economy_nation(int owner_id = 3) {
    Game::Systems::Nation nation;
    nation.id = Game::Systems::NationID::RomanRepublic;
    nation.display_name = "Rome";
    nation.playable = true;
    nation.has_economy = true;
    nation.ai_profile = "standard";

    Game::Systems::TroopType archer;
    archer.unit_type = Game::Units::TroopType::Archer;
    archer.display_name = "Archer";
    archer.is_melee = false;
    archer.priority = 1;
    nation.available_troops.push_back(archer);

    Game::Systems::TroopType spearman;
    spearman.unit_type = Game::Units::TroopType::Spearman;
    spearman.display_name = "Spearman";
    spearman.is_melee = true;
    spearman.priority = 1;
    nation.available_troops.push_back(spearman);

    Game::Systems::NationRegistry::instance().register_nation(std::move(nation));
    Game::Systems::NationRegistry::instance().set_player_nation(
        owner_id, Game::Systems::NationID::RomanRepublic);
  }

  static auto make_barracks(Engine::Core::EntityID id,
                            float x,
                            float z,
                            int queue_size = 0) -> Game::Systems::AI::EntitySnapshot {
    auto barracks = make_building(id, x, z, Game::Units::SpawnType::Barracks);
    barracks.production.has_component = true;
    barracks.production.max_units = 50;
    barracks.production.produced_count = 0;
    barracks.production.queue_size = queue_size;

    barracks.production.manpower_available = 500;
    return barracks;
  }

  static void initialize_world_props(const std::vector<Game::Map::WorldProp>& props) {
    Game::Map::TerrainService::instance().restore_from_serialized(
        8,
        8,
        1.0F,
        std::vector<float>(64, 0.0F),
        std::vector<Game::Map::TerrainType>(64, Game::Map::TerrainType::Flat),
        {},
        {},
        {},
        {},
        props,
        props);
  }
};

} // namespace TestSupport
