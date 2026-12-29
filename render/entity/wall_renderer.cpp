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
  const auto add = [&](const char* type, BuildingSelectionStyle footprint) {
    const std::string name = std::string("field_") + type;
    const auto draw = [name, footprint](const DrawContext& ctx, ISubmitter& out) {
      const auto& model = building_archetype_set(name);
      submit_building_instance(out, ctx, model.for_state(resolve_building_state(ctx)));
      draw_building_selection_overlay(out, ctx, footprint);
    };
    for (const char* nation : {"roman", "carthage", "iron_sepulcher"}) {
      register_building_renderer(registry, nation, type, draw);
    }
  };
  add("barricade", {1.95F, 0.70F});
  add("burning_oil", {0.9F, 0.9F});
  add("snare_trap", {0.9F, 0.9F});
  add("spikes", {1.25F, 0.70F});
  add("incendiary_barrel", {0.6F, 0.6F});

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
