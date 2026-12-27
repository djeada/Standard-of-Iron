#include "render/entity/marketplace_renderer_common.h"

#include <cstdint>

#include "render/entity/civilian_actor.h"
#include "render/entity/settlement_birds.h"
#include "render/frame/entity_appearance.h"

namespace Render::GL {

void register_marketplace_renderer_variant(EntityRendererRegistry& registry,
                                           const MarketplaceRendererConfig& config) {
  register_building_renderer(
      registry,
      config.nation_slug,
      "marketplace",
      [config](const DrawContext& ctx,
               const EntityPresentation& presentation,
               ISubmitter& out) {
        if (ctx.entity == nullptr) {
          return;
        }
        const BuildingState state = presented_building_state(presentation, ctx);
        const auto seed = static_cast<std::uint32_t>(ctx.entity->get_id());
        submit_building_instance(
            out,
            ctx,
            config.archetype(state),
            config.palette(Render::entity_color(*ctx.entity), seed, state));
        submit_ambient_people(ctx,
                              out,
                              config.nation_slug == "carthage",
                              config.people,
                              config.walk_surfaces,
                              "marketplace");
        if (state == BuildingState::Normal && config.nation_slug == "carthage") {
          submit_settlement_birds(ctx, out, BirdHabitat::Market, seed);
        }
        draw_building_selection_overlay(out, ctx, config.selection);
      });
}

} // namespace Render::GL
