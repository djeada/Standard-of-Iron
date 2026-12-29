#pragma once

#include <cmath>

#include "../systems/nation_id.h"
#include "../util/turned_box.h"
#include "../visuals/vessels.h"
#include "component_core.h"

namespace Engine::Core {

// A boat or a ship on the water, its transform at the surface with the bow ahead. It is
// no unit: nobody selects it or counts it, and the only one who can take it out is a
// led commander.
struct VesselComponent {
  Game::Visuals::Vessels::Kind kind{Game::Visuals::Vessels::Kind::Boat};
  // Whose yard it comes from, and whose colours it flies.
  Game::Systems::NationID nation{Game::Systems::NationID::RomanRepublic};
  int owner_id{0};
  // It still lies on its lines at the quay.
  bool moored{true};
  // The way it has on, which it loses by and by once nobody steers it.
  float pace{0.0F};
  // How far its oars have taken it, in metres of open water, and how much they are at
  // work: at nothing they trail along the hull.
  float rowed{0.0F};
  float effort{0.0F};

  // One pull at the oars takes it so far.
  static constexpr float k_stroke = 5.0F;
  // How far through the stroke they are, from one catch to the next.
  [[nodiscard]] auto stroke() const -> float {
    float const strokes = rowed / k_stroke;
    return strokes - std::floor(strokes);
  }
};

[[nodiscard]] inline auto
hull_of(const VesselComponent& vessel,
        const TransformComponent& body) -> Game::Systems::TurnedBox {
  return Game::Visuals::Vessels::hull_box(
      vessel.kind, {.x = body.position.x, .z = body.position.z}, body.rotation.y);
}

} // namespace Engine::Core
