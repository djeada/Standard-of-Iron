#pragma once

#include <optional>

#include "../core/wall_walk_geometry.h"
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

// The siege tower is drawn half as large again as it is authored. Its highest floor is
// level with its bridge, and lies so far below the top of its parapet.
inline constexpr float k_siege_tower_scale = 1.5F;
inline constexpr float k_siege_tower_bridge_floor =
    Game::Systems::WallWalk::k_siege_bridge_height / k_siege_tower_scale;
inline constexpr float k_siege_tower_height = k_siege_tower_bridge_floor + 1.03F;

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
    return RigidBodyShape{
        .half_width = 0.74F, .half_length = 0.66F, .height = k_siege_tower_height};
  default:
    return std::nullopt;
  }
}

// The ground a big body covers where it stands, as drawn at scale 1: the elephant
// between its feet, a sheep, an engine, a wagon with its horse.
[[nodiscard]] constexpr auto
standing_frame(SpawnType type) -> std::optional<RigidBodyShape> {
  if (type == SpawnType::Elephant) {
    return RigidBodyShape{.half_width = 0.27F, .half_length = 0.52F, .height = 1.60F};
  }
  if (type == SpawnType::Sheep) {
    return RigidBodyShape{.half_width = 0.18F, .half_length = 0.38F, .height = 0.62F};
  }
  if (type == SpawnType::Wolf) {
    return RigidBodyShape{.half_width = 0.13F, .half_length = 0.46F, .height = 0.72F};
  }
  auto const engine = engine_body_shape(type);
  return engine ? engine : rigid_body_shape(type);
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
