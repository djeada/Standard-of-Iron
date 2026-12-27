#include "render/entity/nations/roman/barracks_renderer.h"

#include <QVector3D>

#include <array>

#include "render/entity/barracks_renderer_common.h"
#include "render/entity/nations/roman/barracks_authoring.h"
#include "render/entity/nations/roman/building_palette.h"
#include "render/entity/registry.h"
#include "render/entity/town_dress.h"
#include "render/entity/town_palette.h"

namespace Render::GL::Roman {

using namespace barracks_detail;

namespace {

const std::array<TorchMount, 2> k_torches{{
    TorchMount{.at = QVector3D(-0.60F, 0.8F, 1.12F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F)},
    TorchMount{.at = QVector3D(1.23F, 0.8F, 1.12F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F)},
}};

const std::array<QVector3D, 1> k_smoke_vents{k_cookhouse_vent};

const std::array<QVector3D, 1> k_sentry_left{QVector3D(-0.34F, 0.16F, 1.42F)};
const std::array<QVector3D, 1> k_sentry_right{QVector3D(0.86F, 0.16F, 1.42F)};
const std::array<QVector3D, 5> k_porter_route{QVector3D(-2.45F, 0.0F, 1.85F),
                                              QVector3D(-1.20F, 0.0F, 2.05F),
                                              QVector3D(0.26F, 0.0F, 1.95F),
                                              QVector3D(0.26F, 0.16F, 1.40F),
                                              QVector3D(0.26F, 0.16F, 0.80F)};
const std::array<QVector3D, 4> k_stroll_route{QVector3D(2.40F, 0.0F, 2.20F),
                                              QVector3D(-2.40F, 0.0F, 2.20F),
                                              QVector3D(-2.40F, 0.0F, -2.20F),
                                              QVector3D(2.40F, 0.0F, -2.20F)};
const std::array<QVector3D, 1> k_rest_spot{QVector3D(1.95F, 0.0F, 1.90F)};
const std::array<WalkSurface, 1> k_walk_surfaces{{
    WalkSurface{
        .min_x = -1.74F, .max_x = 1.74F, .min_z = -1.54F, .max_z = 1.54F, .top = 0.16F},
}};
const std::array<AmbientPerson, 5> k_people{{
    AmbientPerson{.role = AmbientRole::Stand,
                  .route = k_sentry_left,
                  .facing = QVector3D(-0.34F, 0.4F, 3.2F)},
    AmbientPerson{.role = AmbientRole::Stand,
                  .route = k_sentry_right,
                  .facing = QVector3D(0.86F, 0.4F, 3.2F)},
    AmbientPerson{.role = AmbientRole::Porter,
                  .route = k_porter_route,
                  .facing = QVector3D(0.26F, 0.4F, -0.4F)},
    AmbientPerson{.role = AmbientRole::Stroll,
                  .route = k_stroll_route,
                  .facing = QVector3D(0.0F, 0.4F, 3.0F),
                  .linger = AmbientRole::Stand},
    AmbientPerson{.role = AmbientRole::Kneel,
                  .route = k_rest_spot,
                  .facing = QVector3D(1.2F, 0.3F, 2.6F)},
}};

} // namespace

void register_barracks_renderer(Render::GL::EntityRendererRegistry& registry) {
  register_barracks_renderer_variant(
      registry,
      BarracksRendererConfig{.nation_slug = "roman",
                             .dress = &Dress::roman_style(),
                             .palette = &roman_town_palette,
                             .selection = BuildingSelectionStyle{2.6F, 2.2F},
                             .standard = {.pole_base = {-1.50F, 0.0F, 1.42F},
                                          .pole_height = 3.0F,
                                          .banner_width = 0.86F,
                                          .banner_height = 0.70F,
                                          .wood = BuildingPalette::k_cedar_dark,
                                          .metal = BuildingPalette::k_gold},
                             .torches = k_torches,
                             .people = k_people,
                             .walk_surfaces = k_walk_surfaces,
                             .smoke_vents = k_smoke_vents,
                             .grounds = k_grounds});
}

} // namespace Render::GL::Roman
