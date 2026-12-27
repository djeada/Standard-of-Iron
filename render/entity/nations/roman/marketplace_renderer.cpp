#include "render/entity/nations/roman/marketplace_renderer.h"

#include <QVector3D>

#include <array>

#include "game/core/component.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_state.h"
#include "render/entity/marketplace_renderer_common.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/nations/roman/marketplace_authoring.h"
#include "render/entity/registry.h"
#include "render/frame/draw_resources.h"
#include "render/frame/render_archetype.h"
#include "render/frame/submitter.h"

namespace Render::GL::Roman {

namespace {

auto marketplace_archetype(BuildingState state) -> const RenderArchetype& {
  static const BuildingArchetypeSet& k_set =
      building_archetype_set("roman_marketplace");
  return k_set.for_state(state);
}

const std::array<QVector3D, 5> k_buyer_a{QVector3D(-1.80F, 0.0F, -0.20F),
                                         QVector3D(-1.34F, 0.0F, -0.18F),
                                         QVector3D(-1.28F, 0.16F, -0.18F),
                                         QVector3D(-0.78F, 0.16F, -0.40F),
                                         QVector3D(-0.40F, 0.16F, -0.44F)};
const std::array<QVector3D, 5> k_buyer_b{QVector3D(-1.80F, 0.0F, 0.22F),
                                         QVector3D(-1.34F, 0.0F, 0.20F),
                                         QVector3D(-1.28F, 0.16F, 0.22F),
                                         QVector3D(0.06F, 0.16F, 0.34F),
                                         QVector3D(0.42F, 0.16F, 0.10F)};
const std::array<QVector3D, 4> k_stroll_route{QVector3D(-0.90F, 0.16F, 0.36F),
                                              QVector3D(0.05F, 0.16F, 0.32F),
                                              QVector3D(0.08F, 0.16F, -0.32F),
                                              QVector3D(-0.90F, 0.16F, -0.34F)};
const std::array<QVector3D, 5> k_porter_route{QVector3D(-1.80F, 0.0F, 0.40F),
                                              QVector3D(-1.34F, 0.0F, 0.40F),
                                              QVector3D(-1.28F, 0.16F, 0.40F),
                                              QVector3D(0.05F, 0.16F, 0.40F),
                                              QVector3D(0.46F, 0.16F, 0.62F)};
const std::array<QVector3D, 1> k_seller_a{QVector3D(-0.40F, 0.16F, 1.03F)};
const std::array<QVector3D, 1> k_seller_b{QVector3D(-0.40F, 0.16F, -1.03F)};
const std::array<QVector3D, 1> k_shopkeeper{QVector3D(0.86F, 0.16F, 0.02F)};
const std::array<QVector3D, 1> k_fountain_rest{QVector3D(-0.30F, 0.16F, 0.30F)};
const std::array<WalkSurface, 1> k_walk_surfaces{{
    WalkSurface{
        .min_x = -1.24F, .max_x = 1.24F, .min_z = -1.24F, .max_z = 1.24F, .top = 0.16F},
}};
const std::array<AmbientPerson, 8> k_people{{
    AmbientPerson{.role = AmbientRole::Stroll,
                  .route = k_buyer_a,
                  .facing = QVector3D(-0.40F, 0.4F, -0.80F),
                  .linger = AmbientRole::Haggle},
    AmbientPerson{.role = AmbientRole::Stroll,
                  .route = k_buyer_b,
                  .facing = QVector3D(0.67F, 0.4F, 0.0F),
                  .linger = AmbientRole::Haggle},
    AmbientPerson{.role = AmbientRole::Haggle,
                  .route = k_seller_a,
                  .facing = QVector3D(-0.40F, 0.3F, 0.40F)},
    AmbientPerson{.role = AmbientRole::Weave,
                  .route = k_seller_b,
                  .facing = QVector3D(-0.40F, 0.3F, -0.40F)},
    AmbientPerson{.role = AmbientRole::Haggle,
                  .route = k_shopkeeper,
                  .facing = QVector3D(0.30F, 0.4F, 0.0F),
                  .serves = true},
    AmbientPerson{.role = AmbientRole::Stroll,
                  .route = k_stroll_route,
                  .facing = QVector3D(-0.30F, 0.3F, 0.0F),
                  .linger = AmbientRole::Weave},
    AmbientPerson{.role = AmbientRole::Porter,
                  .route = k_porter_route,
                  .facing = QVector3D(0.67F, 0.35F, 0.79F)},
    AmbientPerson{.role = AmbientRole::Kneel,
                  .route = k_fountain_rest,
                  .facing = QVector3D(-0.30F, 0.3F, 0.0F)},
}};

} // namespace

void register_marketplace_renderer(EntityRendererRegistry& registry) {
  register_marketplace_renderer_variant(
      registry,
      MarketplaceRendererConfig{.nation_slug = "roman",
                                .archetype = &marketplace_archetype,
                                .palette = &roman_town_palette,
                                .selection = BuildingSelectionStyle{1.8F, 1.8F},
                                .people = k_people,
                                .walk_surfaces = k_walk_surfaces});
}

} // namespace Render::GL::Roman
