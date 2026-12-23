#pragma once

#include <cstdint>
#include <vector>

#include "game/map/biome_settings.h"
#include "game/map/map_definition.h"
#include "render/geom/props/sculpted_props.h"

namespace Game::Map {
class TerrainService;
}

namespace Render::Ground::Scatter {

// What a statue prop shows. A map only says that a statue stands there; whom it
// shows and which way it looks follow from the place.
struct CastStatue {
  const Game::Map::WorldProp* prop{nullptr};
  Render::GL::SculptedProp figure{Render::GL::SculptedProp::StatueOrator};
  float rotation{0.0F};
  // Two statues that were set up as a pair are cut from the same stone.
  std::uint32_t seed{0U};
};

// Casts every statue of a map, in the order of `props`. Every people sets up
// its own: magistrates, Minerva and the she-wolf on Roman land, Baal Hammon,
// Tanit and the war elephant on Punic land, and where many stand in rows there,
// the votive stones of a tophet. Both have keepers for their graves, the fallen
// colossus lies among ruins, two at a gate match, and neighbours along a street
// differ. A statue without an authored rotation is turned by quarters to face the
// nearest road, so its square plinth keeps covering the same ground.
[[nodiscard]] auto
cast_statues(const std::vector<Game::Map::WorldProp>& props,
             const Game::Map::TerrainService& terrain,
             const Game::Map::BiomeSettings& land) -> std::vector<CastStatue>;

} // namespace Render::Ground::Scatter
