#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "../../core/component.h"
#include "../hill_footing.h"
#include "../navigation/pathfinding.h"
#include "../rigid_bodies.h"
#include "formation_foreign_grid.h"

namespace Game::Map {
class WorldPropClearanceIndex;
}

namespace Engine::Core {
class World;
}

namespace Game::Systems::Combat {

inline constexpr float k_soldier_prop_awareness = 4.0F;
inline constexpr float k_soldier_building_awareness = 1.5F;
inline constexpr float k_soldier_rigid_body_awareness = 6.0F;

[[nodiscard]] auto foreign_gather_radius(float spacing, bool mounted) -> float;

// Two men of one company never take places closer together than this. A unit
// layout packed tighter leaves the men who arrive last with nowhere to stand.
[[nodiscard]] constexpr auto soldier_place_gap(float spacing,
                                               float body_radius) noexcept -> float {
  return std::max(0.28F, std::min(spacing * 0.5F, body_radius * 1.25F));
}

struct SolidBody {
  float min_x{0.0F};
  float max_x{0.0F};
  float min_z{0.0F};
  float max_z{0.0F};
};

struct SlotWalk {
  const Engine::Core::TransformComponent& actor;
  const Engine::Core::FormationPresentationComponent& formation;
  const std::vector<Engine::Core::FormationSoldierPresentation>& neighbors;
  const std::vector<ForeignSoldier>& foreign_neighbors;
  float crowd_step_budget{0.0F};
  float squad_speed{0.0F};
  float march_speed{0.0F};
  float spacing{0.0F};
  float body_radius{0.0F};
  int rows{1};
  std::uint32_t seed{0U};
  bool mounted{false};
  bool engaged{false};
  bool closed_with_target{false};
  bool external_reform{false};
  bool position_is_authored{false};
  bool walking_to_work_posts{false};
  bool worker{false};
  const std::vector<SolidBody>* solid_bodies{nullptr};
  const Engine::Core::World* rigid_body_world{nullptr};
  const std::vector<Game::Systems::RigidBodyBox>* rigid_bodies{nullptr};
  const Game::Map::WorldPropClearanceIndex* props{nullptr};
  Pathfinding::Passability passability{Pathfinding::Passability::Light};
  HillFooting footing;
  float delta_time{0.0F};
  std::vector<QVector3D>* reserved_destinations{nullptr};

  // Valid only during this company's publication. Terrain probes outside
  // the square and all hill, prop and building constraints remain exact.
  float open_terrain_half_width{0.0F};
  [[nodiscard]] auto on_open_terrain(float x, float z) const noexcept -> bool {
    return std::abs(x - actor.position.x) < open_terrain_half_width &&
           std::abs(z - actor.position.z) < open_terrain_half_width;
  }
};

// Moves one soldier for one tick. The company's transform is the only position
// the game knows; a soldier is drawn at a place of his own only so that he can
// walk instead of slide. He is either in the ranks, walking to his slot and
// giving way to what stands in one man's way, or rejoining: out of his slot's
// reach, on the company's own road back to it at a run. There is no third
// state, so there is no soldier the company has left behind.
void walk_formation_slot(const SlotWalk& walk,
                         const Engine::Core::FormationSoldierPresentation* previous,
                         Engine::Core::FormationSoldierPresentation& soldier);

} // namespace Game::Systems::Combat
