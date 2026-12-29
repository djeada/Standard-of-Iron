#pragma once

#include <array>
#include <cstdint>

#include "render/geom/props/foliage_builder.h"

namespace Render::GL::BackendPipelines {

// The undergrowth. The numbers are those in PlantInstanceGpu::type_params.
enum class PlantKind : std::uint8_t {
  Shrub,
  Acanthus,
  Fern,
  Reeds
};

inline constexpr std::array k_plant_kinds{
    PlantKind::Shrub, PlantKind::Acanthus, PlantKind::Fern, PlantKind::Reeds};

// About one unit high, so that the scale of an instance is its height.
auto build_plant_mesh(PlantKind kind,
                      Leafage leafage = Leafage::EveryLeaf) -> FoliageMesh;

} // namespace Render::GL::BackendPipelines
