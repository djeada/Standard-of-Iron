#include "structure_placement_service.h"

#include "../core/ambient_session.h"
#include "../core/world.h"
#include "../map/map_transformer.h"
#include "../units/building_spawn_setup.h"
#include "../units/factory.h"
#include "../units/spawn_type.h"
#include "../units/unit.h"
#include "nation_registry.h"
#include "player_feedback.h"
#include "player_resource_registry.h"
#include "systems/economy/build_site.h"
#include "systems/economy/construction_cost_catalog.h"
#include "systems/movement/command_service.h"
#include "systems/navigation/wall_network_service.h"

namespace Game::Systems {

auto StructurePlacementService::ground_ruling(
    const Engine::Core::World& world,
    const std::string& building_type,
    float x,
    float z,
    float rotation_y,
    std::span<const Engine::Core::EntityID> crew,
    int yielding_owner) -> PlacementRuling {
  if (!Game::Units::construction_spawn_type(building_type)) {
    return PlacementRuling::UnknownStructure;
  }
  const auto verdict = assess_ground(world, building_type, x, z, 0, rotation_y, crew);
  if (verdict == GroundVerdict::Clear &&
      troops_stand_on(
          world, building_type, x, z, rotation_y, crew, false, yielding_owner)) {
    return PlacementRuling::BlockedByTroops;
  }
  return ruling_for(verdict);
}

auto StructurePlacementService::clear_own_troops(
    Engine::Core::World& world,
    int owner_id,
    const std::string& building_type,
    float x,
    float z,
    float rotation_y,
    std::span<const Engine::Core::EntityID> crew) -> std::size_t {
  const auto troops =
      troops_to_step_aside(world, building_type, x, z, rotation_y, crew, owner_id);
  if (troops.empty()) {
    return 0;
  }
  std::vector<CommandService::MoveIntent> intents;
  intents.reserve(troops.size());
  for (const auto id : troops) {
    intents.push_back(
        {.unit_id = id,
         .target = step_aside_point(world, building_type, x, z, rotation_y, id),
         .facing_angle = std::nullopt});
  }
  CommandService::move_units(world,
                             intents,
                             {.kind = MoveOrderKind::PlayerMove,
                              .preserve_formation_mode = true,
                              .prefer_own_routes = true});
  return troops.size();
}

auto StructurePlacementService::ruling_for(GroundVerdict verdict) -> PlacementRuling {
  switch (verdict) {
  case GroundVerdict::Occupied:
    return PlacementRuling::BlockedByStructure;
  case GroundVerdict::Impassable:
    return PlacementRuling::BlockedByObstacle;
  case GroundVerdict::Water:
    return PlacementRuling::BlockedByWater;
  case GroundVerdict::Uneven:
    return PlacementRuling::BlockedByGround;
  case GroundVerdict::OffMap:
    return PlacementRuling::OutsideBattlefield;
  case GroundVerdict::BlocksPassage:
    return PlacementRuling::BlocksPassage;
  case GroundVerdict::Clear:
    break;
  }
  return PlacementRuling::Ok;
}

auto StructurePlacementService::ruling(Engine::Core::World& world,
                                       int owner_id,
                                       const std::string& building_type,
                                       const QVector3D& position,
                                       float rotation_y) -> PlacementRuling {
  const auto type = Game::Units::construction_spawn_type(building_type);
  // These sites need a crew, even when instant placement is available.
  if (!type || !Game::Units::is_building_spawn(*type) ||
      Game::Units::is_field_defence(*type)) {
    return PlacementRuling::UnknownStructure;
  }
  if (const auto ground = ground_ruling(
          world, building_type, position.x(), position.z(), rotation_y, {}, owner_id);
      ground != PlacementRuling::Ok) {
    return ground;
  }
  const auto costs = construction_cost_info(building_type).resource_costs;
  if (!costs.empty() &&
      !Game::Session::services_for(world).economy->has_at_least(owner_id, costs)) {
    return PlacementRuling::Unaffordable;
  }
  if (Game::Map::MapTransformer::get_factory_registry() == nullptr) {
    return PlacementRuling::NoFactory;
  }
  return PlacementRuling::Ok;
}

auto StructurePlacementService::place(Engine::Core::World& world,
                                      int owner_id,
                                      const std::string& building_type,
                                      const QVector3D& position,
                                      float rotation_y) -> Engine::Core::EntityID {
  if (ruling(world, owner_id, building_type, position, rotation_y) !=
      PlacementRuling::Ok) {
    return Engine::Core::NULL_ENTITY;
  }
  auto registry = Game::Map::MapTransformer::get_factory_registry();
  const auto spawn_type = Game::Units::spawn_typeFromString(building_type);

  auto& nations = *Game::Session::services_for(world).nations;
  const auto* nation = nations.get_nation_for_player(owner_id);

  Game::Units::SpawnParams params;
  params.position = position;
  params.rotation_y = rotation_y;
  params.player_id = owner_id;
  params.ai_controlled = false;
  params.nation_id = nation != nullptr ? nation->id : nations.default_nation_id();
  params.is_initial_spawn = false;
  params.spawn_type = *spawn_type;

  clear_own_troops(
      world, owner_id, building_type, position.x(), position.z(), rotation_y);
  auto unit = registry->create(params.spawn_type, world, params);
  if (!unit) {
    return Engine::Core::NULL_ENTITY;
  }
  const auto costs = construction_cost_info(building_type).resource_costs;
  Game::Session::services_for(world).economy->spend(owner_id, costs);
  announce_spent_at(owner_id, position.x(), position.y(), position.z(), costs);
  if (params.spawn_type == Game::Units::SpawnType::WallSegment) {
    WallNetworkService::refresh_world(world);
  }
  return unit->id();
}

} // namespace Game::Systems
