#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "../../core/component.h"
#include "../../util/box_walk.h"
#include "../hill_footing.h"
#include "../navigation/pathfinding.h"
#include "formation_crowd.h"

namespace Game::Systems::Combat {

// How far round its men a company looks for things to step round, and beyond twice
// their reach for walls.
inline constexpr float k_obstacle_awareness = 4.0F;
inline constexpr float k_wall_awareness = 1.5F;

// Two men of one company never take places closer together than this. A unit
// layout packed tighter leaves the men who arrive last with nowhere to stand.
[[nodiscard]] constexpr auto soldier_place_gap(float spacing,
                                               float body_radius) noexcept -> float {
  return std::max(0.28F, std::min(spacing * 0.5F, body_radius * 1.25F));
}

struct SlotWalk {
  const Engine::Core::TransformComponent& actor;
  // The company as it was drawn last, its soldiers with it.
  const Engine::Core::FormationPresentationComponent& formation;
  // Whoever he would walk into, of his own rank or another company.
  const std::vector<Passerby>& in_the_way;
  // Trees, stones and carts: he steps round them on the side that is nearer.
  Boxes obstacles;
  // The subset that can move from one tick to the next.
  Boxes moving_obstacles{};
  // Houses, towers and runs of wall: he stays on the side his company is on.
  Boxes walls;
  // How far ahead he looks for somebody he would walk into. None in a fight, where
  // everybody is close and only who stands too near matters.
  float foresight_seconds{0.0F};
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
  // The head of the company may already be on the walk above him.
  std::optional<PlanarPoint> stair_foot;
  Pathfinding::Passability passability{Pathfinding::Passability::Light};
  HillFooting footing;
  float delta_time{0.0F};
  // The places his company has given out this tick.
  std::vector<PlanarPoint>* reserved_places{nullptr};

  // Valid only during this company's publication. Terrain probes outside
  // the square and all hill, obstacle and wall constraints remain exact.
  float open_terrain_half_width{0.0F};
  [[nodiscard]] auto on_open_terrain(PlanarPoint place) const noexcept -> bool {
    return std::abs(place.x - actor.position.x) < open_terrain_half_width &&
           std::abs(place.z - actor.position.z) < open_terrain_half_width;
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
