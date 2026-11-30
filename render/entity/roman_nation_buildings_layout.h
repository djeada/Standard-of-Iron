#pragma once

#include <QVector3D>

#include <array>

// Rome's castra and fabrica are authored in world units (spawned at scale 1).
namespace Render::GL::RomanCastra {

// Rampart square (centre line of the agger) and the gate in its front face.
inline constexpr float k_half = 3.35F;
inline constexpr float k_rampart_half_width = 0.36F;
inline constexpr float k_rampart_top = 0.55F;
inline constexpr float k_palisade_top = 1.45F;
inline constexpr float k_gate_half = 0.85F;
inline constexpr float k_tower_x = 1.25F;
inline constexpr float k_tower_deck = 2.05F;

inline constexpr QVector3D k_praetorium{0.0F, 0.0F, -1.75F};
inline constexpr QVector3D k_fire{-1.65F, 0.0F, 1.45F};
inline constexpr std::array<QVector3D, 8> k_tents{{
    {-2.35F, 0.0F, -1.55F},
    {2.35F, 0.0F, -1.55F},
    {-1.45F, 0.0F, 0.55F},
    {1.45F, 0.0F, 0.55F},
    {2.45F, 0.0F, 0.55F},
    {-2.45F, 0.0F, 0.55F},
    {1.55F, 0.0F, 2.05F},
    {2.50F, 0.0F, 2.05F},
}};

inline constexpr QVector3D k_selection_scale{4.3F, 0.0F, 4.3F};

} // namespace Render::GL::RomanCastra

namespace Render::GL::RomanFabrica {

inline constexpr float k_half_x = 3.4F;
inline constexpr float k_back_z = -2.9F;
inline constexpr float k_front_z = 2.9F;
inline constexpr float k_hall_front_z = -0.55F;
inline constexpr float k_hall_eave = 2.05F;
inline constexpr float k_hall_ridge = 2.95F;

inline constexpr std::array<QVector3D, 2> k_forges{{
    {-1.55F, 0.0F, -1.35F},
    {1.55F, 0.0F, -1.35F},
}};
inline constexpr std::array<QVector3D, 2> k_anvils{{
    {-1.55F, 0.0F, 0.25F},
    {1.55F, 0.0F, 0.25F},
}};
inline constexpr QVector3D k_grindstone{-2.55F, 0.0F, 1.75F};
inline constexpr QVector3D k_charcoal{2.65F, 0.0F, 2.05F};
inline constexpr QVector3D k_quench{0.0F, 0.0F, 0.55F};

inline constexpr QVector3D k_selection_scale{3.9F, 0.0F, 3.4F};

} // namespace Render::GL::RomanFabrica
