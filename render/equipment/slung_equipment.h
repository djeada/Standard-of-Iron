#pragma once

#include <string_view>

#include "render/creature/archetype_registry.h"

namespace Render::GL {

// The same body with everything in its hands slung across its back: what a
// climber looks like. Registers a new archetype, so callers keep the result.
[[nodiscard]] auto sling_hand_equipment(std::string_view debug_name,
                                        Render::Creature::ArchetypeId armed)
    -> Render::Creature::ArchetypeId;

} // namespace Render::GL
