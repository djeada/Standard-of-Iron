#include "render/entity/cursed_gold_vein_flag_renderer.h"

#include <QVector3D>

#include <string>

#include "game/core/component_core.h"
#include "game/core/gold_vein_query.h"
#include "game/core/ownership_constants.h"
#include "render/entity/barracks_flag_renderer.h"
#include "render/entity/building_render_common.h"
#include "render/entity/registry.h"
#include "render/frame/draw_commands.h"
#include "render/frame/draw_resources.h"
#include "render/frame/entity_appearance.h"
#include "render/frame/submitter.h"
#include "render/geom/primitives.h"

namespace Render::GL {
namespace {

struct VeinFlagPalette {
  QVector3D pit_timber{0.23F, 0.17F, 0.11F};
  QVector3D pit_timber_light{0.38F, 0.29F, 0.18F};
  QVector3D tarnished_gold{0.72F, 0.56F, 0.22F};
  QVector3D unclaimed_cloth{0.62F, 0.58F, 0.50F};
};

void draw_claim_flag(const DrawContext& p,
                     ISubmitter& out,
                     Mesh* unit,
                     Texture* white,
                     const QVector3D& team,
                     const BarracksFlagRenderer::ClothBannerResources* cloth) {
  const VeinFlagPalette palette;
  const QVector3D team_trim = team * 0.5F + palette.tarnished_gold * 0.5F;

  BarracksFlagRenderer::draw_hanging_banner(
      p,
      out,
      unit,
      white,
      team,
      team_trim,
      {.pole_base = QVector3D(1.53F, 0.0F, -1.28F),
       .pole_height = 3.0F,
       .pole_radius = 0.045F,
       .banner_width = 0.9F,
       .banner_height = 0.6F,
       .wood = palette.pit_timber,
       .metal = palette.tarnished_gold},
      cloth);
}

// The curse takes its toll on its owner's men alone, so only he is shown its reach.
void draw_curse_reach(const DrawContext& ctx, ISubmitter& out, const QVector3D& ink) {
  GroundMarkerCmd reach;
  reach.center = ctx.model.column(3).toVector3D() + QVector3D(0.0F, 0.06F, 0.0F);
  reach.outer_radius = Game::Systems::k_cursed_gold_vein_curse_radius;
  reach.thickness = 0.10F;
  reach.color = ink;
  reach.alpha = 0.55F;
  reach.pattern = Game::Accessibility::TeamPattern::Dashed;
  out.ground_marker(reach);
}

} // namespace

void register_cursed_gold_vein_flag_renderer(EntityRendererRegistry& registry) {
  registry.register_renderer(
      std::string(k_cursed_gold_vein_flag_renderer_key),
      [](const DrawContext& ctx, ISubmitter& out) {
        if (ctx.resources == nullptr || ctx.entity == nullptr) {
          return;
        }
        auto* renderable =
            ctx.entity->get_component<Engine::Core::RenderableComponent>();
        if (renderable == nullptr) {
          return;
        }

        Mesh* unit = ctx.resources->unit();
        if (unit == nullptr) {
          unit = get_unit_cube();
        }
        Texture* white = ctx.resources->white();

        const VeinFlagPalette palette;
        auto* unit_component = ctx.entity->get_component<Engine::Core::UnitComponent>();
        const bool neutral = unit_component == nullptr ||
                             Game::Core::is_neutral_owner(unit_component->owner_id);
        const QVector3D team =
            neutral ? palette.unclaimed_cloth : Render::entity_color(*ctx.entity);

        BarracksFlagRenderer::ClothBannerResources cloth;
        if (ctx.resources != nullptr) {
          cloth.cloth_mesh = ctx.resources->banner_mesh();
          cloth.banner_shader = ctx.resources->banner_shader();
        }

        draw_claim_flag(ctx, out, unit, white, team, &cloth);
        if (!neutral && ctx.order_markers_visible) {
          draw_curse_reach(ctx, out, palette.tarnished_gold);
        }
      });
}

} // namespace Render::GL
