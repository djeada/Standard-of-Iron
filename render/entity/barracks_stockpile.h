#pragma once

#include <span>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/registry.h"

namespace Render::GL {

// The yard beside a barracks and what lies in it: as much of every load as its owner
// has brought in, brighter for a moment when a carrier sets some down.
void draw_barracks_stockpile(const DrawContext& ctx,
                             ISubmitter& out,
                             const BuildingArchetypeSet& yard,
                             std::span<const QVector3D> palette);

} // namespace Render::GL
