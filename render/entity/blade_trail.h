#pragma once

#include <array>
#include <optional>

#include "render/frame/blade_slice.h"

namespace Engine::Core {
class Entity;
}

namespace Render::GL {

// Oldest slice first; each begins where the one before it ends.
using BladeTrail = std::array<BladeSlice, 18>;

// The light behind the weapon a commander is swinging: the path his blow is
// traced along, over the last moments of its own clock. Nothing is kept from
// frame to frame, so the light can neither leave the blade nor outlive the
// stroke, and it waits where a blow is held at its contact.
[[nodiscard]] auto
blade_trail_of(const Engine::Core::Entity& fighter) -> std::optional<BladeTrail>;

} // namespace Render::GL
