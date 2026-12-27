#include "render/entity/barracks_renderer_common.h"

#include <string>

#include "game/core/component_core.h"
#include "render/entity/barracks_activity_submit.h"
#include "render/entity/barracks_stockpile.h"
#include "render/entity/building_archetype_library.h"
#include "render/frame/draw_resources.h"
#include "render/frame/entity_appearance.h"
#include "render/geom/primitives.h"

namespace Render::GL {
namespace {

struct BarracksArchetypes {
  const BuildingArchetypeSet* building{nullptr};
  const BuildingArchetypeSet* grounds{nullptr};
  const BuildingArchetypeSet* stock_yard{nullptr};
};

void find_archetypes(BarracksArchetypes& found, std::string_view nation) {
  if (found.building != nullptr) {
    return;
  }
  const std::string name = std::string(nation) + "_barracks";
  found.grounds = &building_archetype_set(name + "_grounds");
  found.stock_yard = &building_archetype_set(name + "_stock_yard");
  found.building = &building_archetype_set(name);
}

void draw_flags(const DrawContext& ctx,
                ISubmitter& out,
                const BarracksRendererConfig& config,
                const QVector3D& team) {
  Mesh* unit = ctx.resources->unit();
  if (unit == nullptr) {
    unit = get_unit_cube();
  }
  Texture* white = ctx.resources->white();
  const BarracksFlagRenderer::ClothBannerResources cloth{
      .cloth_mesh = ctx.resources->banner_mesh(),
      .banner_shader = ctx.resources->banner_shader()};
  const QVector3D trim = team * 0.6F;
  BarracksFlagRenderer::draw_hanging_banner(
      ctx, out, unit, white, team, trim, config.standard, &cloth);
  BarracksFlagRenderer::draw_rally_flag_if_any(ctx,
                                               out,
                                               white,
                                               {.team = team,
                                                .team_trim = trim,
                                                .timber = config.dress->timber,
                                                .timber_light = config.dress->trim,
                                                .wood_dark = config.dress->timber_dark},
                                               &cloth);
}

} // namespace

void register_barracks_renderer_variant(EntityRendererRegistry& registry,
                                        const BarracksRendererConfig& config) {
  register_building_renderer(
      registry,
      config.nation_slug,
      "barracks",
      [config,
       archetypes = BarracksArchetypes{}](const DrawContext& ctx,
                                          const EntityPresentation& presentation,
                                          ISubmitter& out) mutable {
        if (ctx.resources == nullptr || ctx.entity == nullptr ||
            !ctx.entity->has_component<Engine::Core::TransformComponent>() ||
            !ctx.entity->has_component<Engine::Core::RenderableComponent>()) {
          return;
        }
        find_archetypes(archetypes, config.nation_slug);
        const bool punic = config.dress->punic();
        const BuildingState state = presented_building_state(presentation, ctx);
        const QVector3D team = Render::entity_color(*ctx.entity);
        // Every barracks of a nation is painted alike, so that one knows it at a
        // glance.
        const TownPalette palette = config.palette(team, 0U, state);

        submit_building_instance(
            out, ctx, archetypes.building->for_state(state), palette);
        submit_building_instance(
            out, ctx, archetypes.grounds->for_state(state), palette);
        draw_barracks_stockpile(ctx, out, *archetypes.stock_yard, palette);
        draw_flags(ctx, out, config, team);
        submit_building_torches(ctx, out, config.torches);
        submit_cookfire_smoke(ctx, out, config.smoke_vents);
        submit_barracks_activity(
            ctx, out, punic, config.grounds, presentation.barracks);
        submit_ambient_people(
            ctx, out, punic, config.people, config.walk_surfaces, "barracks");
        draw_building_selection_overlay(out, ctx, config.selection);
      },
      PresentationSystems{barracks_activity_presentation()});
}

} // namespace Render::GL
