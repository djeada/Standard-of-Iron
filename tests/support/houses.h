#pragma once

#include <cmath>

#include "game/core/entity_id.h"
#include "game/systems/building_collision_registry.h"
#include "game/visuals/town_layout.h"

namespace TestSupport {

// Which house stands on a lot is decided by where the lot is. This is the x nearest to
// zero at which the house that is built satisfies `wanted`.
template <typename Wanted>
[[nodiscard]] auto home_lot_x(float z, const Wanted& wanted) -> float {
  namespace Town = Game::Visuals::Town;
  for (int half_steps = 0; half_steps < 80; ++half_steps) {
    for (float const side : {1.0F, -1.0F}) {
      float const x = side * 0.5F * static_cast<float>(half_steps);
      if (wanted(Town::home_visual_variant(Town::home_placement_seed(x, z, 0U)))) {
        return x;
      }
    }
  }
  return std::nanf("");
}

// A Roman house with a plain gable, its ridge across the way of whoever comes along z.
// Returns the walls it is drawn with.
inline auto raise_gabled_house(Engine::Core::EntityID id,
                               float z) -> Game::Systems::TurnedBox {
  namespace Town = Game::Visuals::Town;
  float const x = home_lot_x(z, [](int variant) {
    return Town::roman_home_traits(variant).roof == Town::RomanHomeTraits::Roof::GableX;
  });
  auto& buildings = Game::Systems::BuildingCollisionRegistry::instance();
  buildings.register_building(id, "home", x, z, 1);
  // Only the workshop has this gable, and its nearest seed can be a whole
  // lot away. Keep the original lane half a unit off the line of travel
  // so the camera sees one corner before the other.
  constexpr float k_lane_x = -0.5F;
  buildings.update_building_position(id, k_lane_x, z);
  return Game::Systems::walls_of(*buildings.find_building(id));
}

} // namespace TestSupport
