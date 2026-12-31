#include "render/entity/nations/carthage/builder_style.h"

#include <QVector3D>

#include "render/entity/builder_renderer_common.h"
#include "render/equipment/material_palette.h"

namespace {

constexpr QVector3D k_carthage_tunic{0.24F, 0.35F, 0.56F};

constexpr QVector3D k_carthage_bronze{0.70F, 0.52F, 0.32F};

constexpr QVector3D k_carthage_apron{0.42F, 0.35F, 0.25F};
} // namespace

namespace Render::GL::Carthage {

auto builder_style() -> const BuilderStyleConfig& {
  static const BuilderStyleConfig style{
      .cloth_color = k_carthage_tunic,
      .leather_color = Nation::k_carthage_materials.leather,
      .leather_dark_color = Nation::k_carthage_materials.dark_leather,
      .metal_color = k_carthage_bronze,
      .wood_color = Nation::k_carthage_materials.timber,
      .apron_color = k_carthage_apron,
      .force_beard = true,
  };
  return style;
}

} // namespace Render::GL::Carthage
