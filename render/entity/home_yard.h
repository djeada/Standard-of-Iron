#pragma once

#include <QVector3D>

#include "game/visuals/town_layout.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/town_dress.h"

namespace Render::GL {

using Game::Visuals::Town::home_visual_variant;
using Game::Visuals::Town::k_home_visual_variant_count;

// Herbs in a stone kerb, two rows of them along its longer side.
struct HerbBed {
  QVector3D foot;
  float half_x{0.095F};
  float half_z{0.46F};
  float kerb{0.09F};
  // How high the herbs grow over the earth.
  float growth{0.14F};
  int seed{1};
};
void add_herb_bed(BuildingArchetypeDesc& desc,
                  const Dress::Style& style,
                  const HerbBed& bed);

// What people keep outside their house: herbs under its right-hand wall, and the water
// of the day beside the steps. `footing` is half the breadth of what the house stands
// on.
void add_home_yard(BuildingArchetypeDesc& desc,
                   const Dress::Style& style,
                   float footing,
                   int seed);

} // namespace Render::GL
