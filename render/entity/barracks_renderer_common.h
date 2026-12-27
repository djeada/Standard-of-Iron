#pragma once

#include <QVector3D>

#include <span>
#include <string_view>

#include "render/entity/ambient_people.h"
#include "render/entity/barracks_activity.h"
#include "render/entity/barracks_flag_renderer.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_torches.h"
#include "render/entity/registry.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_palette.h"

namespace Render::GL {

// Its meshes are `<nation>_barracks`, with `_grounds` and `_stock_yard` beside it.
struct BarracksRendererConfig {
  std::string_view nation_slug;
  const Dress::Style* dress{nullptr};
  TownPaletteResolver palette{nullptr};
  BuildingSelectionStyle selection;
  BarracksFlagRenderer::HangingBannerStyle standard{};
  std::span<const TorchMount> torches{};
  std::span<const AmbientPerson> people{};
  std::span<const WalkSurface> walk_surfaces{};
  std::span<const QVector3D> smoke_vents{};
  BarracksGrounds grounds{};
};

void register_barracks_renderer_variant(EntityRendererRegistry& registry,
                                        const BarracksRendererConfig& config);

} // namespace Render::GL
