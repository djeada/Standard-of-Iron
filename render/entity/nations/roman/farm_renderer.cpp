#include "render/entity/nations/roman/farm_renderer.h"

#include <QVector3D>

#include <array>
#include <cmath>
#include <string>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_ornaments.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_state.h"
#include "render/entity/farm_renderer_common.h"
#include "render/entity/nations/roman/building_architecture.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/registry.h"
#include "render/frame/render_archetype.h"

namespace Render::GL::Roman {

namespace {

auto farm_archetype(BuildingState state, int stage) -> const RenderArchetype& {
  return farm_stage_archetype("roman", state, stage);
}

const std::array<TorchMount, 3> k_torches{{
    TorchMount{.at = QVector3D(0.985F, 0.09F, 0.18F),
               .outward = QVector3D(1.0F, 0.0F, 0.0F)},
    TorchMount{.at = QVector3D(0.985F, 0.09F, 0.44F),
               .outward = QVector3D(1.0F, 0.0F, 0.0F)},
    TorchMount{.at = QVector3D(0.39F, 0.25F, 0.49F),
               .outward = QVector3D(0.0F, 0.0F, -1.0F)},
}};

} // namespace

void register_farm_renderer(EntityRendererRegistry& registry) {
  register_farm_renderer_variant(registry,
                                 FarmRendererConfig{.nation_slug = "roman",
                                                    .archetype = &farm_archetype,
                                                    .palette = &roman_town_palette,
                                                    .torches = k_torches});
}

} // namespace Render::GL::Roman
