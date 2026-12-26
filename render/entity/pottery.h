#pragma once

#include "render/entity/building_archetype_desc.h"

namespace Render::GL {

enum class VesselForm {
  Italic,
  Punic,
  WaterJar,
  StoreJar,
  Planter,
};

// Both endpoints are in the author's coordinates, including for fallen cargo.
// Radius is the belly radius. The lugs project a little past it.
void add_pottery(BuildingArchetypeDesc& desc,
                 VesselForm form,
                 const QVector3D& foot,
                 const QVector3D& lip,
                 float radius,
                 const QVector3D& clay,
                 const QVector3D& slip,
                 BuildingStateMask states);

} // namespace Render::GL
