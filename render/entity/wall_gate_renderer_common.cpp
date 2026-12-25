#include "render/entity/wall_gate_renderer_common.h"

#include <QVector3D>

#include <algorithm>
#include <string>

#include "game/core/component_gameplay.h"
#include "game/core/entity.h"
#include "game/core/wall_walk_geometry.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_render_common.h"
#include "render/entity/wall_gate_authoring.h"

namespace Render::GL {

auto wall_gate_archetype(std::string_view name_prefix) -> const BuildingArchetypeSet& {
  return building_archetype_set(std::string(name_prefix) + "_gate");
}

auto wall_gate_leaf_archetype(std::string_view name_prefix)
    -> const BuildingArchetypeSet& {
  return building_archetype_set(std::string(name_prefix) + "_gate_leaf");
}

void submit_wall_gate(ISubmitter& out,
                      const DrawContext& ctx,
                      const BuildingArchetypeSet& frame,
                      const BuildingArchetypeSet& leaf) {
  const BuildingState state = resolve_building_state(ctx);
  submit_building_instance(out, ctx, frame.for_state(state));
  draw_building_selection_overlay(out, ctx, BuildingSelectionStyle{2.0F, 2.0F});
  if (state == BuildingState::Destroyed) {
    return;
  }

  const auto* gate = ctx.entity != nullptr
                         ? ctx.entity->get_component<Engine::Core::GateComponent>()
                         : nullptr;
  const float lift = Game::Systems::WallWalk::portcullis_lift(
      k_gatehouse, gate != nullptr ? std::clamp(gate->open_amount, 0.0F, 1.0F) : 0.0F);
  // Each grate runs in a groove of its own, the lower one before the upper.
  constexpr float k_groove = 0.075F;
  DrawContext lower = ctx;
  lower.model.translate(QVector3D(0.0F, lift, k_groove));
  submit_building_instance(out, lower, leaf.for_state(state));
  DrawContext upper = ctx;
  upper.model.translate(QVector3D(0.0F, k_gate_leaf_height + (lift * 0.5F), -k_groove));
  submit_building_instance(out, upper, leaf.for_state(state));
}

} // namespace Render::GL
