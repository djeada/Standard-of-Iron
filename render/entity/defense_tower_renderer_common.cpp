#include "render/entity/defense_tower_renderer_common.h"

#include <QVector3D>

#include <array>

#include "game/core/component_core.h"
#include "render/entity/ambient_people.h"
#include "render/frame/entity_appearance.h"

namespace Render::GL {

namespace {

void draw_lookout(const DrawContext& ctx,
                  ISubmitter& out,
                  const DefenseTowerRendererConfig& config,
                  BuildingState state) {
  const float top = state == BuildingState::Normal ? config.lookout_deck_top
                                                   : config.lookout_deck_top_damaged;
  if (top <= 0.0F) {
    return;
  }
  const float half = config.lookout_walk_half;
  const std::array<QVector3D, 4> route{QVector3D(-half, top, -half),
                                       QVector3D(half, top, -half),
                                       QVector3D(half, top, half),
                                       QVector3D(-half, top, half)};
  const std::array<WalkSurface, 1> deck{{WalkSurface{.min_x = -half - 0.2F,
                                                     .max_x = half + 0.2F,
                                                     .min_z = -half - 0.2F,
                                                     .max_z = half + 0.2F,
                                                     .top = top}}};
  const std::array<AmbientPerson, 1> lookout{
      {AmbientPerson{.role = AmbientRole::Stroll,
                     .route = route,
                     .facing = QVector3D(0.0F, top + 0.4F, 4.0F),
                     .linger = AmbientRole::Stand}}};
  submit_ambient_people(
      ctx, out, config.nation_slug == "carthage", lookout, deck, "defense_tower");
}

} // namespace

void register_defense_tower_renderer_variant(EntityRendererRegistry& registry,
                                             const DefenseTowerRendererConfig& config) {
  register_building_renderer(
      registry,
      config.nation_slug,
      "defense_tower",
      [config](const DrawContext& ctx,
               const EntityPresentation& presentation,
               ISubmitter& out) {
        if (ctx.entity == nullptr) {
          return;
        }

        auto* r = ctx.entity->get_component<Engine::Core::RenderableComponent>();
        if (r == nullptr) {
          return;
        }

        const QVector3D team = Render::entity_color(*ctx.entity);
        const BuildingState state = presented_building_state(presentation, ctx);
        submit_building_instance(out, ctx, config.archetype(state));
        config.draw_banner(ctx, out, team, state);
        submit_building_torches(ctx, out, config.torches);
        draw_lookout(ctx, out, config, state);
        draw_building_selection_overlay(out, ctx, config.selection);
      });
}

} // namespace Render::GL
