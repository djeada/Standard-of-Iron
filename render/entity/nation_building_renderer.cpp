#include "render/entity/nation_building_renderer.h"

#include "render/entity/elephant_stables_renderer.h"
#include "render/entity/mercenary_camp_renderer.h"
#include "render/entity/roman_nation_buildings_renderer.h"

namespace Render::GL {

// Each nation-unique building has its own authored mesh and ambient life.
void register_nation_building_renderers(EntityRendererRegistry& registry) {
  register_elephant_stables_renderers(registry);
  register_mercenary_camp_renderers(registry);
  register_roman_nation_building_renderers(registry);
}

} // namespace Render::GL
