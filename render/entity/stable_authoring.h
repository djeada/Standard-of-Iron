#pragma once

#include <QVector3D>

#include <string_view>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_state.h"

namespace Render::GL {

// Where a city keeps its riding horses. The horses themselves are bodies of their own
// and stand in the yard before it.
struct StableLook {
  std::string_view name_prefix;
  bool tiled_roof{true};
  QVector3D stone;
  QVector3D stone_shade;
  QVector3D stone_dark;
  QVector3D timber;
  QVector3D timber_light;
  QVector3D timber_dark;
  QVector3D tile;
  QVector3D tile_light;
  QVector3D tile_dark;
  QVector3D deck;
  QVector3D earth;
  QVector3D leather;
  // The horse painted on its wall.
  QVector3D paint;
};

[[nodiscard]] auto roman_stable_look() -> const StableLook&;
[[nodiscard]] auto carthage_stable_look() -> const StableLook&;

auto build_stable_desc(const StableLook& look,
                       BuildingState state) -> BuildingArchetypeDesc;

} // namespace Render::GL
