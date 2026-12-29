#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "../util/turned_box.h"
#include "../visuals/vessels.h"
#include "shoreline.h"

namespace Game::Map {

struct MapDefinition;

using VesselKind = Game::Visuals::Vessels::Kind;

// Why a hull cannot lie somewhere.
enum class HullFault : std::uint8_t {
  Aground,
  Bridge,
  Building,
  Vessel
};

// So much open water a hull that lies still keeps on every side, and a man who steers
// one along the bank.
inline constexpr float k_hull_berth = 0.40F;

// Whether a hull has the water under all of it, clear of the banks and the bridges by
// `berth`. What else is in the water is up to whoever asks.
[[nodiscard]] auto hull_in_open_water(const Waters& waters,
                                      const Game::Systems::TurnedBox& hull,
                                      float berth) -> std::optional<HullFault>;

// A vessel of a dock, where it lies from the start.
struct Mooring {
  // The structure of the map it belongs to.
  std::size_t dock{0U};
  VesselKind kind{VesselKind::Boat};
  Game::Systems::PlanarPoint at;
  float yaw{0.0F};
  // The surface of the water there.
  float level{0.0F};

  [[nodiscard]] auto hull() const -> Game::Systems::TurnedBox {
    return Game::Visuals::Vessels::hull_box(kind, at, yaw);
  }
};

// A dock where not even a boat finds room, and what is in the way. One that is only
// shut in by the ships beside it is none: they lie at its quay too.
struct IdleDock {
  std::size_t dock{0U};
  HullFault fault{HullFault::Aground};
};

struct Harbour {
  std::vector<Mooring> moorings;
  std::vector<IdleDock> idle;
};

// Who lies at the docks of a map. Every vessel has room there: each dock gets the ship
// that would call at it or, where a ship finds none, a boat, and otherwise it stays
// empty. The map loader puts these vessels out, and the terrain audit reports the docks
// that stay empty.
[[nodiscard]] auto plan_harbour(const MapDefinition& map) -> Harbour;

} // namespace Game::Map
