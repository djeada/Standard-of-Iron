#pragma once

#include <QVector3D>

#include <string>

#include "game/visuals/vessels.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/dock_authoring.h"

namespace Render::GL {

void add_dock_amphora(BuildingArchetypeDesc& desc,
                      const QVector3D& clay,
                      float x,
                      float z,
                      float base,
                      float scale);

[[nodiscard]] auto vessel_archetype_name(const DockLook& look,
                                         Game::Visuals::Vessels::Kind kind,
                                         bool moored) -> std::string;

// A vessel with its bow along x on water at 0. A hull is planked in strakes that follow
// its plan and its sheer, so it reads as a boat and not as a row of crates; what stands
// on it depends on the kind and the nation. A moored one has its lines ashore.
[[nodiscard]] auto build_vessel_desc(const DockLook& look,
                                     Game::Visuals::Vessels::Kind kind,
                                     bool moored) -> BuildingArchetypeDesc;

// One oar of a boat.
[[nodiscard]] auto build_oar_desc(const DockLook& look) -> BuildingArchetypeDesc;

} // namespace Render::GL
