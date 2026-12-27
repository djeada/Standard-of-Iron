#include "render/entity/barracks_stockpile.h"

#include <QMatrix4x4>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "game/core/component_economy.h"
#include "game/core/entity.h"
#include "game/systems/resource_stockpile.h"
#include "render/entity/barracks_stock_authoring.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_decay.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_state.h"
#include "render/frame/submitter.h"

namespace Render::GL {
namespace {

using Game::Systems::k_stockpile_deposit_flash_seconds;

struct LoadLook {
  float Engine::Core::StockpileComponent::*fill;
  QVector3D main;
  QVector3D second;
};

auto look_of(StockLoad load) -> const LoadLook& {
  using Stores = Engine::Core::StockpileComponent;
  // In the order of the loads.
  static const std::array<LoadLook, k_stock_loads.size()> k_looks{{
      {&Stores::wood_fill, {0.35F, 0.24F, 0.15F}, {0.76F, 0.57F, 0.35F}},
      {&Stores::stone_fill, {0.77F, 0.73F, 0.64F}, {0.68F, 0.64F, 0.55F}},
      {&Stores::iron_fill, {0.29F, 0.27F, 0.28F}, {0.47F, 0.29F, 0.18F}},
      {&Stores::food_fill, {0.74F, 0.63F, 0.44F}, {0.42F, 0.31F, 0.19F}},
  }};
  return k_looks.at(static_cast<std::size_t>(load));
}

auto pieces_lying(StockLoad load, float fill) -> int {
  if (fill <= 0.01F) {
    return 0;
  }
  const int full = stock_pieces(load);
  return std::clamp(
      static_cast<int>(std::lround(fill * static_cast<float>(full))), 1, full);
}

auto load_archetypes(StockLoad load, int pieces) -> const BuildingArchetypeSet& {
  static std::array<std::array<const BuildingArchetypeSet*, 11>, k_stock_loads.size()>
      s_sets{};
  const BuildingArchetypeSet*& set =
      s_sets.at(static_cast<std::size_t>(load)).at(static_cast<std::size_t>(pieces));
  if (set == nullptr) {
    set = &building_archetype_set(stock_load_name(load, pieces));
  }
  return *set;
}

} // namespace

void draw_barracks_stockpile(const DrawContext& ctx,
                             ISubmitter& out,
                             const BuildingArchetypeSet& yard,
                             std::span<const QVector3D> palette) {
  if (ctx.entity == nullptr) {
    return;
  }
  const auto* transform = ctx.entity->get_component<Engine::Core::TransformComponent>();
  if (transform == nullptr) {
    return;
  }
  // The carriers find it in the units of the world, whatever the barracks is scaled by.
  DrawContext in_world = ctx;
  const auto& scale = transform->scale;
  if (scale.x != 0.0F && scale.y != 0.0F && scale.z != 0.0F) {
    in_world.model.scale(1.0F / scale.x, 1.0F / scale.y, 1.0F / scale.z);
  }

  const BuildingState state = resolve_building_state(ctx);
  submit_building_instance(out, in_world, yard.for_state(state), palette);

  const auto* stores = ctx.entity->get_component<Engine::Core::StockpileComponent>();
  if (stores == nullptr || state == BuildingState::Destroyed) {
    return;
  }
  const float flash =
      std::clamp(stores->deposit_flash / k_stockpile_deposit_flash_seconds, 0.0F, 1.0F);
  const auto lit = [&](const QVector3D& color, int seed) {
    const QVector3D worn = decayed_color(color, state, seed);
    return worn + ((QVector3D(1.0F, 1.0F, 1.0F) - worn) * (flash * 0.30F));
  };
  for (const StockLoad load : k_stock_loads) {
    const LoadLook& look = look_of(load);
    const int pieces = pieces_lying(load, stores->*look.fill);
    if (pieces == 0) {
      continue;
    }
    const std::array<QVector3D, 3> colors{
        palette.front(), lit(look.main, 1), lit(look.second, 2)};
    submit_building_instance(
        out, in_world, load_archetypes(load, pieces).for_state(state), colors);
  }
}

} // namespace Render::GL
