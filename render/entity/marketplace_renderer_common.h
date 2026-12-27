#pragma once

#include <QVector3D>

#include <array>
#include <span>
#include <string_view>

#include "render/entity/ambient_people.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_state.h"
#include "render/entity/market_goods.h"
#include "render/entity/registry.h"
#include "render/entity/town_palette.h"
#include "render/frame/render_archetype.h"

namespace Render::GL {

using MarketplaceArchetypeResolver = const RenderArchetype& (*)(BuildingState);

struct MarketplaceRendererConfig {
  std::string_view nation_slug;
  MarketplaceArchetypeResolver archetype;

  TownPaletteResolver palette{nullptr};
  BuildingSelectionStyle selection;
  std::span<const AmbientPerson> people{};
  std::span<const WalkSurface> walk_surfaces{};
};

void register_marketplace_renderer_variant(EntityRendererRegistry& registry,
                                           const MarketplaceRendererConfig& config);

} // namespace Render::GL
