#pragma once

#include <QVector3D>

#include <string_view>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"
#include "render/entity/town_dress.h"

namespace Render::GL {

// Where a city keeps its riding horses. The horses themselves are bodies of their own
// and stand in the yard before it.
struct StableLook {
  std::string_view name_prefix;
  const Dress::Style& dress;
};

[[nodiscard]] auto roman_stable_look() -> const StableLook&;
[[nodiscard]] auto carthage_stable_look() -> const StableLook&;

auto build_stable_desc(const StableLook& look,
                       BuildingState state) -> BuildingArchetypeDesc;

} // namespace Render::GL
