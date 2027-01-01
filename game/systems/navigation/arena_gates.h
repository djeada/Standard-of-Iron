#pragma once

#include <QVector3D>

#include <optional>

#include "../../util/planar_math.h"

namespace Engine::Core {
class World;
}

// An arena: sand with stands all around it, and gates in them. Without games on the map
// there is none.
namespace Game::Systems::ArenaGates {

[[nodiscard]] auto
middle_of_the_sand(const Engine::Core::World& world) -> std::optional<PlanarPoint>;

// Down there, with no wall between him and the middle: neither up on the stands nor
// outside.
[[nodiscard]] auto is_on_the_sand(const Engine::Core::World& world,
                                  const QVector3D& feet) -> bool;

struct WayIn {
  // In front of the gate, and where he stands once he is through it.
  PlanarPoint outside{};
  PlanarPoint mark{};
};

[[nodiscard]] auto nearest_way_in(const Engine::Core::World& world,
                                  PlanarPoint at) -> std::optional<WayIn>;

} // namespace Game::Systems::ArenaGates
