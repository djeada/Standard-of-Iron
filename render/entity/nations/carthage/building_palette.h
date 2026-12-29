#pragma once

#include <QVector3D>

#include "render/equipment/material_palette.h"

namespace Render::GL::Carthage::BuildingPalette {

inline constexpr QVector3D k_sandstone{0.902F, 0.713F, 0.45F};
inline constexpr QVector3D k_sandstone_light = Nation::k_punic_ivory;
inline constexpr QVector3D k_sandstone_dark{0.209F, 0.165F, 0.154F};
inline constexpr QVector3D k_sandstone_shade{0.673F, 0.471F, 0.266F};
inline constexpr QVector3D k_plaster{0.975F, 0.916F, 0.785F};
inline constexpr QVector3D k_plaster_shade{0.809F, 0.699F, 0.533F};
// Beaten clay and crushed tile, trodden hard on every flat roof.
inline constexpr QVector3D k_terrace{0.76F, 0.52F, 0.29F};
inline constexpr QVector3D k_brick{0.648F, 0.346F, 0.192F};
inline constexpr QVector3D k_brick_dark{0.363F, 0.171F, 0.112F};
inline constexpr QVector3D k_tile_red{0.669F, 0.259F, 0.118F};
inline constexpr QVector3D k_tile_dark{0.38F, 0.128F, 0.081F};
inline constexpr QVector3D k_wood = Nation::k_carthage_materials.timber;
inline constexpr QVector3D k_wood_dark{0.225F, 0.17F, 0.13F};
inline constexpr QVector3D k_wood_light{0.59F, 0.46F, 0.32F};

inline constexpr QVector3D k_palisade_light{0.67F, 0.40F, 0.23F};
inline constexpr QVector3D k_palisade{0.49F, 0.26F, 0.14F};
inline constexpr QVector3D k_palisade_dark{0.26F, 0.125F, 0.07F};
inline constexpr QVector3D k_bronze{0.739F, 0.427F, 0.114F};
inline constexpr QVector3D k_teal{0.036F, 0.405F, 0.394F};
inline constexpr QVector3D k_teal_dark{0.024F, 0.235F, 0.246F};
inline constexpr QVector3D k_indigo = Nation::k_carthage_materials.cloth;
inline constexpr QVector3D k_oxblood{0.569F, 0.077F, 0.29F};
inline constexpr QVector3D k_saffron = Nation::k_carthage_materials.accent;
inline constexpr QVector3D k_earth_light{0.38F, 0.30F, 0.21F};
inline constexpr QVector3D k_earth_dark{0.25F, 0.19F, 0.14F};
inline constexpr QVector3D k_rope{0.606F, 0.405F, 0.194F};

} // namespace Render::GL::Carthage::BuildingPalette
