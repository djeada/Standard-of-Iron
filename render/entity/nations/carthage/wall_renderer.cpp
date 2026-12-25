#include "render/entity/nations/carthage/wall_renderer.h"

#include "render/entity/building_archetype_library.h"
#include "render/entity/building_render_common.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/registry.h"
#include "render/entity/wall_gate_renderer_common.h"
#include "render/entity/wall_renderer_common.h"

namespace Render::GL::Carthage {
namespace {

const WallPalette k_wall_palette{.wood_light = BuildingPalette::k_palisade_light,
                                 .wood_mid = BuildingPalette::k_palisade,
                                 .wood_dark = BuildingPalette::k_palisade_dark,
                                 .rope = BuildingPalette::k_rope,
                                 .masonry_accent = BuildingPalette::k_sandstone_shade,
                                 .earth_light = BuildingPalette::k_earth_light,
                                 .earth_dark = BuildingPalette::k_earth_dark,
                                 .rubble = BuildingPalette::k_sandstone_dark,
                                 .alternate_starts_light = false};
const WallGeometry k_wall_geometry{
    .irregular_stakes = true,
    .stake_height = Game::Systems::WallWalk::k_deck_height + 0.44F,
    .tip_height = 0.38F,
    .post_extra_height = 0.22F,
    .lower_rail_y = Game::Systems::WallWalk::k_deck_height * 0.35F,
    .upper_rail_y = Game::Systems::WallWalk::k_deck_height * 0.76F};
auto wall_archetypes() -> const WallArchetypeSet& {
  static const WallArchetypeSet archetypes =
      wall_archetype_set("carthage_wall_variant");
  return archetypes;
}

auto ladder_archetype() -> const BuildingArchetypeSet& {
  static const BuildingArchetypeSet& archetype =
      building_archetype_set("carthage_wall_variant_ladder");
  return archetype;
}

auto gate_archetype() -> const BuildingArchetypeSet& {
  static const BuildingArchetypeSet& archetype =
      wall_gate_archetype("carthage_wall_variant");
  return archetype;
}

auto gate_leaf_archetype() -> const BuildingArchetypeSet& {
  static const BuildingArchetypeSet& archetype =
      wall_gate_leaf_archetype("carthage_wall_variant");
  return archetype;
}

} // namespace

auto wall_palette() -> const WallPalette& {
  return k_wall_palette;
}

auto wall_geometry() -> const WallGeometry& {
  return k_wall_geometry;
}

void register_wall_renderer(Render::GL::EntityRendererRegistry& registry) {
  for (const auto& [name, variant] : wall_renderer_variants()) {
    register_building_renderer(
        registry, "carthage", name, [variant](const DrawContext& p, ISubmitter& out) {
          submit_wall_segment_variant(out, p, wall_archetypes(), variant);
        });
  }

  register_building_renderer(
      registry, "carthage", "wall_ladder", [](const DrawContext& p, ISubmitter& out) {
        submit_wall_ladder(out, p, ladder_archetype());
      });

  register_building_renderer(
      registry, "carthage", "wall_gate", [](const DrawContext& p, ISubmitter& out) {
        submit_wall_gate(out, p, gate_archetype(), gate_leaf_archetype());
      });
}

} // namespace Render::GL::Carthage
