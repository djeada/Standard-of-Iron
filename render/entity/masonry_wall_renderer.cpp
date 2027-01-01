#include "render/entity/masonry_wall_renderer.h"

#include <memory>
#include <string>

#include "game/map/terrain_service.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_render_common.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/carthage/wall_renderer.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/nations/roman/wall_renderer.h"
#include "render/entity/registry.h"
#include "render/entity/wall_gate_renderer_common.h"
#include "render/entity/wall_renderer_common.h"

namespace Render::GL {
namespace {

namespace Rome = Roman::BuildingPalette;
namespace Punic = Carthage::BuildingPalette;

const WallPalette k_roman_palette{.wood_light = Rome::k_marble,
                                  .wood_mid = Rome::k_limestone,
                                  .wood_dark = Rome::k_limestone_shade,
                                  .rope = Rome::k_rope,
                                  .masonry_accent = Rome::k_marble_shade,
                                  .earth_light = Rome::k_limestone_shade,
                                  .earth_dark = Rome::k_limestone_dark,
                                  .rubble = Rome::k_limestone_dark,
                                  .alternate_starts_light = true,
                                  .crenel = Battlement::Crenel::Capped};

const WallPalette k_carthage_palette{.wood_light = Punic::k_sandstone_light,
                                     .wood_mid = Punic::k_sandstone,
                                     .wood_dark = Punic::k_sandstone_shade,
                                     .rope = Punic::k_rope,
                                     .masonry_accent = Punic::k_plaster_shade,
                                     .earth_light = Punic::k_sandstone_shade,
                                     .earth_dark = Punic::k_sandstone_dark,
                                     .rubble = Punic::k_sandstone_shade,
                                     .alternate_starts_light = false,
                                     .crenel = Battlement::Crenel::Rounded,
                                     .painted_band = true,
                                     .band = Punic::k_teal};

const WallGeometry k_geometry{.solid_masonry = true};

// In the arena a chamber closes the gate off from the street. The sand lies in the
// middle of the map, so the street is on the side away from it.
void submit_arena_chamber(ISubmitter& out,
                          const DrawContext& gate,
                          const BuildingArchetypeSet& chamber) {
  DrawContext behind = gate;
  QVector3D const at = gate.model.map(QVector3D());
  QVector3D const way = gate.model.mapVector(QVector3D(0.0F, 0.0F, 1.0F));
  if ((at.x() * way.x()) + (at.z() * way.z()) < 0.0F) {
    behind.model.rotate(180.0F, 0.0F, 1.0F, 0.0F);
  }
  submit_building_instance(
      out, behind, chamber.for_state(resolve_building_state(gate)));
}

void register_family(EntityRendererRegistry& registry, std::string_view slug) {
  const std::string prefix = std::string(slug) + "_wall_variant";
  const auto archetypes =
      std::make_shared<const WallArchetypeSet>(wall_archetype_set(prefix));
  const BuildingArchetypeSet* ladder = &building_archetype_set(prefix + "_ladder");
  const BuildingArchetypeSet* gate = &wall_gate_archetype(prefix);
  const BuildingArchetypeSet* leaf = &wall_gate_leaf_archetype(prefix);
  const BuildingArchetypeSet* chamber = &building_archetype_set(k_colosseum_carcer);

  for (const auto& [name, variant] : wall_renderer_variants()) {
    register_building_renderer(
        registry,
        slug,
        name,
        [archetypes, variant](const DrawContext& p, ISubmitter& out) {
          submit_wall_segment_variant(out, p, *archetypes, variant);
        });
  }
  register_building_renderer(
      registry, slug, "wall_ladder", [ladder](const DrawContext& p, ISubmitter& out) {
        submit_wall_ladder(out, p, *ladder);
      });
  register_building_renderer(
      registry,
      slug,
      "wall_gate",
      [gate, leaf, chamber](const DrawContext& p, ISubmitter& out) {
        submit_wall_gate(out, p, *gate, *leaf);
        if (p.world_view.terrain_or_empty().arena_games()) {
          submit_arena_chamber(out, p, *chamber);
        }
      });
}

} // namespace

auto roman_masonry_wall() -> const MasonryWallLook& {
  static const MasonryWallLook k_look{
      "roman_masonry", &k_roman_palette, &k_geometry, &Roman::wall_palette()};
  return k_look;
}

auto carthage_masonry_wall() -> const MasonryWallLook& {
  static const MasonryWallLook k_look{
      "carthage_masonry", &k_carthage_palette, &k_geometry, &Carthage::wall_palette()};
  return k_look;
}

void register_masonry_wall_renderers(EntityRendererRegistry& registry) {
  register_family(registry, roman_masonry_wall().slug);
  register_family(registry, carthage_masonry_wall().slug);
}

} // namespace Render::GL
