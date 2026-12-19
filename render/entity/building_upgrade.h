#pragma once

#include <vector>

#include "render/entity/building_state.h"

namespace Engine::Core {
class UnitComponent;
}

namespace Render::GL {
struct BuildingArchetypeCatalogEntry;
struct DrawContext;
struct HomeSmokeAnchor;
class ISubmitter;

struct UpgradeArchitecture {
  bool carthage{};
  bool stone_wall{};
  bool tenement{};
};

void add_building_upgrade_descriptions(std::vector<BuildingArchetypeCatalogEntry>& out);

void submit_building_upgrade(const DrawContext& ctx,
                             const Engine::Core::UnitComponent& unit,
                             BuildingState state,
                             UpgradeArchitecture style,
                             ISubmitter& out);

void raise_home_anchors(const DrawContext& ctx,
                        UpgradeArchitecture style,
                        HomeSmokeAnchor& anchor);

} // namespace Render::GL
