#include "terrain_alignment_system.h"

#include <QVector3D>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>

#include "core/ambient_session.h"
#include "core/commander_ride.h"
#include "core/component_commander.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/scrambler.h"
#include "core/system_context.h"
#include "core/vessel.h"
#include "core/world.h"
#include "led_ground.h"
#include "map/terrain_service.h"
#include "pathfinding.h"
#include "systems/building_collision_registry.h"
#include "units/spawn_type.h"

namespace Game::Systems {

void TerrainAlignmentSystem::run(Engine::Core::SystemContext& context) {
  auto& terrain_service = *Game::Session::services_for(context.world()).terrain;

  if (!terrain_service.is_initialized()) {
    return;
  }

  if (std::uint64_t const revision = terrain_service.navigation_topology_revision();
      revision != m_terrain_revision) {
    m_footings.clear();
    m_terrain_revision = revision;
  }

  auto const building_revision = Pathfinding::building_collisions().blocker_revision();
  // The riding motor places both horses and elephants at their actual feet.
  // Reapplying cached terrain here puts a mount below its rider on a floor.
  using Ride = Engine::Core::CommanderRideComponent;
  std::vector<Engine::Core::EntityID> ridden;
  for (auto const id : context.entities_with<Ride>()) {
    auto const* ride = context.try_get<Ride>(id);
    if (ride->stage == Ride::Stage::Riding) {
      ridden.push_back(ride->mount);
    }
  }
  for (auto [entity_id, transform] : context.view<Engine::Core::TransformComponent>()) {
    transform.building_elevation = 0.0F;
    // A loose saddle horse already stands on its actual support, and a vessel floats.
    if (context.has<Engine::Core::SaddleHorseComponent>(entity_id) ||
        context.has<Engine::Core::VesselComponent>(entity_id)) {
      continue;
    }
    if (std::ranges::find(ridden, entity_id) != ridden.end()) {
      auto const& at = transform.position;
      transform.building_elevation =
          std::max(0.0F, at.y - LedGround::surface_height(at.x, at.z));
      continue;
    }
    std::size_t const slot = Engine::Core::Handle::index_of(entity_id);
    if (slot >= m_footings.size()) {
      m_footings.resize(slot + 1U);
    }
    Footing& footing = m_footings[slot];
    if (footing.id == entity_id &&
        std::bit_cast<std::uint32_t>(footing.x) ==
            std::bit_cast<std::uint32_t>(transform.position.x) &&
        std::bit_cast<std::uint32_t>(footing.z) ==
            std::bit_cast<std::uint32_t>(transform.position.z)) {
      transform.position.y = footing.y;
    } else {
      footing.id = entity_id;
      footing.x = transform.position.x;
      footing.z = transform.position.z;
      align_transform_to_terrain(transform, terrain_service);
      footing.y = transform.position.y;
      footing.building_revision = 0U;
      footing.building_elevation = 0.0F;
    }
    bool const commander = context.has<Engine::Core::CommanderComponent>(entity_id);
    auto const* scrambler =
        context.try_get<Engine::Core::ScramblerComponent>(entity_id);
    if (scrambler != nullptr && !commander) {
      transform.building_elevation = scrambler->height;
      transform.position.y += scrambler->height;
      continue;
    }
    auto const* walker = context.try_get<Engine::Core::WallWalkerComponent>(entity_id);
    auto const* rider = context.try_get<Engine::Core::RaftRiderComponent>(entity_id);
    if (walker) {
      transform.position.y += walker->elevation;
    }
    if (rider) {
      transform.position.y = std::max(transform.position.y, rider->deck_y);
    }
    if (walker || rider || commander) {
      continue;
    }
    auto const* unit = context.try_get<Engine::Core::UnitComponent>(entity_id);
    if (unit && Game::Units::is_troop_spawn(unit->spawn_type) &&
        !Game::Units::is_flying(unit->spawn_type)) {
      // The base terrain can stay cached while a floor appears or disappears.
      if (footing.building_revision != building_revision) {
        footing.building_elevation =
            LedGround::building_elevation(footing.x, footing.z);
        footing.building_revision = building_revision;
      }
      transform.building_elevation = footing.building_elevation;
      transform.position.y += footing.building_elevation;
    }
  }
}

void TerrainAlignmentSystem::align_transform_to_terrain(
    Engine::Core::TransformComponent& transform,
    Game::Map::TerrainService& terrain_service) {
  QVector3D const aligned = terrain_service.resolve_surface_world_position(
      transform.position.x, transform.position.z, 0.0F, transform.position.y);
  transform.position.y = aligned.y();
}

auto TerrainAlignmentSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<WallWalkerComponent,
                                     RaftRiderComponent,
                                     SaddleHorseComponent,
                                     VesselComponent,
                                     CommanderRideComponent,
                                     CommanderComponent,
                                     ScramblerComponent,
                                     UnitComponent>{},
                               Writes<TransformComponent>{});
}

} // namespace Game::Systems
