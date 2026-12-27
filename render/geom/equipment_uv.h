#pragma once

namespace Render::GL::EquipmentUv {

// Each surface has a unit-wide U interval after the garment and saddlecloth
// ranges. Keep V available for the attachment's length. See character_surfaces.glsl.
inline constexpr float k_mantle = 30.0F;
inline constexpr float k_plume = 32.0F;
inline constexpr float k_blade = 34.0F;
inline constexpr float k_shield_face = 36.0F;
inline constexpr float k_shield_back = 38.0F;

} // namespace Render::GL::EquipmentUv
