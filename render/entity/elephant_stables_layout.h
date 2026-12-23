#pragma once

#include <QVector3D>

#include <array>

#include "game/visuals/town_layout.h"

// The elephant stables are authored in world units: the building spawns at
// scale 1, so a stall fits the same war elephant the stables recruit.
namespace Render::GL::ElephantStables {

inline constexpr float k_half_x = 5.65F;
inline constexpr float k_back_z = -5.0F;
inline constexpr float k_front_z = 5.0F;

inline constexpr float k_hall_half_x = 5.30F;
inline constexpr float k_hall_front_z = -1.7F;
inline constexpr float k_plinth_top = 0.34F;
inline constexpr float k_bay_half_width = 1.35F;
inline constexpr float k_bay_top = 2.62F;
inline constexpr float k_wall_top = 3.05F;
inline constexpr float k_cornice_top = 3.32F;
inline constexpr std::array<float, 3> k_bay_x{-3.35F, 0.0F, 3.35F};
inline constexpr std::array<float, 4> k_pier_x{-5.0F, -1.675F, 1.675F, 5.0F};
inline constexpr float k_pier_half_width = 0.325F;

inline constexpr float k_gate_half_width = 1.30F;
inline constexpr float k_gate_pillar_x = 1.62F;
inline constexpr float k_gate_pillar_top = 2.30F;

inline constexpr float k_trough_x = 5.0F;
inline constexpr float k_trough_z0 = -0.9F;
inline constexpr float k_trough_z1 = 2.0F;
inline constexpr float k_trough_top = 0.56F;

inline constexpr float k_ramp_x0 = -5.40F;
inline constexpr float k_ramp_x1 = -4.20F;
inline constexpr float k_ramp_deck_z0 = -1.45F;
inline constexpr float k_ramp_deck_z1 = -0.05F;
inline constexpr float k_ramp_deck_top = 1.62F;
inline constexpr float k_ramp_foot_z = 2.55F;

inline constexpr QVector3D k_fodder_heap{4.25F, 0.0F, 4.15F};
inline constexpr QVector3D k_hay_stack{-4.6F, 0.0F, 4.3F};

// Ambient elephants: one dozes in the west stall, one drinks at the trough,
// one is walked round the paddock by its mahout.
inline constexpr QVector3D k_stall_elephant{-3.35F, 0.0F, -3.3F};
inline constexpr float k_stall_elephant_yaw = 0.0F;
inline constexpr QVector3D k_trough_elephant{3.55F, 0.0F, 0.30F};
inline constexpr float k_trough_elephant_yaw = 90.0F;
inline constexpr QVector3D k_walk_centre{-1.5F, 0.0F, 2.65F};
inline constexpr float k_walk_radius_x = 1.75F;
inline constexpr float k_walk_radius_z = 1.55F;

inline constexpr QVector3D k_selection_scale{6.0F, 0.0F, 5.5F};

// What the commander walks round is what stands here.
namespace Lot = Game::Visuals::Town::ElephantStablesLot;
static_assert(Lot::k_hall.half_x == k_hall_half_x && Lot::k_hall.top == k_cornice_top &&
              Game::Visuals::Town::same_measure(Lot::k_hall.z + Lot::k_hall.half_z,
                                                k_hall_front_z) &&
              Game::Visuals::Town::same_measure(Lot::k_hall.z - Lot::k_hall.half_z,
                                                k_back_z));
static_assert(Lot::k_ramp.top == k_ramp_deck_top && Lot::k_trough.top == k_trough_top &&
              Lot::k_trough.x == k_trough_x && Lot::k_gate.half_x == k_gate_half_width);

} // namespace Render::GL::ElephantStables
