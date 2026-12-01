#include "render/entity/defense_tower_renderer_common.h"

#include <QVector3D>
#include <QVector4D>

#include <array>
#include <cmath>

#include "game/core/component_core.h"
#include "render/entity/ambient_people.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/frame_submitter.h"

namespace Render::GL {

namespace {

constexpr float k_brazier_radius = 0.16F;
constexpr float k_brazier_intensity = 0.95F;
constexpr float k_brazier_flicker = 0.14F;
const QVector3D k_brazier_color(1.0F, 0.50F, 0.16F);

void draw_night_braziers(const DrawContext& ctx,
                         ISubmitter& out,
                         const DefenseTowerRendererConfig& config,
                         BuildingState state) {
  if (state != BuildingState::Normal) {
    return;
  }
  auto* scene_renderer = dynamic_cast<FrameSubmitter*>(out.unwrap_submitter());
  if (scene_renderer == nullptr) {
    return;
  }
  const float night = environment_night_amount(scene_renderer->environment_lighting());
  if (night <= 0.01F) {
    return;
  }
  const float time = scene_renderer->get_animation_time();
  const std::array<QVector3D, 2> corners{QVector3D(config.night_brazier_offset,
                                                   config.night_brazier_deck_y,
                                                   config.night_brazier_offset),
                                         QVector3D(-config.night_brazier_offset,
                                                   config.night_brazier_deck_y,
                                                   -config.night_brazier_offset)};
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const QVector4D world = ctx.model * QVector4D(corners[i], 1.0F);
    const float phase = static_cast<float>(i) * 2.1F + world.x() * 0.37F;
    const float flicker = 1.0F + k_brazier_flicker * std::sin(time * 5.3F + phase) *
                                     std::sin(time * 2.9F + phase * 1.7F);
    scene_renderer->fireball(world.toVector3D(),
                             k_brazier_color,
                             k_brazier_radius,
                             k_brazier_intensity * night * flicker,
                             time + phase);
  }
}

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
        draw_night_braziers(ctx, out, config, state);
        submit_building_torches(ctx, out, config.torches);
        draw_lookout(ctx, out, config, state);
        draw_building_selection_overlay(out, ctx, config.selection);
      });
}

} // namespace Render::GL
