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

// A siege engine, for the man led by hand, who meets the machine he can see. Men
// in ranks still pass it as they always have. Measured from the engine as it is
// drawn, for an engine of scale 1.
[[nodiscard]] constexpr auto
engine_body_shape(SpawnType type) -> std::optional<RigidBodyShape> {
  switch (type) {
  case SpawnType::Catapult:
    return RigidBodyShape{.half_width = 0.74F, .half_length = 0.55F, .height = 1.02F};
  case SpawnType::Ballista:
    return RigidBodyShape{.half_width = 0.52F,
                          .half_length = 0.67F,
                          .center_ahead = 0.05F,
                          .height = 0.80F};
  case SpawnType::Ram:
    return RigidBodyShape{.half_width = 0.58F, .half_length = 1.15F, .height = 1.30F};
  case SpawnType::SiegeTower:
    return RigidBodyShape{.half_width = 0.66F, .half_length = 0.56F, .height = 2.95F};
  default:
    return std::nullopt;
  }
}

// A beast too big to step over once it is down. Measured from the carcass as it
// is drawn, for a beast of scale 1; `aside` is the way its back falls.
struct FallenBodyShape {
  float half_width{0.0F};
  float half_length{0.0F};
  float ahead{0.0F};
  float aside{0.0F};
  float height{0.0F};
};

[[nodiscard]] constexpr auto
fallen_body_shape(SpawnType type) -> std::optional<FallenBodyShape> {
  if (type == SpawnType::Elephant) {
    return FallenBodyShape{.half_width = 0.64F,
                           .half_length = 0.91F,
                           .ahead = -0.13F,
                           .aside = 0.14F,
                           .height = 0.95F};
  }
  return std::nullopt;
}

} // namespace Game::Units
