#pragma once

#include <cstdint>
#include <vector>

#include "core/entity_id.h"
#include "core/system.h"

namespace Engine::Core {
class SystemContext;
class TransformComponent;
} // namespace Engine::Core

namespace Game::Map {
class TerrainService;
}

namespace Game::Systems {

class TerrainAlignmentSystem : public Engine::Core::System {
public:
  void run(Engine::Core::SystemContext& context) override;

  [[nodiscard]] auto access() const -> Engine::Core::SystemAccess override;

private:
  static void align_transform_to_terrain(Engine::Core::TransformComponent& transform,
                                         Game::Map::TerrainService& terrain_service);

  // The ground under a point only changes when the terrain itself is rebuilt,
  // and most of a city never moves, so the height last resolved for an entity
  // is kept and reused while it stands on the same spot of the same terrain.
  struct Footing {
    Engine::Core::EntityID id{Engine::Core::NULL_ENTITY};
    float x{0.0F};
    float z{0.0F};
    float y{0.0F};
    float building_elevation{0.0F};
    std::uint64_t building_revision{0U};
  };
  std::vector<Footing> m_footings;
  std::uint64_t m_terrain_revision{0};
};

} // namespace Game::Systems
