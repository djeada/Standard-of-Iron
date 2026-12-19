#include "render/entity/home_renderer_common.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "game/core/component_core.h"
#include "game/visuals/town_layout.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_decay.h"
#include "render/entity/home_activity_submit.h"
#include "render/entity/home_props.h"
#include "render/frame/entity_appearance.h"

namespace Render::GL {

auto home_placement_seed(float world_x,
                         float world_z,
                         std::uint32_t fallback) -> std::uint32_t {
  return Game::Visuals::Town::home_placement_seed(world_x, world_z, fallback);
}

auto home_tint_pick(std::uint32_t seed, std::size_t count) -> std::size_t {
  if (count == 0U) {
    return 0U;
  }
  std::uint32_t mixed = seed * 0x2C1B3C6DU;
  mixed ^= mixed >> 12U;
  mixed *= 0x297A2D39U;
  mixed ^= mixed >> 15U;
  return static_cast<std::size_t>(mixed % static_cast<std::uint32_t>(count));
}

auto home_tint_jitter(std::uint32_t seed) -> float {
  std::uint32_t mixed = (seed ^ 0x5BD1E995U) * 0x1B873593U;
  mixed ^= mixed >> 14U;
  return (static_cast<float>(mixed & 0xFFFFU) / 65535.0F) - 0.5F;
}

void register_home_renderer_variant(EntityRendererRegistry& registry,
                                    const HomeRendererConfig& config) {

  static const bool props_registered = [] {
    register_home_prop_archetypes();
    return true;
  }();
  (void)props_registered;
  register_building_renderer(
      registry,
      config.nation_slug,
      "home",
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
        const std::uint32_t seed =
            home_placement_seed(ctx.model(0, 3),
                                ctx.model(2, 3),
                                static_cast<std::uint32_t>(ctx.entity->get_id()));
        const BuildingState state = presented_building_state(presentation, ctx);
        const auto palette_slots = config.palette_slots(team, seed, state);
        submit_building_instance(out,
                                 ctx,
                                 config.archetype(state, home_visual_variant(seed)),
                                 palette_slots);
        submit_home_activity(
            ctx, out, config.nation_slug == "carthage", presentation.home);
        submit_building_torches(ctx, out, config.torches);
        draw_building_selection_overlay(out, ctx, config.selection);
      },
      PresentationSystems{
          home_activity_presentation(config.nation_slug == "carthage")});
}

} // namespace Render::GL
