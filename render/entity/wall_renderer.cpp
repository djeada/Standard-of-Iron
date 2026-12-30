#include "render/entity/wall_renderer.h"

#include <string>

#include "render/entity/building_archetype_library.h"
#include "render/entity/building_render_common.h"
#include "render/entity/masonry_wall_renderer.h"
#include "render/entity/nations/carthage/wall_renderer.h"
#include "render/entity/nations/iberians/wall_renderer.h"
#include "render/entity/nations/roman/wall_renderer.h"
#include "render/entity/registry.h"

namespace Render::GL {

void register_wall_renderer(EntityRendererRegistry& registry) {
  for (const char* type :
       {"barricade", "burning_oil", "snare_trap", "spikes", "incendiary_barrel"}) {
    const auto draw = [name = std::string("field_") + type](const DrawContext& ctx,
                                                            ISubmitter& out) {
      const auto& model = building_archetype_set(name);
      submit_building_instance(out, ctx, model.for_state(resolve_building_state(ctx)));
    };
    for (const char* nation : {"roman", "carthage", "iron_sepulcher"}) {
      register_building_renderer(registry, nation, type, draw);
    }
  }

  Roman::register_wall_renderer(registry);
  Carthage::register_wall_renderer(registry);
  Iberians::register_wall_renderer(registry);
  register_masonry_wall_renderers(registry);
  register_nation_variant_renderer(registry,
                                   "wall_segment",
                                   building_renderer_key("roman", "wall_segment"),
                                   building_renderer_key("carthage", "wall_segment"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_isolated",
      building_renderer_key("roman", "wall_segment_isolated"),
      building_renderer_key("carthage", "wall_segment_isolated"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_end",
      building_renderer_key("roman", "wall_segment_end"),
      building_renderer_key("carthage", "wall_segment_end"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_straight",
      building_renderer_key("roman", "wall_segment_straight"),
      building_renderer_key("carthage", "wall_segment_straight"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_corner",
      building_renderer_key("roman", "wall_segment_corner"),
      building_renderer_key("carthage", "wall_segment_corner"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_tee",
      building_renderer_key("roman", "wall_segment_tee"),
      building_renderer_key("carthage", "wall_segment_tee"));
  register_nation_variant_renderer(
      registry,
      "wall_segment_cross",
      building_renderer_key("roman", "wall_segment_cross"),
      building_renderer_key("carthage", "wall_segment_cross"));
  register_nation_variant_renderer(registry,
                                   "wall_gate",
                                   building_renderer_key("roman", "wall_gate"),
                                   building_renderer_key("carthage", "wall_gate"));
}

} // namespace Render::GL
