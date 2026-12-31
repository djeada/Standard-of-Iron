#include "arena_gates.h"

#include <limits>

#include "../../core/ambient_session.h"
#include "../../core/component_core.h"
#include "../../core/component_gameplay.h"
#include "../../core/world.h"
#include "../../map/terrain_service.h"
#include "led_ground.h"

namespace Game::Systems::ArenaGates {

auto middle_of_the_sand(const Engine::Core::World& world)
    -> std::optional<PlanarPoint> {
  auto const* terrain = Game::Session::services_for(world).terrain;
  if (terrain == nullptr || !terrain->arena_games()) {
    return std::nullopt;
  }
  PlanarPoint sum{};
  int gates = 0;
  for (auto [id, doors, at] : world.view<const Engine::Core::GateComponent,
                                         const Engine::Core::TransformComponent>()) {
    sum = sum + PlanarPoint{.x = at.position.x, .z = at.position.z};
    ++gates;
  }
  return gates > 0 ? std::optional(sum * (1.0F / static_cast<float>(gates)))
                   : std::nullopt;
}

auto is_on_the_sand(const Engine::Core::World& world, const QVector3D& feet) -> bool {
  auto const middle = middle_of_the_sand(world);
  return middle &&
         LedGround::walks_across(
             {middle->x, LedGround::surface_height(middle->x, middle->z), middle->z},
             feet);
}

auto nearest_way_in(const Engine::Core::World& world,
                    PlanarPoint at) -> std::optional<WayIn> {
  constexpr float k_in_front = 5.0F;
  constexpr float k_well_inside = 9.0F;
  auto const middle = middle_of_the_sand(world);
  if (!middle) {
    return std::nullopt;
  }
  std::optional<WayIn> way;
  float shortest = std::numeric_limits<float>::max();
  for (auto [id, doors, place] : world.view<const Engine::Core::GateComponent,
                                            const Engine::Core::TransformComponent>()) {
    PlanarPoint const gate{.x = place.position.x, .z = place.position.z};
    float const distance = planar_length(gate - at);
    float const across = planar_length(*middle - gate);
    if (distance >= shortest || across <= k_well_inside) {
      continue;
    }
    PlanarPoint const inward = (*middle - gate) * (1.0F / across);
    shortest = distance;
    way = WayIn{.outside = gate - inward * k_in_front,
                .mark = gate + inward * k_well_inside};
  }
  return way;
}

} // namespace Game::Systems::ArenaGates
