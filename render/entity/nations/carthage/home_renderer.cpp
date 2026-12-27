#include "render/entity/nations/carthage/home_renderer.h"

#include <QVector3D>

#include <array>

#include "render/entity/home_activity.h"
#include "render/entity/home_renderer_common.h"

namespace Render::GL::Carthage {

namespace {

const std::array<TorchMount, 2> k_torches{{
    TorchMount{.at = QVector3D(-0.5F, 0.62F, 1.02F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F),
               .ghost = true},
    TorchMount{.at = QVector3D(0.5F, 0.62F, 1.02F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F),
               .ghost = true},
}};

} // namespace

void register_home_renderer(Render::GL::EntityRendererRegistry& registry) {

  register_home_smoke_anchor(
      true,
      HomeSmokeAnchor{.vent = QVector3D(0.48F, 1.70F, -0.46F),
                      .smoke_tint = QVector3D(0.54F, 0.52F, 0.49F),
                      .plume_radius = 0.60F,
                      .doorstep = QVector3D(0.0F, 0.16F, 1.22F),
                      .outward = QVector3D(0.0F, 0.0F, 1.0F),

                      .cloth_top = QVector3D(-0.35F, 1.72F, 0.34F),
                      .cloth_span = 0.74F,
                      .cloth_indigo = true,
                      .cloth_at_door = false,
                      .lamp = QVector3D(0.0F, 0.165F, 1.20F),

                      .window = QVector3D(1.045F, 0.58F, 0.32F),
                      .shutter_width = 0.07F,
                      .shutter_height = 0.44F,

                      .line_a = QVector3D(0.0F, 1.64F, 0.30F),
                      .line_b = QVector3D(0.82F, 1.64F, 0.62F),
                      .line_pole = true,
                      .max_laundry = 3});
  register_home_renderer_variant(
      registry,
      HomeRendererConfig{.nation_slug = "carthage",
                         .selection = BuildingSelectionStyle{2.1F, 2.1F},
                         .torches = k_torches});
}

} // namespace Render::GL::Carthage
