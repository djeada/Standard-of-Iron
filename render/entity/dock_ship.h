#pragma once

#include <QVector3D>

#include <cstdint>

#include "game/visuals/town_layout.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/dock_authoring.h"

namespace Render::GL {

namespace Dock {

using Game::Visuals::Town::MarketLot::k_quay;
inline constexpr float k_keel = -0.62F;
inline constexpr float k_waterline = -0.32F;

} // namespace Dock

enum class DockVessel : std::uint8_t {
  Merchantman,
  Galley,
  Boat
};

void add_dock_amphora(BuildingArchetypeDesc& desc,
                      const QVector3D& clay,
                      float x,
                      float z,
                      float base,
                      float scale);

// The vessel lies along the quay, moored off its water edge. A hull is planked
// in strakes that follow its plan and its sheer, so it reads as a boat and not
// as a row of crates; what stands on it depends on the kind and the nation.
void add_dock_vessel(BuildingArchetypeDesc& desc,
                     const DockLook& look,
                     BuildingState state,
                     DockVessel vessel);

} // namespace Render::GL
