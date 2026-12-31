#pragma once

#include <optional>

#include "../../core/arena_entrant.h"
#include "../../core/duellist.h"
#include "../../core/registry.h"
#include "../../core/wall_walk_geometry.h"
#include "../../util/planar_math.h"

namespace Game::Systems::Duel {

[[nodiscard]] inline auto
mark_of(const Engine::Core::DuellistComponent& champion) noexcept -> PlanarPoint {
  return {.x = champion.mark_x, .z = champion.mark_z};
}

// He has been out on the sand once and salutes nobody a second time.
[[nodiscard]] inline auto
has_come_in(const Engine::Core::DuellistComponent& champion) noexcept -> bool {
  return champion.beat > 0U;
}

// Where on the sand he goes first, for a champion and for whoever comes in with him.
[[nodiscard]] inline auto
mark_of(const Engine::Core::Registry& registry,
        Engine::Core::EntityID id) -> std::optional<PlanarPoint> {
  if (auto const* champion = registry.try_get<Engine::Core::DuellistComponent>(id)) {
    return mark_of(*champion);
  }
  auto const* entrant = registry.try_get<Engine::Core::ArenaEntrantComponent>(id);
  return entrant != nullptr
             ? std::optional(PlanarPoint{.x = entrant->mark_x, .z = entrant->mark_z})
             : std::nullopt;
}

// He has not come through this gate yet: it lies between him and his mark on the sand.
[[nodiscard]] inline auto
has_still_to_pass(PlanarPoint mark, PlanarPoint he, PlanarPoint gate) noexcept -> bool {
  return segment_box_gap(he - gate, mark - gate, 0.0F, 0.0F) <
         WallWalk::k_gatehouse.passage_half;
}

} // namespace Game::Systems::Duel
