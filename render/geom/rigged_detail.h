#pragma once

#include <QMatrix4x4>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "render/geom/detail_levels.h"
#include "render/geom/rigged_mesh.h"

namespace Render::GL {

// Makes the coarser versions of somebody who moves, or of what they wear, and says
// where in `indices` each of them lies (see DetailLevels). `poses` are a few that
// differ as much as possible: `bone_count` matrices for the first, then those for the
// next. In none of them may a version be further off than it says.
[[nodiscard]] auto add_coarser_versions(std::vector<RiggedVertex>& vertices,
                                        std::vector<std::uint32_t>& indices,
                                        std::span<const QMatrix4x4> poses,
                                        std::size_t bone_count) -> DetailLevels;

} // namespace Render::GL
