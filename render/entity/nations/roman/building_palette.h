#pragma once

#include <QVector3D>

#include "render/equipment/material_palette.h"

namespace Render::GL::Roman::BuildingPalette {

inline constexpr QVector3D k_limestone{0.84F, 0.755F, 0.586F};
inline constexpr QVector3D k_limestone_shade{0.67F, 0.556F, 0.393F};
inline constexpr QVector3D k_limestone_dark{0.372F, 0.277F, 0.212F};
inline constexpr QVector3D k_plaster{0.934F, 0.806F, 0.555F};
inline constexpr QVector3D k_plaster_shade{0.754F, 0.558F, 0.343F};
inline constexpr QVector3D k_marble{0.984F, 0.922F, 0.793F};
inline constexpr QVector3D k_marble_shade{0.784F, 0.679F, 0.53F};
inline constexpr QVector3D k_cedar = Nation::k_roman_materials.timber;
inline constexpr QVector3D k_cedar_light{0.62F, 0.43F, 0.27F};
inline constexpr QVector3D k_cedar_dark{0.25F, 0.16F, 0.10F};
inline constexpr QVector3D k_terracotta{0.723F, 0.222F, 0.098F};
inline constexpr QVector3D k_terracotta_dark{0.404F, 0.104F, 0.057F};
inline constexpr QVector3D k_terracotta_light{0.889F, 0.367F, 0.144F};
inline constexpr QVector3D k_blue_accent{0.50F, 0.046F, 0.088F};
inline constexpr QVector3D k_blue_light = Nation::k_roman_materials.cloth;
inline constexpr QVector3D k_gold = Nation::k_roman_materials.accent;
inline constexpr QVector3D k_bronze{0.66F, 0.362F, 0.12F};
inline constexpr QVector3D k_earth_light{0.39F, 0.32F, 0.24F};
inline constexpr QVector3D k_earth_dark{0.27F, 0.22F, 0.17F};
inline constexpr QVector3D k_rope{0.632F, 0.447F, 0.225F};

inline constexpr QVector3D k_palisade_light{0.70F, 0.46F, 0.24F};
inline constexpr QVector3D k_palisade{0.55F, 0.32F, 0.16F};
inline constexpr QVector3D k_palisade_dark{0.30F, 0.16F, 0.08F};

} // namespace Render::GL::Roman::BuildingPalette
