#pragma once

#include <QVector3D>

#include "render/equipment/sepulcher/palette.h"

namespace Render::GL::Nation {

struct MaterialPalette {
  QVector3D cloth;
  QVector3D accent;
  QVector3D leather;
  QVector3D dark_leather;
  QVector3D metal;
  QVector3D timber;
};

inline constexpr QVector3D k_punic_ivory{0.995F, 0.915F, 0.706F};

inline constexpr MaterialPalette k_roman_materials{
    .cloth = {0.715F, 0.048F, 0.126F},
    .accent = {0.935F, 0.631F, 0.229F},
    .leather = {0.36F, 0.21F, 0.12F},
    .dark_leather = {0.24F, 0.15F, 0.09F},
    .metal = {0.728F, 0.607F, 0.457F},
    .timber = {0.46F, 0.32F, 0.20F}};
inline constexpr MaterialPalette k_carthage_materials{
    .cloth = {0.365F, 0.054F, 0.458F},
    .accent = {0.97F, 0.677F, 0.193F},
    .leather = {0.39F, 0.25F, 0.14F},
    .dark_leather = {0.27F, 0.17F, 0.10F},
    .metal = {0.829F, 0.608F, 0.290F},
    .timber = {0.41F, 0.33F, 0.25F}};
inline constexpr MaterialPalette k_gallic_materials{
    .cloth = {0.66F, 0.47F, 0.25F},
    .accent = {0.18F, 0.38F, 0.36F},
    .leather = {0.38F, 0.25F, 0.13F},
    .dark_leather = {0.24F, 0.16F, 0.10F},
    .metal = {0.60F, 0.61F, 0.60F},
    .timber = {0.42F, 0.31F, 0.20F}};
inline constexpr MaterialPalette k_iberian_materials{
    .cloth = {0.93F, 0.91F, 0.86F},
    .accent = {0.59F, 0.22F, 0.14F},
    .leather = {0.34F, 0.22F, 0.12F},
    .dark_leather = {0.22F, 0.14F, 0.09F},
    .metal = {0.66F, 0.66F, 0.66F},
    .timber = {0.40F, 0.26F, 0.15F}};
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
