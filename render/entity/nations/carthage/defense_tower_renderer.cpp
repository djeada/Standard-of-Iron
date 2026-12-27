#include "render/entity/nations/carthage/defense_tower_renderer.h"

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "game/core/component.h"
#include "render/entity/barracks_flag_renderer.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_render_common.h"
#include "render/entity/defense_tower_renderer_common.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/nations/carthage/defense_tower_authoring.h"
#include "render/entity/registry.h"
#include "render/frame/submitter.h"
#include "render/geom/primitives.h"
#include "render/math/math_utils.h"

namespace Render::GL::Carthage {

using namespace defense_tower_detail;

namespace {

auto tower_archetype(BuildingState state) -> const RenderArchetype& {
  static const BuildingArchetypeSet& k_set =
      building_archetype_set("carthage_defense_tower");
  return k_set.for_state(state);
}

auto tower_banner_style(BuildingState state)
    -> BarracksFlagRenderer::HangingBannerStyle {
  if (state == BuildingState::Damaged) {
    return {.pole_base = QVector3D(0.0F, 2.50F, 0.0F),
            .pole_height = 0.88F,
            .pole_radius = 0.042F,
            .banner_width = 0.56F,
            .banner_height = 0.34F,
            .banner_z_offset = 0.0F,
            .capture_lowering_ratio = 0.45F};
  }

  return {.pole_base = QVector3D(0.0F, 2.94F, 0.0F),
          .pole_height = 1.16F,
          .pole_radius = 0.045F,
          .banner_width = 0.72F,
          .banner_height = 0.40F,
          .banner_z_offset = 0.0F,
          .capture_lowering_ratio = 0.50F};
}

void draw_tower_banner(const DrawContext& p,
                       ISubmitter& out,
                       const TowerPalette& palette,
                       BuildingState state) {
  if (state == BuildingState::Destroyed || p.resources == nullptr) {
    return;
  }

  Mesh* unit = p.resources->unit();
  if (unit == nullptr) {
    unit = get_unit_cube();
  }
  Texture* white = p.resources->white();

  auto style = tower_banner_style(state);
  style.wood = palette.wood_dark;
  style.metal = palette.bronze;

  BarracksFlagRenderer::ClothBannerResources cloth;
  if (p.resources != nullptr) {
    cloth.cloth_mesh = p.resources->banner_mesh();
    cloth.banner_shader = p.resources->banner_shader();
  }

  BarracksFlagRenderer::draw_hanging_banner(
      p, out, unit, white, palette.team, palette.team_trim, style, &cloth);
}

void draw_tower_banner_for_team(const DrawContext& p,
                                ISubmitter& out,
                                const QVector3D& team,
                                BuildingState state) {
  draw_tower_banner(p, out, make_palette(team), state);
}

const std::array<TorchMount, 2> k_torches{{
    TorchMount{.at = QVector3D(-0.62F, 1.10F, 0.85F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F),
               .soul = true},
    TorchMount{.at = QVector3D(0.62F, 1.10F, 0.85F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F),
               .soul = true},
}};

} // namespace

void register_defense_tower_renderer(Render::GL::EntityRendererRegistry& registry) {
  register_defense_tower_renderer_variant(
      registry,
      DefenseTowerRendererConfig{.nation_slug = "carthage",
                                 .archetype = &tower_archetype,
                                 .draw_banner = &draw_tower_banner_for_team,
                                 .selection = BuildingSelectionStyle{1.6F, 1.6F},
                                 .torches = k_torches,
                                 .lookout_deck_top = 2.57F,
                                 .lookout_deck_top_damaged = 2.25F,
                                 .lookout_walk_half = 0.40F});
}

} // namespace Render::GL::Carthage
