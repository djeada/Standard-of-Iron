#include "render/entity/nations/carthage/barracks_renderer.h"

#include <QVector3D>

#include <array>

#include "render/entity/barracks_renderer_common.h"
#include "render/entity/nations/carthage/barracks_authoring.h"
#include "render/entity/nations/carthage/building_palette.h"
#include "render/entity/registry.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_palette.h"

namespace Render::GL::Carthage {

using namespace barracks_detail;

namespace {

const std::array<TorchMount, 2> k_torches{{
    TorchMount{.at = QVector3D(-1.28F, 0.9F, 0.955F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F),
               .soul = true},
    TorchMount{.at = QVector3D(1.28F, 0.9F, 0.955F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F),
               .soul = true},
}};

const std::array<QVector3D, 1> k_smoke_vents{k_oven_vent};

const std::array<QVector3D, 1> k_sentry_left{QVector3D(-0.84F, 0.22F, 1.30F)};
const std::array<QVector3D, 1> k_sentry_right{QVector3D(0.84F, 0.22F, 1.30F)};
const std::array<QVector3D, 5> k_porter_route{QVector3D(2.50F, 0.0F, 1.80F),
                                              QVector3D(1.00F, 0.0F, 2.10F),
                                              QVector3D(0.0F, 0.0F, 2.00F),
                                              QVector3D(0.0F, 0.22F, 1.42F),
                                              QVector3D(0.0F, 0.22F, 0.92F)};
const std::array<QVector3D, 4> k_stroll_route{QVector3D(-2.45F, 0.0F, 2.25F),
                                              QVector3D(2.45F, 0.0F, 2.25F),
                                              QVector3D(2.45F, 0.0F, -2.25F),
                                              QVector3D(-2.45F, 0.0F, -2.25F)};
const std::array<QVector3D, 1> k_rest_spot{QVector3D(-2.00F, 0.0F, 1.85F)};
const std::array<WalkSurface, 1> k_walk_surfaces{{
    WalkSurface{.min_x = -1.78F,
                .max_x = 1.78F,
                .min_z = -1.48F,
                .max_z = 1.48F,
                .top = k_platform_top},
}};
const std::array<AmbientPerson, 5> k_people{{
    AmbientPerson{.role = AmbientRole::Stand,
                  .route = k_sentry_left,
                  .facing = QVector3D(-0.84F, 0.4F, 3.2F)},
    AmbientPerson{.role = AmbientRole::Stand,
                  .route = k_sentry_right,
                  .facing = QVector3D(0.84F, 0.4F, 3.2F)},
    AmbientPerson{.role = AmbientRole::Porter,
                  .route = k_porter_route,
                  .facing = QVector3D(0.0F, 0.4F, -0.4F)},
    AmbientPerson{.role = AmbientRole::Stroll,
                  .route = k_stroll_route,
                  .facing = QVector3D(0.0F, 0.4F, 3.0F),
                  .linger = AmbientRole::Stand},
    AmbientPerson{.role = AmbientRole::Kneel,
                  .route = k_rest_spot,
                  .facing = QVector3D(-1.2F, 0.3F, 2.6F)},
}};

} // namespace

void register_barracks_renderer(Render::GL::EntityRendererRegistry& registry) {
  register_barracks_renderer_variant(
      registry,
      BarracksRendererConfig{.nation_slug = "carthage",
                             .dress = &Dress::carthage_style(),
                             .palette = &carthage_town_palette,
                             .selection = BuildingSelectionStyle{2.4F, 2.0F},
                             .standard = {.pole_base = {-1.70F, 0.0F, 1.34F},
                                          .pole_height = 2.9F,
                                          .banner_width = 0.80F,
                                          .banner_height = 0.62F,
                                          .wood = BuildingPalette::k_wood_dark,
                                          .metal = BuildingPalette::k_bronze},
                             .torches = k_torches,
                             .people = k_people,
                             .walk_surfaces = k_walk_surfaces,
                             .smoke_vents = k_smoke_vents,
                             .grounds = k_grounds});
}

} // namespace Render::GL::Carthage
