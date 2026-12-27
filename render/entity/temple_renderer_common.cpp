#include "render/entity/temple_renderer_common.h"

#include <QVector3D>

#include <array>

#include "render/frame/entity_appearance.h"

namespace Render::GL {

void register_temple_renderer_variant(EntityRendererRegistry& registry,
                                      const TempleRendererConfig& config) {
  register_building_renderer(
      registry,
      config.nation_slug,
      "temple",
      [config](const DrawContext& ctx,
               const EntityPresentation& presentation,
               ISubmitter& out) {
        const BuildingState state = presented_building_state(presentation, ctx);
        const std::array<QVector3D, 1> palette{
            ctx.entity ? Render::entity_color(*ctx.entity) : QVector3D(1, 1, 1)};
        submit_building_instance(out, ctx, config.archetype(state), palette);
        submit_building_torches(ctx, out, config.torches);
        submit_temple_incense(ctx, out, config.incense);
        submit_ambient_people(ctx,
                              out,
                              config.nation_slug == "carthage",
                              config.people,
                              config.walk_surfaces,
                              "temple");
        draw_building_selection_overlay(out, ctx, config.selection);
      });
}

} // namespace Render::GL
