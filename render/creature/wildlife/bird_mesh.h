#pragma once

namespace Render::GL {
class Mesh;
}

namespace Render::Wildlife {

// A bird in three rigid pieces, in metres before the flock's scale: x is out along the
// right wing, z is forward. The wing pieces are the same above and below, so a half
// turn about z makes the left one.
inline constexpr float k_bird_forearm_span = 0.078F;

[[nodiscard]] auto bird_body_mesh() -> Render::GL::Mesh*;
[[nodiscard]] auto bird_forearm_mesh() -> Render::GL::Mesh*;
[[nodiscard]] auto bird_hand_mesh() -> Render::GL::Mesh*;

} // namespace Render::Wildlife
