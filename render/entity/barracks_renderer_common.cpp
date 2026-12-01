#include "render/entity/barracks_renderer_common.h"

#include <array>

#include "game/core/component_core.h"
#include "render/entity/barracks_activity_submit.h"
#include "render/frame/draw_resources.h"
#include "render/frame/entity_appearance.h"
#include "render/geom/primitives.h"

namespace Render::GL {

void register_barracks_renderer_variant(EntityRendererRegistry& registry,
                                        const BarracksRendererConfig& config) {
  register_building_renderer(
      registry,
      config.nation_slug,
      "barracks",
      [config](const DrawContext& ctx,
               const EntityPresentation& presentation,
               ISubmitter& out) {
        if ((ctx.resources == nullptr) || (ctx.entity == nullptr)) {
          return;
        }

        auto* t = ctx.entity->get_component<Engine::Core::TransformComponent>();
        auto* r = ctx.entity->get_component<Engine::Core::RenderableComponent>();
        if ((t == nullptr) || (r == nullptr)) {
          return;
        }

        Mesh* unit = ctx.resources->unit();
        if (unit == nullptr) {
          unit = get_unit_cube();
        }
        Texture* white = ctx.resources->white();
        const QVector3D team = Render::entity_color(*ctx.entity);

        BarracksFlagRenderer::ClothBannerResources cloth;
        if (ctx.resources != nullptr) {
          cloth.cloth_mesh = ctx.resources->banner_mesh();
          cloth.banner_shader = ctx.resources->banner_shader();
        }

        const std::array<QVector3D, 1> palette{team};
        submit_building_instance(
            out,
            ctx,
            config.archetype(presented_building_state(presentation, ctx), unit, white),
            palette);
        config.draw_ornaments(ctx, out, unit, white, team, &cloth);
        submit_building_torches(ctx, out, config.torches);
        submit_cookfire_smoke(ctx, out, config.smoke_vents);
        if (config.grounds != nullptr) {
          submit_barracks_activity(ctx,
                                   out,
                                   config.nation_slug == "carthage",
                                   *config.grounds,
                                   presentation.barracks);
        }
        submit_ambient_people(ctx,
                              out,
                              config.nation_slug == "carthage",
                              config.people,
                              config.walk_surfaces,
                              "barracks");
        draw_building_selection_overlay(out, ctx, config.selection);
      },
      config.grounds != nullptr ? PresentationSystems{barracks_activity_presentation()}
                                : PresentationSystems{});
}

} // namespace Render::GL
