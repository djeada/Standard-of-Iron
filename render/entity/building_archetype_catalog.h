#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

namespace Render::GL {

struct BuildingArchetypeCatalogEntry {
  std::string name;
  std::function<BuildingArchetypeDesc(BuildingState)> build;

  std::vector<std::string> kinds;
};

[[nodiscard]] auto home_archetype_name(std::string_view nation,
                                       int variant) -> std::string;

auto building_archetype_catalog() -> const std::vector<BuildingArchetypeCatalogEntry>&;

} // namespace Render::GL
