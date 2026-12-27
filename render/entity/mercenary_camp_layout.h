#pragma once

#include <QVector3D>

#include "game/visuals/town_layout.h"

// The mercenary camp is authored in world units (spawned at scale 1): a ring of
// mismatched tents round a paymaster's pavilion, a fire, a horse line, a brawl.
namespace Render::GL::MercenaryCamp {

inline constexpr float k_half_x = 4.2F;
inline constexpr float k_back_z = -3.8F;
inline constexpr float k_front_z = 3.8F;
// The stakes run along the back and so far down either flank.
inline constexpr float k_flank_z = -1.25F;

inline constexpr QVector3D k_pavilion{0.0F, 0.0F, -2.45F};
inline constexpr float k_pavilion_half_x = 1.55F;
inline constexpr float k_pavilion_half_z = 1.05F;
inline constexpr float k_pavilion_eave = 1.55F;
inline constexpr float k_pavilion_ridge = 2.55F;

inline constexpr QVector3D k_gallic_tent{-3.05F, 0.0F, -2.55F};
inline constexpr QVector3D k_numidian_tent{3.05F, 0.0F, -2.6F};
inline constexpr QVector3D k_iberian_tent{3.25F, 0.0F, 0.55F};

inline constexpr QVector3D k_fire{0.0F, 0.0F, 0.35F};
inline constexpr float k_fire_ring = 0.42F;

inline constexpr float k_picket_x = -3.95F;
inline constexpr float k_picket_z0 = -0.95F;
inline constexpr float k_picket_z1 = 2.05F;
inline constexpr QVector3D k_horse_a{-3.2F, 0.0F, -0.25F};
inline constexpr QVector3D k_horse_b{-3.2F, 0.0F, 1.30F};
inline constexpr float k_horse_yaw = -90.0F;

inline constexpr QVector3D k_brawl_ring{-1.55F, 0.0F, 2.65F};
inline constexpr float k_brawl_radius = 0.95F;

inline constexpr QVector3D k_sling_mark{1.15F, 0.0F, 2.95F};
inline constexpr QVector3D k_sling_target{3.75F, 0.0F, 3.05F};

inline constexpr QVector3D k_selection_scale{4.6F, 0.0F, 4.2F};

// What the commander walks round is what is pitched here.
namespace Lot = Game::Visuals::Town::MercenaryCampLot;
static_assert(Lot::k_pavilion.z == -2.45F &&
              Lot::k_pavilion.half_x == k_pavilion_half_x &&
              Lot::k_pavilion.half_z == k_pavilion_half_z &&
              Lot::k_pavilion.top == k_pavilion_eave &&
              Game::Visuals::Town::same_measure(Lot::k_pavilion.top +
                                                    Lot::k_pavilion.rise,
                                                k_pavilion_ridge));
static_assert(Lot::k_gallic_tent.x == -3.05F && Lot::k_gallic_tent.z == -2.55F);
static_assert(Lot::k_numidian_tent.x == 3.05F && Lot::k_numidian_tent.z == -2.6F);
static_assert(Lot::k_iberian_tent.x == 3.25F && Lot::k_iberian_tent.z == 0.55F);

} // namespace Render::GL::MercenaryCamp
