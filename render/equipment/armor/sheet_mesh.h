#pragma once

#include <memory>

#include "render/geom/sheet_mesh.h"

namespace Render::GL {

// Lay a strip across the front rings of an uncapped garment shell, from waist to
// shoulder.
[[nodiscard]] auto make_garment_sash(const Mesh& shell,
                                     unsigned radial,
                                     float waist_y,
                                     float hip_angle,
                                     float shoulder_angle,
                                     float half_angle) -> std::unique_ptr<Mesh>;

} // namespace Render::GL
