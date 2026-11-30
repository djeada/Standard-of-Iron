#pragma once

#include "render/entity/registry.h"

namespace Render::GL {

// The elephant stables: the authored hall and paddock, its stable hands, and
// the elephants kept there (one dozing in a stall, one at the trough, one walked
// round the paddock by its mahout).
void register_elephant_stables_renderers(EntityRendererRegistry& registry);

} // namespace Render::GL
