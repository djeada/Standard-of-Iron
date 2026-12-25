#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "core/entity_id.h"
#include "core/wall_walk_way.h"
#include "units/spawn_type.h"
#include "util/planar_math.h"
#include "wall_walk_network.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::WallWalk {

[[nodiscard]] auto can_climb_walls(Game::Units::SpawnType type) -> bool;

[[nodiscard]] auto
any_can_climb_walls(const Engine::Core::World& world,
                    const std::vector<Engine::Core::EntityID>& units) -> bool;

// A place on a wall where a company is sent.
struct Post {
  WallWalkNetwork::Index place{0};
  PlanarPoint at;
};

// The place on a wall that somebody points at, if troops of this owner get up there:
// over a stair or a ladder of their own, or over the bridge of a siege tower.
[[nodiscard]] auto wall_walk_order_at(const Engine::Core::World& world,
                                      int owner_id,
                                      PlanarPoint at) -> std::optional<Post>;

// He points at a wall of this owner that has neither stair nor ladder.
[[nodiscard]] auto is_wall_walk_without_access(const Engine::Core::World& world,
                                               int owner_id,
                                               PlanarPoint at) -> bool;

// Up to `count` places on the wall about the one he points at, one company apart and
// clear of those already on it or bound for it, other than `movers`. Fewer than asked
// for means the wall is full there.
[[nodiscard]] auto
wall_walk_posts(const Engine::Core::World& world,
                int owner_id,
                PlanarPoint at,
                std::size_t count,
                const std::vector<Engine::Core::EntityID>& movers) -> std::vector<Post>;

// Where companies other than these stand on walls, or are bound to.
[[nodiscard]] auto companies_on_walls(const Engine::Core::World& world,
                                      const std::vector<Engine::Core::EntityID>& but)
    -> std::vector<PlanarPoint>;

// Ground at the foot of the wall, where troops wait that cannot go up: a few paces out
// from the stair, and of a wall that is not their own, on the outside.
[[nodiscard]] auto foot_of_wall(const Engine::Core::World& world,
                                int owner_id,
                                const Post& post) -> PlanarPoint;

// One way up to a walk: a stair, a ladder, or the bridge of a siege tower.
struct WayUp {
  // From the open ground before it to its lowest step, and on to the edge of the walk.
  std::vector<WaySpot> spots;
  // The place on the walk where it ends.
  WallWalkNetwork::Index top{0};

  [[nodiscard]] auto foot() const -> PlanarPoint {
    return {.x = spots.front().x, .z = spots.front().z};
  }
};

// The way by which troops of this owner are soonest up at a place.
[[nodiscard]] auto way_up_to(const Engine::Core::World& world,
                             int owner_id,
                             PlanarPoint from,
                             WallWalkNetwork::Index place) -> std::optional<WayUp>;
// The way by which they are soonest down from it and at a place on the ground, while
// others are on the ways up whose feet are `taken`.
[[nodiscard]] auto
way_down_from(const Engine::Core::World& world,
              int owner_id,
              WallWalkNetwork::Index place,
              PlanarPoint to,
              std::span<const PlanarPoint> taken) -> std::optional<WayUp>;
// The way up that begins no further than `reach` from here and leads to this place.
[[nodiscard]] auto way_up_from(const Engine::Core::World& world,
                               int owner_id,
                               PlanarPoint here,
                               float reach,
                               WallWalkNetwork::Index place) -> std::optional<WayUp>;

} // namespace Game::Systems::WallWalk
