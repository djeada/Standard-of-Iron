#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <ranges>
#include <string_view>

#include "game/units/building_body.h"
#include "render/entity/city_landmark_authoring.h"
#include "render/entity/colosseum_petals.h"
#include "render/entity/nation_motifs.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/frame/banner_shader_scope.h"
#include "render/frame/draw_context.h"
#include "render/frame/draw_resources.h"
#include "render/frame/submitter.h"

namespace Render::GL {

inline void submit_colosseum_banners(const DrawContext& ctx,
                                     ISubmitter& out,
                                     std::string_view style) {
  auto const bay = std::ranges::find(k_colosseum_bays, style, &ColosseumBay::style);
  if (bay == k_colosseum_bays.end()) {
    return;
  }
  submit_colosseum_petals(ctx, out);
  if (ctx.resources == nullptr) {
    return;
  }
  auto* cloth = ctx.resources->banner_mesh();
  auto* shader = ctx.resources->banner_shader();
  if (cloth == nullptr || shader == nullptr) {
    return;
  }

  BannerShaderScope const scope(out, shader);
  auto hang = [&](const QVector3D& bar,
                  float length,
                  float width,
                  float tilt,
                  const QVector3D& dye) {
    // The banner mesh runs from the bound edge at x=-0.5 to a forked
    // tail at x=0.5. Turn the hoist across the bar with its face towards
    // the sand. The wind shader phases the folds at each world position.
    auto model = ctx.model;
    model.scale(1.0F / Game::Units::building_spawn_scale("marketplace").horizontal);
    model.translate(bar);
    model.rotate(tilt, 1.0F, 0.0F, 0.0F);
    model.rotate(-90.0F, 0.0F, 0.0F, 1.0F);
    model.rotate(-90.0F, 1.0F, 0.0F, 0.0F);
    model.scale(length, length * 0.75F, width);
    model.translate(0.5F, 0.0F, 0.0F);
    out.banner(cloth,
               model,
               dye,
               Roman::BuildingPalette::k_gold,
               ctx.resources->white(),
               1.0F,
               k_building_material_cloth);
  };

  bool const gate = bay->gate_side != 0;
  bool const turn = bay->turn > k_colosseum_bays.front().turn;
  hang(Colosseum::velarium_spar(*bay),
       gate ? 3.65F : 2.55F,
       gate ? 1.52F : 1.14F,
       6.0F,
       turn ? Motif::Carthage::k_purple : Motif::Rome::k_oxblood);
  if (gate) {
    // Fly a narrow streamer off the front of each eagle standard,
    // leaving the heavier red backing visible on either side.
    auto const bar = Colosseum::standard_bar(bay->gate_side);
    hang(bar + QVector3D(0.0F, 0.0F, -0.06F), 1.58F, 0.72F, 17.0F, Motif::Rome::k_bone);
  }
}

} // namespace Render::GL
