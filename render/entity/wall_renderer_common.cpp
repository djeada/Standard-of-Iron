#include "render/entity/wall_renderer_common.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>

#include "game/core/component_gameplay.h"
#include "game/core/wall_walk_geometry.h"
#include "game/core/world.h"
#include "render/entity/building_archetype_library.h"
#include "render/entity/building_decay.h"

namespace Render::GL {

namespace WW = Game::Systems::WallWalk;

namespace {

auto wall_archetype_index(WallVariant variant) -> std::size_t {
  return static_cast<std::size_t>(variant);
}

// Sets a piece of the walk down, its depth towards the town.
void submit_walk_piece(ISubmitter& out,
                       const DrawContext& ctx,
                       const BuildingArchetypeSet& piece,
                       const QVector3D& at,
                       WW::Inward facing) {
  DrawContext placed = ctx;
  placed.model.setToIdentity();
  placed.model.translate(at);
  placed.model.rotate(std::atan2(facing.x, facing.z) * 180.0F /
                          std::numbers::pi_v<float>,
                      0.0F,
                      1.0F,
                      0.0F);
  submit_building_instance(out, placed, piece.for_state(resolve_building_state(ctx)));
}

// The wall drawn here, with what leads along it. One in ruins has lost its walk.
auto standing_piece(const DrawContext& ctx) -> WW::WallPiece {
  if (ctx.entity == nullptr ||
      resolve_building_state(ctx) == BuildingState::Destroyed) {
    return {};
  }
  const auto* wall =
      ctx.entity->registry()->try_get<Engine::Core::WallSegmentComponent>(
          ctx.entity->get_id());
  return wall != nullptr ? wall->piece : WW::WallPiece{};
}

} // namespace

void submit_wall_walk(ISubmitter& out,
                      const DrawContext& ctx,
                      const WallArchetypeSet& archetypes,
                      const WW::WallPiece& piece) {
  const QVector3D wall = ctx.model.column(3).toVector3D();
  WW::for_each_stretch(piece,
                       [&](Game::Systems::PlanarPoint middle, WW::Inward inward) {
                         submit_walk_piece(out,
                                           ctx,
                                           *archetypes.walk_span,
                                           wall + QVector3D(middle.x, 0.0F, middle.z),
                                           inward);
                       });
  if (piece.walk && piece.inward.corner()) {
    submit_walk_piece(out,
                      ctx,
                      *archetypes.walk_landing,
                      wall,
                      WW::corner_plate_facing(piece.inward));
  }
  if (piece.stair != 0) {
    submit_walk_piece(out,
                      ctx,
                      piece.stair > 0 ? *archetypes.walk_stair_right
                                      : *archetypes.walk_stair_left,
                      wall,
                      piece.inward);
  }
}

void submit_wall_ladder(ISubmitter& out,
                        const DrawContext& ctx,
                        const BuildingArchetypeSet& archetype) {
  submit_building_instance(out, ctx, archetype.for_state(resolve_building_state(ctx)));
  draw_building_selection_overlay(out, ctx, BuildingSelectionStyle{0.7F, 1.1F});
}

auto wall_archetype_set(std::string_view name_prefix) -> WallArchetypeSet {
  WallArchetypeSet out{};

  for (int i = 0; i < static_cast<int>(out.variants.size()); ++i) {
    out.variants[static_cast<std::size_t>(i)] =
        &building_archetype_set(std::string(name_prefix) + "_" + std::to_string(i));
  }
  out.walk_span = &building_archetype_set(std::string(name_prefix) + "_walk_span");
  out.walk_landing =
      &building_archetype_set(std::string(name_prefix) + "_walk_landing");
  out.walk_stair_right = &building_archetype_set(wall_stair_name(name_prefix, 1));
  out.walk_stair_left = &building_archetype_set(wall_stair_name(name_prefix, -1));

  return out;
}

void submit_wall_segment_variant(ISubmitter& out,
                                 const DrawContext& ctx,
                                 const WallArchetypeSet& archetypes,
                                 WallVariant variant) {
  submit_building_instance(
      out,
      ctx,
      archetypes.variants[wall_archetype_index(variant)]->for_state(
          resolve_building_state(ctx)));
  submit_wall_walk(out, ctx, archetypes, standing_piece(ctx));
  draw_building_selection_overlay(out, ctx, BuildingSelectionStyle{2.0F, 2.0F});
}

} // namespace Render::GL
