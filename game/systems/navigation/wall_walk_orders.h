#pragma once

#include <cstddef>
#include <optional>
#include <vector>

#include "core/entity_id.h"
#include "units/spawn_type.h"

namespace Engine::Core {
class World;
}

namespace Game::Systems::WallWalk {

struct WallWalkOrder {
  float x{0.0F};
  float z{0.0F};
  float along_x{1.0F};
  float along_z{0.0F};
  // Unit step from the wall towards the town face its stair stands on.
  float inner_x{0.0F};
  float inner_z{0.0F};
};

// Ground at the foot of the wall on its town face, a few paces out from the
// stair line - where troops that cannot go up wait.
[[nodiscard]] auto foot_of_wall(const WallWalkOrder& order) -> WallWalkOrder;

[[nodiscard]] auto can_climb_walls(Game::Units::SpawnType type) -> bool;

[[nodiscard]] auto
any_can_climb_walls(const Engine::Core::World& world,
                    const std::vector<Engine::Core::EntityID>& units) -> bool;

[[nodiscard]] auto wall_walk_order_at(Engine::Core::World& world,
                                      int owner_id,
                                      float x,
                                      float z) -> std::optional<WallWalkOrder>;

// Up to `count` posts along the wall run at (x, z), one company file apart and
// clear of companies already on that run (other than `movers`). Fewer posts
// than asked means the wall is full there.
[[nodiscard]] auto wall_walk_posts(Engine::Core::World& world,
                                   int owner_id,
                                   float x,
                                   float z,
                                   std::size_t count,
                                   const std::vector<Engine::Core::EntityID>& movers)
    -> std::vector<WallWalkOrder>;

[[nodiscard]] auto is_wall_walk_without_access(Engine::Core::World& world,
                                               int owner_id,
                                               float x,
                                               float z) -> bool;

} // namespace Game::Systems::WallWalk
