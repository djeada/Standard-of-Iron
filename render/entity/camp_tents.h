#pragma once

#include <QVector2D>
#include <QVector3D>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

// What soldiers put up for a season, the same in a Roman camp and among hired men:
// leather over a ridge pole, and pointed stakes.
namespace Render::GL::Camp {

// Hides over a ridge pole, pegged down along both sides and tied back at the front.
struct RidgeTent {
  QVector3D foot;
  // Half its breadth at the pegs, half its length along the ridge.
  float half{0.42F};
  float length{0.55F};
  float ridge{0.78F};
  // Which way it opens: 1 is +z.
  float out{1.0F};
  QVector3D hide;
  QVector3D hem;
  QVector3D pole;
  int seed{0};
};
void add_ridge_tent(BuildingArchetypeDesc& desc,
                    const RidgeTent& tent,
                    BuildingStateMask states = k_building_state_mask_intact);

// One stake beside the other, sharpened, with a rail behind them.
struct Palisade {
  // Its middle line in x and z.
  QVector2D from;
  QVector2D to;
  float foot{0.0F};
  float top{1.0F};
  float radius{0.09F};
  QVector3D timber;
  QVector3D rail;
  int seed{0};
  // So many of its stakes are gone.
  float lost{0.0F};
};
void add_palisade(BuildingArchetypeDesc& desc, const Palisade& palisade);

} // namespace Render::GL::Camp
