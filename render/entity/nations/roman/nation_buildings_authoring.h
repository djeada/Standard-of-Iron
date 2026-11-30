#pragma once

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

namespace Render::GL::Roman {

// The castra: a marching camp in miniature. Ditch, turf rampart and stake
// palisade, a timber gate with two towers, leather tents in lines, the
// praetorium and its standards, a cook fire. World units; see
// roman_nation_buildings_layout.h.
auto build_castra_desc(BuildingState state) -> BuildingArchetypeDesc;

// The fabrica: the legion's armoury. A tiled workshop hall with two forges and
// their chimneys, anvils and a quench trough in the open yard, racks of scuta
// and pila, a grindstone, charcoal and iron bars.
auto build_fabrica_desc(BuildingState state) -> BuildingArchetypeDesc;

} // namespace Render::GL::Roman
