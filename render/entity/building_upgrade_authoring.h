#pragma once

#include "render/entity/building_archetype_desc.h"

// What an upgraded building gains, in the dress of its nation. Houses grow by a storey,
// towers and walls by buttresses, and two standards go up before every other building.
namespace Render::GL::Upgrade {

// How high the new storey stands, and how far its flue reaches above it.
inline constexpr float k_storey = 1.38F;
inline constexpr float k_roman_flue = 0.52F;
inline constexpr float k_punic_flue = 0.43F;

// The foot of the storey sinks into the roof below it and closes it at every height.
[[nodiscard]] auto build_upper_storey(bool punic) -> BuildingArchetypeDesc;
[[nodiscard]] auto build_upper_roof(bool punic) -> BuildingArchetypeDesc;
[[nodiscard]] auto build_tower_buttresses(bool punic) -> BuildingArchetypeDesc;
[[nodiscard]] auto build_gate_buttresses(bool punic,
                                         bool stone) -> BuildingArchetypeDesc;
[[nodiscard]] auto build_wall_buttress(bool punic, bool stone) -> BuildingArchetypeDesc;
// In world units, so that it is as tall before a farm as before a house.
[[nodiscard]] auto build_standard(bool punic) -> BuildingArchetypeDesc;

} // namespace Render::GL::Upgrade
