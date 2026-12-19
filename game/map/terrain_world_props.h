#pragma once

#include <vector>

#include "map_definition.h"

namespace Game::Map {

class TerrainHeightMap;

// Ground kept clear of generated props around an authored troop spawn.
[[nodiscard]] inline auto spawn_clearance_radius(Game::Units::SpawnType type) -> float {
  const auto troop_type = Game::Units::spawn_typeToTroopType(type);
  const bool solo_unit =
      (troop_type.has_value() && Game::Units::is_commander_troop(*troop_type)) ||
      type == Game::Units::SpawnType::Builder || type == Game::Units::SpawnType::Healer;
  return solo_unit ? 3.5F : 6.2F;
}

[[nodiscard]] auto build_runtime_world_props(
    const TerrainHeightMap& height_map,
    const BiomeSettings& biome_settings,
    CoordSystem coord_system,
    const std::vector<WorldProp>& authored_world_props,
    const std::vector<UnitSpawn>& unit_spawns = {}) -> std::vector<WorldProp>;

[[nodiscard]] auto world_props_match(const std::vector<WorldProp>& lhs,
                                     const std::vector<WorldProp>& rhs) -> bool;

[[nodiscard]] auto
has_runtime_harvest_props(const std::vector<WorldProp>& world_props) -> bool;

} // namespace Game::Map
