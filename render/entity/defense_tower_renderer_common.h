#pragma once

#include <QVector3D>

#include <span>
#include <string_view>

#include "render/entity/building_render_common.h"
#include "render/entity/building_state.h"
#include "render/entity/building_torches.h"
#include "render/entity/registry.h"
#include "render/frame/render_archetype.h"

namespace Render::GL {

using DefenseTowerArchetypeResolver = const RenderArchetype& (*)(BuildingState);
using DefenseTowerBannerDrawer = void (*)(const DrawContext&,
                                          ISubmitter&,
                                          const QVector3D&,
                                          BuildingState);

struct DefenseTowerRendererConfig {
  std::string_view nation_slug;
  DefenseTowerArchetypeResolver archetype;
  DefenseTowerBannerDrawer draw_banner;
  BuildingSelectionStyle selection;
  std::span<const TorchMount> torches{};
  float lookout_deck_top = 0.0F;
  float lookout_deck_top_damaged = 0.0F;
  float lookout_walk_half = 0.42F;
};

void register_defense_tower_renderer_variant(EntityRendererRegistry& registry,
                                             const DefenseTowerRendererConfig& config);

} // namespace Render::GL
