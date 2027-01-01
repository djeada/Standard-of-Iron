#include "render/entity/nations/roman/builder_style.h"

#include <QVector3D>

#include "render/entity/builder_renderer_common.h"
#include "render/equipment/material_palette.h"

namespace {

constexpr QVector3D k_roman_tunic{0.53F, 0.29F, 0.18F};

constexpr QVector3D k_roman_bronze{0.72F, 0.55F, 0.35F};

constexpr QVector3D k_roman_apron{0.45F, 0.38F, 0.28F};
} // namespace

namespace Render::GL::Roman {

auto builder_style() -> const BuilderStyleConfig& {
  static const BuilderStyleConfig style{
      .cloth_color = k_roman_tunic,
      .leather_color = Nation::k_roman_materials.leather,
      .leather_dark_color = Nation::k_roman_materials.dark_leather,
      .metal_color = k_roman_bronze,
      .wood_color = Nation::k_roman_materials.timber,
      .apron_color = k_roman_apron,
  };
  return style;
}

} // namespace Render::GL::Roman
