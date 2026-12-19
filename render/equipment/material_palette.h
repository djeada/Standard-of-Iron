#pragma once

#include "render/equipment/sepulcher/palette.h"
#include "render/frame/nation_materials.h"

namespace Render::GL::Nation {

inline constexpr MaterialPalette k_sepulcher_materials{
    .cloth = Sepulcher::k_grave_cloth,
    .accent = Sepulcher::k_bone,
    .leather = Sepulcher::k_grave_leather,
    .dark_leather = Sepulcher::k_grave_leather_dark,
    .metal = Sepulcher::k_grave_iron,
    .timber = Sepulcher::k_grave_wood};

template <typename Style>
constexpr void apply_materials(Style& style, const MaterialPalette& materials) {
  style.cloth_color = materials.cloth;
  style.leather_color = materials.leather;
  style.leather_dark_color = materials.dark_leather;
  style.metal_color = materials.metal;
}

} // namespace Render::GL::Nation
