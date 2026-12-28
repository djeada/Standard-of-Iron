#include "terrain_alignment_system.h"

#include <QVector3D>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>

#include "core/ambient_session.h"
#include "core/commander_ride.h"
#include "core/component_core.h"
#include "core/component_gameplay.h"
#include "core/entity.h"
#include "core/system_context.h"
#include "core/world.h"
#include "map/terrain_service.h"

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

  for (auto [entity_id, transform] : context.view<Engine::Core::TransformComponent>()) {
    // A saddle horse already stands on its actual support, including floors
    // above terrain. The riding motor and the loose horse system own its Y.
    if (context.has<Engine::Core::SaddleHorseComponent>(entity_id)) {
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
    }
    if (const auto* walker =
            context.try_get<Engine::Core::WallWalkerComponent>(entity_id)) {
      transform.position.y += walker->elevation;
    }
    if (const auto* rider =
            context.try_get<Engine::Core::RaftRiderComponent>(entity_id)) {
      transform.position.y = std::max(transform.position.y, rider->deck_y);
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
  return SystemAccess::declare(
      Reads<WallWalkerComponent, RaftRiderComponent, SaddleHorseComponent>{},
      Writes<TransformComponent>{});
}

} // namespace Game::Systems
