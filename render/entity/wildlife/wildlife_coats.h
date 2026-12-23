#pragma once

#include <QVector3D>

#include <cstdint>

#include "render/creature/pipeline/unit_visual_spec.h"
#include "render/creature/wildlife/wildlife_variant.h"

namespace Render::GL::Wildlife {

// The colours of one individual: `base` is what its map or troop asks for, and `seed`
// decides everything that makes it different from the rest of its group.
[[nodiscard]] auto wildlife_coat(Render::Creature::Pipeline::CreatureKind kind,
                                 const QVector3D& base,
                                 std::uint32_t seed) -> Render::GL::WildlifeVariant;

} // namespace Render::GL::Wildlife
