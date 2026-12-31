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

// The streak behind the weapon a commander is swinging: where it was in the last
// moments of his blow. Nothing is kept from frame to frame, so it can neither leave the
// blade nor outlive the stroke. It dies while something holds the weapon, for it goes
// nowhere then, and a stroke that was turned aside leaves none on its way back.
[[nodiscard]] auto
blade_trail_of(const Engine::Core::Entity& fighter) -> std::optional<BladeTrail>;

} // namespace Render::GL
