#pragma once

#include <QVector3D>

#include "render/entity/building_archetype_desc.h"

namespace Render::GL {

// Where on a wall something hangs: `foot` is the floor the walker stands on, `face`
// the z of the wall and `out` the way it looks, 1 or -1.
struct WallSpot {
  float x{0.0F};
  float foot{0.0F};
  float face{0.0F};
  float out{1.0F};
};

struct StreetFeatureLook {
  QVector3D stone;
  QVector3D stone_shade;
  QVector3D timber_dark;
  QVector3D clay;
  QVector3D clay_dark;
};

// An album: a whitened board where the magistrates' edicts are painted up.
void add_notice_board(BuildingArchetypeDesc& desc,
                      const WallSpot& spot,
                      const StreetFeatureLook& look,
                      int seed);

// A little shrine in the wall with a lamp standing in it.
void add_lamp_niche(BuildingArchetypeDesc& desc,
                    const WallSpot& spot,
                    const StreetFeatureLook& look);

} // namespace Render::GL
