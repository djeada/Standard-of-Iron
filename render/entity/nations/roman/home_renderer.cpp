#include "render/entity/nations/roman/home_renderer.h"

#include <QVector3D>

#include <array>

#include "render/entity/home_activity.h"
#include "render/entity/home_renderer_common.h"
#include "render/entity/town_palette.h"

namespace Render::GL::Roman {

namespace {

// Across from the bowl of fire beside the steps.
const std::array<TorchMount, 1> k_torches{{
    TorchMount{.at = QVector3D(0.44F, 0.62F, 0.975F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F)},
}};

} // namespace

void register_home_renderer(Render::GL::EntityRendererRegistry& registry) {

  register_home_smoke_anchor(
      false,
      HomeSmokeAnchor{.vent = QVector3D(0.0F, 1.74F, -0.73F),
                      .smoke_tint = QVector3D(0.56F, 0.54F, 0.51F),
                      .plume_radius = 0.68F,
                      .doorstep = QVector3D(0.0F, 0.107F, 1.23F),
                      .outward = QVector3D(0.0F, 0.0F, 1.0F),

                      .cloth_top = QVector3D(0.0F, 0.70F, 0.92F),
                      .cloth_span = 0.30F,
                      .cloth_indigo = false,
                      .cloth_at_door = true,
                      .lamp = QVector3D(0.0F, 0.112F, 1.18F),

                      // The leaves close what is square of a round-headed window.
                      .window = QVector3D(0.985F, 0.515F, 0.32F),
                      .shutter_width = 0.13F,
                      .shutter_height = 0.31F,

                      .line_a = QVector3D(-0.30F, 0.99F, -1.00F),
                      .line_b = QVector3D(0.30F, 0.99F, -1.00F),
                      .line_pole = false,
                      .max_laundry = 2});
  register_home_renderer_variant(
      registry,
      HomeRendererConfig{.nation_slug = "roman",
                         .palette = &roman_town_palette,
                         .selection = BuildingSelectionStyle{2.25F, 2.25F},
                         .torches = k_torches});
}

} // namespace Render::GL::Roman
