#pragma once

#include <vector>

#include "army_formation_types.h"

namespace Game::Formation::planning {

// Pushes apart places whose troops' ground (each slot's half width and depth)
// would overlap, front ranks settling first.
void separate_footprints(std::vector<FormationSlot>& slot_list, float gap);

void recentre_on_centroid(std::vector<FormationSlot>& slot_list);

void apply_reserve_rows(std::vector<FormationSlot>& slot_list,
                        int reserve_rows,
                        float spacing);

} // namespace Game::Formation::planning
