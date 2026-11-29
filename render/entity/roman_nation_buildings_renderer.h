#pragma once

#include "render/entity/registry.h"

namespace Render::GL {

// Rome's castra (sentries, a patrol on the gate walk, legionaries at the fire, a
// centurion at the standards) and fabrica (smiths at their anvils, bellows,
// grindstone, a charcoal porter, chimney smoke).
void register_roman_nation_building_renderers(EntityRendererRegistry& registry);

} // namespace Render::GL
