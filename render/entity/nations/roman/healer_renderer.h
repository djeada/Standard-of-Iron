#pragma once

#include <string>

#include "render/entity/registry.h"

namespace Render::GL::Roman {

void register_healer_renderer(EntityRendererRegistry& registry);
void register_philosopher_renderers(EntityRendererRegistry& registry);

} // namespace Render::GL::Roman
