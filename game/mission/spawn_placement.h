#pragma once

#include <QVector3D>

#include <cstdint>
#include <optional>

#include "game/core/entity_id.h"

namespace Engine::Core {
class World;
}

namespace Game::Mission {

inline constexpr int k_spawn_search_rings = 48;

enum class BuildingFootprints : std::uint8_t {
  Trust = 0,
  Refuse = 1,
  // Reserves can form up in a courtyard with just enough room for their ranks.
  Garrison = 2,
};

[[nodiscard]] auto
find_free_ground_near(Engine::Core::World& world,
                      Engine::Core::EntityID placed,
                      const QVector3D& origin,
                      BuildingFootprints buildings = BuildingFootprints::Trust)
    -> std::optional<QVector3D>;

[[nodiscard]] auto
place_clear_of_units(Engine::Core::World& world,
                     Engine::Core::EntityID placed,
                     const QVector3D& origin,
                     BuildingFootprints buildings = BuildingFootprints::Trust)
    -> std::optional<QVector3D>;

// Where a wave arriving at `entry` should actually appear so that nobody on the
// local player's side sees it materialise. Returns `entry` itself when it is
// already out of sight. Otherwise walks back from `entry`, away from
// `destination`, to the nearest walkable ground that is connected to `entry`
// and outside every local and allied unit's sight, so the troops are seen
// marching in rather than appearing. When the whole search area is watched it
// returns the least-watched candidate.
// How far inside the sight of the local player's side `at` lies, in metres;
// zero or less means nobody on that side can see it.
[[nodiscard]] auto arrival_exposure(Engine::Core::World& world,
                                    const QVector3D& at,
                                    int arriving_owner) -> float;

// Whether a company can form up at `at` and march off: every cell round it is
// open ground, and it does not stand higher than `entry` (a wave moved out of
// sight up a hillside left riders stranded on the slope).
[[nodiscard]] auto arrival_ground_is_open(Engine::Core::World& world,
                                          const QVector3D& at,
                                          const QVector3D& entry) -> bool;

[[nodiscard]] auto find_hidden_arrival(Engine::Core::World& world,
                                       const QVector3D& entry,
                                       const QVector3D& destination,
                                       int arriving_owner) -> QVector3D;

} // namespace Game::Mission
