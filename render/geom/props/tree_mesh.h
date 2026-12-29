#pragma once

#include "render/geom/props/foliage_builder.h"

namespace Render::GL::BackendPipelines {

auto build_pine_tree_mesh(Leafage leafage = Leafage::EveryLeaf) -> FoliageMesh;
auto build_cypress_tree_mesh(Leafage leafage = Leafage::EveryLeaf) -> FoliageMesh;
auto build_olive_tree_mesh(Leafage leafage = Leafage::EveryLeaf) -> FoliageMesh;
auto build_palm_tree_mesh(Leafage leafage = Leafage::EveryLeaf) -> FoliageMesh;

} // namespace Render::GL::BackendPipelines
