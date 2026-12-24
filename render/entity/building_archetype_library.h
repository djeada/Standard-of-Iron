#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "render/cache/static_mesh_pack.h"
#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

namespace Render::GL {

[[nodiscard]] auto
building_archetype_set(std::string_view catalog_name) -> const BuildingArchetypeSet&;

[[nodiscard]] auto building_mesh_key(std::string_view catalog_name,
                                     BuildingState state) -> std::string;

void request_nation_buildings(std::string_view nation_slug);

[[nodiscard]] auto
requested_building_meshes() -> std::vector<std::shared_ptr<const MergedBuildingMesh>>;

[[nodiscard]] auto
building_source_parts(std::string_view mesh_key) -> const RenderArchetype*;

// Every building there is, ready to be packed.
[[nodiscard]] auto bake_building_meshes() -> std::vector<MergedBuildingMesh>;

// What the baked mesh of `desc` covers: its bounds, and for a standing building
// the solid blocks that hide whatever is behind them.
[[nodiscard]] auto
building_cover(const BuildingArchetypeDesc& desc,
               BuildingState state,
               const MergedBuildingMesh& mesh) -> RenderArchetypeCover;

inline constexpr std::string_view k_building_mesh_pack = "buildings.smpk";

} // namespace Render::GL
