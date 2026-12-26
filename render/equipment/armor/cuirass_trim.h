#pragma once

#include "render/geom/garment_shell.h"

namespace Render::GL {

inline auto cuirass_shoulder_yoke() -> Mesh* {
  // Shallow ribs fan out from the collar and fade into the bound edge.
  static const auto yoke = make_garment_shell(
      {
          {-0.534F, 0.55F, 0.54F},
          {-0.463F, 0.935F, 0.975F, 0.0F, 0.018F},
          {-0.29F, 1.165F, 1.195F, 0.0F, 0.026F},
          {-0.21F, 1.15F, 1.18F},
          {-0.195F, 1.105F, 1.13F},
      },
      32,
      3,
      false,
      8,
      GarmentDetail::Yoke);
  return yoke.get();
}

inline auto cuirass_waist_binding() -> Mesh* {
  static const auto belt = make_garment_shell(
      {
          {0.335F, 0.957F, 0.93F},
          {0.35F, 1.035F, 1.00F},
          {0.425F, 1.01F, 0.98F},
          {0.44F, 0.95F, 0.925F},
      },
      32,
      2,
      false,
      0,
      GarmentDetail::Belt);
  return belt.get();
}

} // namespace Render::GL
