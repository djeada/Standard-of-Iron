#pragma once

#include <QVector3D>

#include <array>

#include "game/visuals/town_layout.h"

// The elephant stables are authored in world units: the building spawns at
// scale 1, so a stall fits the same war elephant the stables recruit.
namespace Render::GL::ElephantStables {

// What the commander walks round is what stands here.
namespace Lot = Game::Visuals::Town::ElephantStablesLot;

inline constexpr float k_hall_half_x = Lot::k_hall.half_x;
inline constexpr float k_hall_rear_z = Lot::k_hall.z - Lot::k_hall.half_z;
inline constexpr float k_hall_front_z = Lot::k_hall.z + Lot::k_hall.half_z;
inline constexpr float k_deck = Lot::k_hall.top;

// The ways into the stalls, and the piers between them.
inline constexpr float k_way_half = 1.35F;
inline constexpr float k_way_top = 2.62F;
inline constexpr std::array<float, 3> k_way_x{-3.35F, 0.0F, 3.35F};
inline constexpr std::array<float, 4> k_pier_x{-5.0F, -1.675F, 1.675F, 5.0F};

// The middle line of the yard's wall, with a pillar where it turns and on either side
// of the gate.
inline constexpr float k_yard_half_x = 5.52F;
inline constexpr float k_yard_front_z = 4.93F;
inline constexpr float k_gate_pillar_x = 1.62F;

// Steps from which a mahout climbs onto his elephant.
inline constexpr float k_steps_x0 = Lot::k_steps.x - Lot::k_steps.half_x;
inline constexpr float k_steps_x1 = Lot::k_steps.x + Lot::k_steps.half_x;
inline constexpr float k_steps_deck_z0 = Lot::k_steps.z - Lot::k_steps.half_z;
inline constexpr float k_steps_deck_z1 = Lot::k_steps.z + Lot::k_steps.half_z;
inline constexpr float k_steps_foot_z = 2.55F;

inline constexpr QVector3D k_fodder_heap{4.25F, 0.0F, 4.05F};
inline constexpr QVector3D k_hay_stack{-4.55F, 0.0F, 4.0F};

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

} // namespace Render::GL::ElephantStables
