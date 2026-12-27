#include "render/entity/nations/roman/home_renderer.h"

#include <QVector3D>

#include <array>

#include "render/entity/home_activity.h"
#include "render/entity/home_renderer_common.h"

namespace Render::GL::Roman {

namespace {

const std::array<TorchMount, 2> k_torches{{
    TorchMount{.at = QVector3D(-0.38F, 0.6F, 0.975F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F)},
    TorchMount{.at = QVector3D(0.38F, 0.6F, 0.975F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F)},
}};

} // namespace

void register_home_renderer(Render::GL::EntityRendererRegistry& registry) {

  register_home_smoke_anchor(
      false,
      HomeSmokeAnchor{.vent = QVector3D(0.0F, 1.66F, -0.73F),
                      .smoke_tint = QVector3D(0.56F, 0.54F, 0.51F),
                      .plume_radius = 0.68F,
                      .doorstep = QVector3D(0.0F, 0.16F, 1.24F),
                      .outward = QVector3D(0.0F, 0.0F, 1.0F),

                      .cloth_top = QVector3D(0.0F, 0.74F, 0.99F),
                      .cloth_span = 0.30F,
                      .cloth_indigo = false,
                      .cloth_at_door = true,
                      .lamp = QVector3D(0.0F, 0.165F, 1.22F),

                      .window = QVector3D(0.95F, 0.58F, 0.30F),
                      .shutter_width = 0.16F,
                      .shutter_height = 0.40F,

                      .line_a = QVector3D(-0.72F, 0.99F, 0.95F),
                      .line_b = QVector3D(-0.38F, 0.99F, 0.95F),
                      .line_pole = false,
                      .max_laundry = 2});
  register_home_renderer_variant(
      registry,
      HomeRendererConfig{.nation_slug = "roman",
                         .selection = BuildingSelectionStyle{2.25F, 2.25F},
                         .torches = k_torches});
}

} // namespace Render::GL::Roman
