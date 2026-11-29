#pragma once

#include <optional>

#include "spawn_type.h"

namespace Game::Units {

// A unit whose body is one rigid box rather than a crowd of soldiers: people
// walk round it, arrows and blows stop at it, and a close camera rises over it.
// The box is in metres, centred `center_ahead` in front of the unit's position
// along its heading, `height` tall from the ground it stands on.
struct RigidBodyShape {
  float half_width{0.0F};
  float half_length{0.0F};
  float center_ahead{0.0F};
  float height{0.0F};
};

[[nodiscard]] constexpr auto
rigid_body_shape(SpawnType type) -> std::optional<RigidBodyShape> {
  switch (type) {
  case SpawnType::SupplyWagon:
    // Cargo bed, wheels and the draught horse in front of it.
    return RigidBodyShape{.half_width = 0.82F,
                          .half_length = 2.23F,
                          .center_ahead = 0.78F,
                          .height = 1.72F};
  default:
    return std::nullopt;
  }
}

} // namespace Game::Units
