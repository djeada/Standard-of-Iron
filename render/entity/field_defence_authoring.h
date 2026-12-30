#pragma once

#include "render/entity/building_archetype_desc.h"

// What a crew sets up in the open to hold a lane. Every people builds them alike, and
// the same model serves the finished work and the preview of its site. A man is not
// quite one unit tall beside them.
namespace Render::GL::FieldDefence {

[[nodiscard]] auto build_barricade_desc() -> BuildingArchetypeDesc;
[[nodiscard]] auto build_spikes_desc() -> BuildingArchetypeDesc;
[[nodiscard]] auto build_snare_desc() -> BuildingArchetypeDesc;
[[nodiscard]] auto build_oil_desc() -> BuildingArchetypeDesc;
[[nodiscard]] auto build_barrel_desc() -> BuildingArchetypeDesc;

} // namespace Render::GL::FieldDefence
