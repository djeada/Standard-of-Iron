#pragma once

#include <QVector3D>

#include <cstddef>
#include <cstdint>
#include <span>

#include "game/core/system.h"

namespace Engine::Core {
using EntityID = std::uint64_t;
class World;
} // namespace Engine::Core

namespace Game::Systems {

// More companies than this open another gate beside the first.
inline constexpr std::size_t k_companies_per_gate = 4;

struct PortalSite {
  // The middle of the gate, or of the row of them when one is not enough.
  QVector3D position;
  // Where the march out of it is headed.
  QVector3D towards;
};

// The one way the Iron Sepulcher's reinforcements come onto the field. Gates open at
// the site, side by side when there are many companies, and the companies march out one
// after another. Orders they already have wait until they are out.
void march_in_through_portals(Engine::Core::World& world,
                              const PortalSite& site,
                              std::span<const Engine::Core::EntityID> companies);

class DarkPortalSystem : public Engine::Core::System {
public:
  void update(Engine::Core::World* world, float delta_time) override;
};

} // namespace Game::Systems
