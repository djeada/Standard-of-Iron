#include "render/entity/nations/carthage/home_renderer.h"

#include <QVector3D>

#include <array>

#include "render/entity/home_activity.h"
#include "render/entity/home_renderer_common.h"
#include "render/entity/town_palette.h"

namespace Render::GL::Carthage {

namespace {

// Across from the bowl of fire beside the steps.
const std::array<TorchMount, 1> k_torches{{
    TorchMount{.at = QVector3D(0.45F, 0.66F, 1.035F),
               .outward = QVector3D(0.0F, 0.0F, 1.0F),
               .soul = true},
}};

} // namespace

void register_home_renderer(Render::GL::EntityRendererRegistry& registry) {

  register_home_smoke_anchor(
      true,
      HomeSmokeAnchor{.vent = QVector3D(0.48F, 1.70F, -0.46F),
                      .smoke_tint = QVector3D(0.54F, 0.52F, 0.49F),
                      .plume_radius = 0.60F,
                      .doorstep = QVector3D(0.0F, 0.133F, 1.19F),
                      .outward = QVector3D(0.0F, 0.0F, 1.0F),

                      .lamp = QVector3D(0.0F, 0.138F, 1.15F),

                      .window = QVector3D(1.045F, 0.58F, 0.32F),
                      .shutter_width = 0.075F,
                      .shutter_height = 0.44F,

                      .line_a = QVector3D(0.0F, 1.64F, 0.30F),
                      .line_b = QVector3D(0.82F, 1.64F, 0.62F),
                      .line_pole = true,
                      .max_laundry = 3});
  register_home_renderer_variant(
      registry,
      HomeRendererConfig{.nation_slug = "carthage",
                         .palette = &carthage_town_palette,
                         .selection = BuildingSelectionStyle{2.1F, 2.1F},
                         .torches = k_torches});
}

} // namespace Render::GL::Carthage
