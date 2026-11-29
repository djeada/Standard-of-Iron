#include "formation_soldier_walk.h"

#include <QVector3D>
#include <queue>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

#include "../../map/scatter/world_prop_clearance_index.h"
#include "../../util/planar_math.h"
#include "../navigation/nav_grid.h"
#include "../rigid_bodies.h"
#include "formation_local_frame.h"
#include "formation_terrain_constraint.h"

namespace Game::Systems::Combat {
namespace {

using Soldier = Engine::Core::FormationSoldierPresentation;

constexpr float k_foreign_push_speed = 1.1F;
constexpr float k_crowd_offset_relax_seconds = 2.5F;
constexpr float k_crowd_offset_max_spacing = 0.9F;
constexpr float k_crowd_offset_settled = 0.005F;
constexpr float k_mounted_crowd_width = 0.75F;
constexpr float k_mounted_crowd_length_ratio = 0.55F;
constexpr float k_authored_velocity_smoothing_seconds = 0.10F;

constexpr float k_slot_settle_distance = 0.12F;
constexpr float k_squared_distance_clear_margin = 1.001F;
constexpr float k_obstacle_catch_up_ratio = 1.25F;
constexpr float k_min_prop_clearance = 0.22F;
constexpr float k_side_step_lookahead = 2.0F;
static_assert(k_side_step_lookahead < k_soldier_prop_awareness);
constexpr float k_side_step_min_speed = 0.15F;
constexpr float k_side_step_full_speed = 0.6F;
constexpr float k_building_standoff = 0.3F;
constexpr float k_building_shy_share = 0.5F;
constexpr float k_building_step_skin = 0.05F;
constexpr float k_building_corner_margin = 0.12F;

constexpr float k_mounted_turn_radius = 1.8F;
constexpr float k_mounted_pivot_degrees = 130.0F;
constexpr float k_mounted_turn_cap_degrees = 150.0F;
constexpr float k_mounted_catch_up_headroom = 1.3F;
constexpr float k_mounted_sidestep_speed = 0.45F;
constexpr float k_mounted_slot_behind_degrees = 100.0F;
constexpr float k_mounted_slot_behind_distance = 2.5F;
constexpr float k_mounted_settle_slot_speed = 0.25F;

constexpr float k_stranded_distance = 2.0F;
constexpr float k_straggler_distance = 0.5F;
constexpr float k_lost_distance = 12.0F;
constexpr float k_stranded_walk_progress = 0.25F;
constexpr float k_route_around_after_seconds = 0.3F;
constexpr float k_facing_ease_gain = 9.0F;
constexpr float k_facing_ease_floor = 6.0F;
constexpr float k_goal_slew_floor = 1.5F;
constexpr float k_goal_reface_degrees = 45.0F;
constexpr float k_route_cell = 0.5F;
constexpr int k_route_radius = 11;
static_assert(k_route_cell * k_route_radius < k_soldier_route_reach);
constexpr float k_route_commit_seconds = 1.2F;
constexpr float k_route_retry_seconds = 0.6F;
constexpr float k_route_force_after_seconds = 4.0F;
// A held-up man on open ground that the slope round him cuts off from his
// company walks down off it after this long.
constexpr float k_pocket_after_seconds = 2.0F;
constexpr int k_pocket_slope_cells = 8;
constexpr float k_route_arrive_distance = 0.3F;
constexpr float k_route_nav_lookahead = 4.5F;
constexpr float k_route_sample_spacing = 0.15F;
constexpr float k_rigid_route_slack = 0.04F;

[[nodiscard]] auto personal_space_of(float spacing) -> float {
  return std::max(0.28F, spacing * 0.72F);
}

struct WalkTiming {
  float dt{0.0F};
  float variation{0.0F};
  float max_speed{0.0F};
  float root_travel{0.0F};
  float desired_facing{0.0F};
  bool reset{false};
};

struct SlotAim {
  QVector3D destination;
  bool obstructed{false};
  bool held_short{false};
  float heading_change{0.0F};
  float target_x{0.0F};
  float target_z{0.0F};
  float slot_velocity_x{0.0F};
  float slot_velocity_z{0.0F};
  float dx{0.0F};
  float dz{0.0F};
  float distance{0.0F};
  float slot_distance{0.0F};
  bool routed{false};
  bool detoured{false};
  float route_x{0.0F};
  float route_z{0.0F};
  float route_hold{0.0F};
  float route_from_x{0.0F};
  float route_from_z{0.0F};
  bool route_forced{false};
  float goal_x{0.0F};
  float goal_z{0.0F};
};

struct CatchDirection {
  float x{0.0F};
  float z{0.0F};
};

struct Steering {
  float desired_x{0.0F};
  float desired_z{0.0F};
  float desired_magnitude{0.0F};
  float travel_yaw{0.0F};
  float facing_target{0.0F};
  float acceleration_step{0.0F};
  bool responding{false};
};

struct StepPlan {
  float x{0.0F};
  float z{0.0F};
  float wanted{0.0F};
  bool settled{false};
};

auto measure_timing(const SlotWalk& walk,
                    const Soldier* previous,
                    const Soldier& soldier) -> WalkTiming {
  WalkTiming timing;
  timing.dt = std::max(0.0F, walk.delta_time);
  timing.desired_facing = walk.actor.rotation.y + soldier.local_yaw;
  timing.variation = hash_unit_float(walk.seed, soldier.slot_index * 97U + 43U);
  timing.max_speed =
      std::max(1.4F,
               std::max(walk.march_speed, walk.squad_speed) *
                   (walk.mounted ? k_mounted_catch_up_headroom : 1.15F)) *
      (0.94F + timing.variation * 0.12F);
  timing.root_travel = Game::Systems::planar_length(
      walk.actor.position.x - walk.formation.motion_root_x,
      walk.actor.position.z - walk.formation.motion_root_z);
  timing.reset =
      previous == nullptr || !previous->alive || !previous->world_motion_valid ||
      !walk.formation.motion_root_valid ||
      timing.root_travel > std::max(12.0F, timing.max_speed * timing.dt * 4.0F);
  if (walk.walking_to_work_posts) {
    timing.max_speed =
        std::min(timing.max_speed, walk.march_speed / k_obstacle_catch_up_ratio);
  }
  return timing;
}

void snap_to_slot(const SlotWalk& walk,
                  const Soldier* previous,
                  Soldier& soldier,
                  const QVector3D& destination,
                  const WalkTiming& timing) {
  soldier.world_x = destination.x();
  soldier.world_z = destination.z();
  soldier.world_yaw = timing.desired_facing;
  soldier.world_motion_valid = true;
  if (!timing.reset && timing.dt > 0.0F) {
    soldier.world_velocity_x = (soldier.world_x - previous->world_x) / timing.dt;
    soldier.world_velocity_z = (soldier.world_z - previous->world_z) / timing.dt;
  }
}

void inherit_previous_motion(const Soldier& previous, Soldier& soldier) {
  soldier.world_motion_valid = true;
  soldier.world_x = previous.world_x;
  soldier.world_z = previous.world_z;
  soldier.world_yaw = previous.world_yaw;
  soldier.world_velocity_x = previous.world_velocity_x;
  soldier.world_velocity_z = previous.world_velocity_z;
  soldier.turning = previous.turning;
  soldier.turn_response_remaining = previous.turn_response_remaining;
}

auto foreign_push_direction(const SlotWalk& walk,
                            const Soldier& soldier,
                            float personal_space) -> std::pair<float, float> {
  float const crowd_radius =
      walk.mounted ? std::max(k_mounted_crowd_width, personal_space) : personal_space;
  float const along_scale = walk.mounted ? k_mounted_crowd_length_ratio : 1.0F;
  float const heading = soldier.world_yaw * std::numbers::pi_v<float> / 180.0F;
  float const heading_x = std::sin(heading);
  float const heading_z = std::cos(heading);
  float const crowd_radius_sq_clear =
      crowd_radius * crowd_radius * k_squared_distance_clear_margin;
  float push_x = 0.0F;
  float push_z = 0.0F;
  for (const auto& neighbor : walk.foreign_neighbors) {
    float away_x = soldier.world_x - neighbor.x;
    float away_z = soldier.world_z - neighbor.z;
    float const along = (away_x * heading_x) + (away_z * heading_z);
    float const across = (away_x * heading_z) - (away_z * heading_x);
    float const scaled_along = along * along_scale;
    if ((across * across) + (scaled_along * scaled_along) >= crowd_radius_sq_clear) {
      continue;
    }
    float const separation = Game::Systems::planar_length(across, scaled_along);
    if (separation >= crowd_radius) {
      continue;
    }
    if (separation < 0.001F) {
      float const angle = hash_unit_float(walk.seed, soldier.slot_index * 211U + 7U) *
                          2.0F * std::numbers::pi_v<float>;
      away_x = std::cos(angle);
      away_z = std::sin(angle);
    } else {
      float const length = Game::Systems::planar_length(away_x, away_z);
      away_x /= length;
      away_z /= length;
    }
    float const overlap = 1.0F - separation / crowd_radius;
    push_x += away_x * overlap;
    push_z += away_z * overlap;
  }
  float const push = Game::Systems::planar_length(push_x, push_z);
  if (push > 1.0F) {
    push_x /= push;
    push_z /= push;
  }
  return {push_x, push_z};
}

void relax_crowd_offset(const SlotWalk& walk,
                        const Soldier& previous,
                        Soldier& soldier,
                        float personal_space,
                        float dt) {
  auto const [foreign_push_x, foreign_push_z] =
      foreign_push_direction(walk, soldier, personal_space);
  float const relax = std::exp(-dt / k_crowd_offset_relax_seconds);
  float crowd_step_x = previous.crowd_offset_x * (relax - 1.0F) +
                       foreign_push_x * k_foreign_push_speed * dt;
  float crowd_step_z = previous.crowd_offset_z * (relax - 1.0F) +
                       foreign_push_z * k_foreign_push_speed * dt;

  float const crowd_step = Game::Systems::planar_length(crowd_step_x, crowd_step_z);
  float const budget = std::max(0.0F, walk.crowd_step_budget);
  if (crowd_step > budget && crowd_step > 1.0e-6F) {
    crowd_step_x *= budget / crowd_step;
    crowd_step_z *= budget / crowd_step;
  }
  soldier.crowd_offset_x = previous.crowd_offset_x + crowd_step_x;
  soldier.crowd_offset_z = previous.crowd_offset_z + crowd_step_z;
  float const crowd_offset =
      Game::Systems::planar_length(soldier.crowd_offset_x, soldier.crowd_offset_z);
  float const crowd_limit = walk.spacing * k_crowd_offset_max_spacing;
  if (crowd_offset > crowd_limit && crowd_offset > 0.0001F) {
    soldier.crowd_offset_x *= crowd_limit / crowd_offset;
    soldier.crowd_offset_z *= crowd_limit / crowd_offset;
  }
}

auto prop_clearance_of(const SlotWalk& walk) -> float {
  return std::max(walk.body_radius, k_min_prop_clearance);
}

struct Blockage {
  const SolidBody* body{nullptr};
  float fraction{1.0F};
};

auto first_blockage(const std::vector<SolidBody>& bodies,
                    float from_x,
                    float from_z,
                    float to_x,
                    float to_z) -> Blockage {
  Blockage first;
  float const low_x = std::min(from_x, to_x);
  float const high_x = std::max(from_x, to_x);
  float const low_z = std::min(from_z, to_z);
  float const high_z = std::max(from_z, to_z);
  for (const auto& body : bodies) {
    if (high_x <= body.min_x || low_x >= body.max_x || high_z <= body.min_z ||
        low_z >= body.max_z) {
      continue;
    }
    if (from_x > body.min_x && from_x < body.max_x && from_z > body.min_z &&
        from_z < body.max_z) {
      continue;
    }
    float const center_x = (body.min_x + body.max_x) * 0.5F;
    float const center_z = (body.min_z + body.max_z) * 0.5F;
    auto const entry = segment_box_entry({from_x - center_x, from_z - center_z},
                                         {to_x - center_x, to_z - center_z},
                                         (body.max_x - body.min_x) * 0.5F,
                                         (body.max_z - body.min_z) * 0.5F);
    if (entry.has_value() && *entry < first.fraction) {
      first = {&body, *entry};
    }
  }
  return first;
}

auto clear_fraction(const std::vector<SolidBody>& bodies,
                    float from_x,
                    float from_z,
                    float to_x,
                    float to_z) -> float {
  return first_blockage(bodies, from_x, from_z, to_x, to_z).fraction;
}

auto way_round_buildings(const SlotWalk& walk,
                         const Soldier& soldier,
                         const QVector3D& destination) -> std::optional<QVector3D> {
  if (walk.solid_bodies == nullptr || walk.solid_bodies->empty()) {
    return std::nullopt;
  }
  auto const& bodies = *walk.solid_bodies;
  auto const blockage = first_blockage(
      bodies, soldier.world_x, soldier.world_z, destination.x(), destination.z());
  if (blockage.body == nullptr) {
    return std::nullopt;
  }
  auto const& body = *blockage.body;
  float const center_x = (body.min_x + body.max_x) * 0.5F;
  float const center_z = (body.min_z + body.max_z) * 0.5F;
  auto const usable = [&](PlanarPoint corner) {
    float const x = center_x + corner.x;
    float const z = center_z + corner.z;
    for (const auto& other : bodies) {
      if (x > other.min_x && x < other.max_x && z > other.min_z && z < other.max_z) {
        return false;
      }
    }
    return clear_fraction(bodies, soldier.world_x, soldier.world_z, x, z) >= 1.0F;
  };
  auto const corner =
      box_detour_corner({soldier.world_x - center_x, soldier.world_z - center_z},
                        {destination.x() - center_x, destination.z() - center_z},
                        (body.max_x - body.min_x) * 0.5F,
                        (body.max_z - body.min_z) * 0.5F,
                        k_building_corner_margin,
                        usable);
  if (!corner.has_value()) {
    return std::nullopt;
  }
  return QVector3D(center_x + corner->x, destination.y(), center_z + corner->z);
}

void keep_out_of_buildings(const SlotWalk& walk, QVector3D& destination) {
  if (walk.solid_bodies == nullptr || walk.solid_bodies->empty()) {
    return;
  }
  // Contact slots can lie inside a long wall. Follow its near face while
  // the unit advances instead of committing to a distant corner for that slot.
  if (walk.closed_with_target && std::none_of(walk.solid_bodies->begin(),
                                              walk.solid_bodies->end(),
                                              [&](const SolidBody& b) {
                                                return destination.x() > b.min_x &&
                                                       destination.x() < b.max_x &&
                                                       destination.z() > b.min_z &&
                                                       destination.z() < b.max_z;
                                              })) {
    return;
  }
  float const from_x = walk.actor.position.x;
  float const from_z = walk.actor.position.z;
  float const dx = destination.x() - from_x;
  float const dz = destination.z() - from_z;
  float const distance = Game::Systems::planar_length(dx, dz);
  if (distance < 1.0e-3F) {
    return;
  }
  float const probe = distance / k_building_shy_share + k_building_standoff;
  float const fraction = clear_fraction(*walk.solid_bodies,
                                        from_x,
                                        from_z,
                                        from_x + dx / distance * probe,
                                        from_z + dz / distance * probe);
  if (fraction >= 1.0F) {
    return;
  }
  float const room = std::max(0.0F, fraction * probe - k_building_standoff);
  float const open = room * k_building_shy_share;
  if (distance <= open) {
    return;
  }
  float const band = room - open;
  float const squeezed =
      band > 1.0e-3F ? open + band * (1.0F - std::exp(-(distance - open) / band))
                     : room;
  destination.setX(from_x + dx / distance * squeezed);
  destination.setZ(from_z + dz / distance * squeezed);
}

auto clear_reach(const std::vector<SolidBody>& bodies,
                 float from_x,
                 float from_z,
                 float step_x,
                 float step_z) -> float {
  float const step = Game::Systems::planar_length(step_x, step_z);
  if (step < 1.0e-5F) {
    return 0.0F;
  }
  float const reach = step + k_building_step_skin;
  float const fraction = clear_fraction(bodies,
                                        from_x,
                                        from_z,
                                        from_x + step_x / step * reach,
                                        from_z + step_z / step * reach);
  return fraction >= 1.0F ? step
                          : std::max(0.0F, fraction * reach - k_building_step_skin);
}

auto stop_step_at_buildings(const SlotWalk& walk,
                            const Soldier& soldier,
                            float& step_x,
                            float& step_z) -> bool {
  float const step = Game::Systems::planar_length(step_x, step_z);
  if (walk.solid_bodies == nullptr || walk.solid_bodies->empty() || step < 1.0e-5F) {
    return false;
  }
  auto const& bodies = *walk.solid_bodies;
  float const allowed =
      clear_reach(bodies, soldier.world_x, soldier.world_z, step_x, step_z);
  if (allowed >= step) {
    return false;
  }
  float const held_x = step_x * allowed / step;
  float const held_z = step_z * allowed / step;
  float const rest_x = step_x - held_x;
  float const rest_z = step_z - held_z;
  float const at_x = soldier.world_x + held_x;
  float const at_z = soldier.world_z + held_z;
  float const along_x = clear_reach(bodies, at_x, at_z, rest_x, 0.0F);
  float const along_z = clear_reach(bodies, at_x, at_z, 0.0F, rest_z);
  step_x = held_x;
  step_z = held_z;
  if (along_x >= along_z && along_x > 0.0F) {
    step_x += std::copysign(along_x, rest_x);
  } else if (along_z > 0.0F) {
    step_z += std::copysign(along_z, rest_z);
  }
  return true;
}

void reserve_slot(const SlotWalk& walk,
                  const Soldier* previous,
                  const Pathfinding* pathfinder,
                  QVector3D& goal) {
  if (walk.reserved_destinations == nullptr || walk.worker || walk.mounted) {
    return;
  }
  auto& reserved = *walk.reserved_destinations;
  float const taken =
      std::max(0.28F, std::min(walk.spacing * 0.5F, walk.body_radius * 1.25F));
  auto available = [&](const QVector3D& p, float gap) {
    if ((pathfinder && !terrain_walkable_at(*pathfinder, p.x(), p.z())) ||
        (walk.props && walk.props->overlaps(p.x(), p.z(), prop_clearance_of(walk)))) {
      return false;
    }
    if (walk.rigid_bodies != nullptr) {
      QVector3D const at(p.x(), walk.actor.position.y, p.z());
      if (Game::Systems::depenetrate_rigid_bodies(
              *walk.rigid_bodies, at, prop_clearance_of(walk)) != at) {
        return false;
      }
    }
    if (walk.solid_bodies &&
        std::any_of(walk.solid_bodies->begin(),
                    walk.solid_bodies->end(),
                    [&](const SolidBody& b) {
                      return p.x() > b.min_x - k_building_standoff &&
                             p.x() < b.max_x + k_building_standoff &&
                             p.z() > b.min_z - k_building_standoff &&
                             p.z() < b.max_z + k_building_standoff;
                    })) {
      return false;
    }
    return std::none_of(reserved.begin(), reserved.end(), [&](const QVector3D& other) {
      return (other - p).lengthSquared() < gap * gap;
    });
  };
  if (!available(goal, taken)) {
    // A company standing still keeps the places it found. Searching again each
    // tick let one man's choice unseat the next man's.
    bool const company_at_rest =
        previous != nullptr && previous->goal_valid &&
        walk.formation.motion_root_valid &&
        Game::Systems::planar_length(
            walk.actor.position.x - walk.formation.motion_root_x,
            walk.actor.position.z - walk.formation.motion_root_z) < 1.0e-3F &&
        std::abs(signed_yaw_delta(walk.formation.motion_root_yaw,
                                  walk.actor.rotation.y)) < 0.05F;
    if (company_at_rest) {
      QVector3D const kept(previous->goal_x, goal.y(), previous->goal_z);
      if ((kept - goal).length() <= 8.5F * taken && available(kept, taken)) {
        goal = kept;
        reserved.push_back(goal);
        return;
      }
    }
    // Prefer the approach side on equal rings, so an already settled soldier
    // keeps his place as the squad turns beside a tree or cliff.
    QVector3D const from(
        previous && previous->world_motion_valid ? previous->world_x
                                                 : walk.actor.position.x,
        goal.y(),
        previous && previous->world_motion_valid ? previous->world_z
                                                 : walk.actor.position.z);
    for (int ring = 1; ring <= 8; ++ring) {
      std::optional<QVector3D> best;
      for (int sample = 0; sample < 12; ++sample) {
        float const angle = sample * (std::numbers::pi_v<float> / 6.0F);
        QVector3D const candidate =
            goal +
            QVector3D(std::cos(angle), 0, std::sin(angle)) * (ring * taken * 1.02F);
        if ((!best ||
             (candidate - from).lengthSquared() < (*best - from).lengthSquared()) &&
            available(candidate, taken) &&
            (!pathfinder ||
             pathfinder->is_world_position_walkable(candidate, walk.passability))) {
          best = candidate;
        }
      }
      if (best) {
        goal = *best;
        break;
      }
    }
  }
  reserved.push_back(goal);
}

auto worker_waypoint(const SlotWalk& walk,
                     const Soldier& soldier,
                     QVector3D destination,
                     Pathfinding& pathfinder,
                     bool& held_short) -> QVector3D {
  QVector3D const from(soldier.world_x, walk.actor.position.y, soldier.world_z);
  if (!pathfinder.is_world_position_walkable(from, walk.passability) ||
      pathfinder.is_world_segment_walkable(from, destination, walk.passability)) {
    return destination;
  }
  auto const start = pathfinder.world_to_grid(from.x(), from.z());
  auto goal = pathfinder.world_to_grid(destination.x(), destination.z());
  if (!pathfinder.is_world_position_walkable(destination, walk.passability)) {
    auto const reachable =
        pathfinder.find_nearest_connected_point(goal, start, 3, walk.passability);
    if (!reachable.has_value()) {
      return destination;
    }
    goal = *reachable;
    destination = pathfinder.path_waypoint_world_position(goal);
    held_short = Game::Systems::planar_length(destination.x() - from.x(),
                                              destination.z() - from.z()) <
                 k_slot_settle_distance;
  }
  if (Game::Systems::planar_length(destination.x() - from.x(),
                                   destination.z() - from.z()) <= 0.2F) {
    return destination;
  }
  auto const route = pathfinder.find_path(start, goal, walk.passability);
  for (auto it = route.rbegin(); it != route.rend(); ++it) {
    auto const point = pathfinder.path_waypoint_world_position(*it);
    if ((point - from).lengthSquared() > 0.04F &&
        pathfinder.is_world_segment_walkable(from, point, walk.passability)) {
      return point;
    }
  }
  return destination;
}

// Where one soldier's body fits. Slot choice and the way back to a slot ask
// the same questions the step constraints enforce, so a planned leg is one he
// can actually walk.
struct FreeSpace {
  const SlotWalk& walk;
  const Pathfinding* grid;
  const Game::Map::WorldPropClearanceIndex& props;
  float clearance;

  [[nodiscard]] auto segment(const QVector3D& a, const QVector3D& b) const -> bool {
    if (walk.solid_bodies != nullptr &&
        clear_fraction(*walk.solid_bodies, a.x(), a.z(), b.x(), b.z()) < 1.0F) {
      return false;
    }
    if (walk.rigid_bodies != nullptr) {
      float const height = walk.actor.position.y;
      if (Game::Systems::rigid_body_clear_fraction(
              *walk.rigid_bodies,
              QVector3D(a.x(), height, a.z()),
              QVector3D(b.x(), height, b.z()),
              std::max(0.05F, clearance - k_rigid_route_slack)) < 1.0F) {
        return false;
      }
    }
    if (!walk.position_is_authored && grid != nullptr &&
        grid->is_world_position_walkable(a, walk.passability) &&
        !grid->is_world_segment_walkable(a, b, walk.passability)) {
      return false;
    }
    int const samples = std::max(
        1, static_cast<int>(std::ceil((b - a).length() / k_route_sample_spacing)));
    float depth = props.overlap_depth(a.x(), a.z(), clearance);
    for (int i = 1; i <= samples; ++i) {
      auto const p =
          a + (b - a) * (static_cast<float>(i) / static_cast<float>(samples));
      float const next = props.overlap_depth(p.x(), p.z(), clearance);
      if ((grid != nullptr && !terrain_walkable_at(*grid, p.x(), p.z())) ||
          next > depth + 0.0001F) {
        return false;
      }
      depth = next;
    }
    return true;
  }
};

struct LocalRoute {
  std::optional<QVector3D> waypoint;
  bool reaches{false};
};

// The navigation grid represents whole units. A cut-off soldier's next leg is
// searched at his own radius in the spaces between props, carts and walls:
// the farthest point he can walk straight to on the way to `destination`, or,
// when nothing nearby connects, his nearest approach to it.
auto local_route(const FreeSpace& space,
                 const QVector3D& origin,
                 QVector3D destination) -> LocalRoute {
  constexpr int width = k_route_radius * 2 + 1;
  constexpr int start = k_route_radius * width + k_route_radius;
  const QVector3D from(origin.x(), 0.0F, origin.z());
  destination.setY(0.0F);
  auto const toward = destination - from;
  if (toward.length() > k_route_cell * k_route_radius) {
    destination = from + toward.normalized() * (k_route_cell * k_route_radius);
  }
  if (space.segment(from, destination)) {
    return {destination, true};
  }
  auto position = [&](int index) {
    return index == start
               ? from
               : QVector3D((std::round(from.x() / k_route_cell) +
                            static_cast<float>(index % width - k_route_radius)) *
                               k_route_cell,
                           0.0F,
                           (std::round(from.z() / k_route_cell) +
                            static_cast<float>(index / width - k_route_radius)) *
                               k_route_cell);
  };
  std::array<int, width * width> parent;
  parent.fill(-1);
  parent[start] = start;
  using Entry = std::pair<float, int>;
  std::priority_queue<Entry, std::vector<Entry>, std::greater<>> open;
  open.emplace(0.0F, start);
  std::array<float, width * width> cost{};
  int best = start;
  bool reaches = false;
  while (!open.empty()) {
    int const current = open.top().second;
    open.pop();
    auto const point = position(current);
    if ((point - destination).lengthSquared() <
        (position(best) - destination).lengthSquared()) {
      best = current;
    }
    if (current != start && space.segment(point, destination)) {
      best = current;
      reaches = true;
      break;
    }
    for (int dz = -1; dz <= 1; ++dz) {
      for (int dx = -1; dx <= 1; ++dx) {
        int const x = current % width + dx;
        int const z = current / width + dz;
        if (x < 0 || z < 0 || x >= width || z >= width) {
          continue;
        }
        int const next = z * width + x;
        if (parent[next] >= 0) {
          continue;
        }
        auto const candidate = position(next);
        if (!space.segment(point, candidate)) {
          continue;
        }
        parent[next] = current;
        cost[next] = cost[current] + (candidate - point).length();
        open.emplace(cost[next] + (candidate - destination).length(), next);
      }
    }
  }
  while (best != start && !space.segment(from, position(best))) {
    best = parent[best];
  }
  if (best == start) {
    return {};
  }
  return {position(best), reaches};
}

// A point a few metres along the unit-scale path from the soldier to his slot,
// for when the way back is longer than his own search reaches.
auto nav_lookahead(const SlotWalk& walk,
                   const QVector3D& from,
                   const QVector3D& slot,
                   Pathfinding& grid) -> std::optional<QVector3D> {
  QVector3D const actor(
      walk.actor.position.x, walk.actor.position.y, walk.actor.position.z);
  QVector3D const goal_world =
      grid.is_world_position_walkable(slot, walk.passability) ? slot : actor;
  auto const start = grid.world_to_grid(from.x(), from.z());
  auto const goal = grid.world_to_grid(goal_world.x(), goal_world.z());
  if (start.x == goal.x && start.y == goal.y) {
    return std::nullopt;
  }
  auto const route = grid.find_path(start, goal, walk.passability);
  if (route.size() < 2U) {
    return std::nullopt;
  }
  QVector3D last = from;
  float travelled = 0.0F;
  for (auto const& cell : route) {
    auto const point = grid.path_waypoint_world_position(cell);
    travelled +=
        Game::Systems::planar_length(point.x() - last.x(), point.z() - last.z());
    last = point;
    if (travelled >= k_route_nav_lookahead) {
      break;
    }
  }
  return last;
}

struct RouteLeg {
  QVector3D waypoint;
  float hold{0.0F};
  bool direct{false};
  float from_x{0.0F};
  float from_z{0.0F};
  bool forced{false};
};

// One decision at a time: a cut-off soldier keeps the leg he chose until he
// has walked it or its time is up, and one who found no way stands and waits
// before looking again. Deciding afresh every tick let two answers alternate
// and left him twitching on the spot.
auto follow_route(const SlotWalk& walk,
                  const Soldier& previous,
                  const Soldier& soldier,
                  const QVector3D& slot,
                  float dt,
                  Pathfinding* grid,
                  const Game::Map::WorldPropClearanceIndex& props) -> RouteLeg {
  QVector3D const from(soldier.world_x, walk.actor.position.y, soldier.world_z);
  auto const wait = [&](float hold) {
    return RouteLeg{from, hold, false, previous.route_from_x, previous.route_from_z};
  };
  if (previous.route_hold > 0.0F) {
    QVector3D const committed(previous.route_x, from.y(), previous.route_z);
    float const left = previous.route_hold - dt;
    if (left > 0.0F && Game::Systems::planar_length(committed.x() - from.x(),
                                                    committed.z() - from.z()) >
                           k_route_arrive_distance) {
      return {committed,
              left,
              false,
              previous.route_from_x,
              previous.route_from_z,
              previous.route_forced};
    }
  } else if (previous.route_hold < 0.0F) {
    float const left = std::min(0.0F, previous.route_hold + dt);
    if (left < 0.0F) {
      return wait(left);
    }
  }
  FreeSpace const space{walk, grid, props, prop_clearance_of(walk)};
  bool const beyond_reach =
      Game::Systems::planar_length(slot.x() - from.x(), slot.z() - from.z()) >
      k_route_cell * static_cast<float>(k_route_radius);
  auto const ahead = grid != nullptr && beyond_reach
                         ? nav_lookahead(walk, from, slot, *grid)
                         : std::nullopt;
  // Far from the slot the unit-scale path says which way round; the search at
  // the soldier's own size then finds the leg he can walk towards it.
  auto leg = local_route(space, from, ahead.value_or(slot));
  if (!ahead.has_value() && leg.reaches && leg.waypoint.has_value() &&
      Game::Systems::planar_length(leg.waypoint->x() - slot.x(),
                                   leg.waypoint->z() - slot.z()) < 1.0e-3F) {
    return {slot, 0.0F, true, from.x(), from.z()};
  }
  if (!leg.reaches && !beyond_reach && grid != nullptr) {
    if (auto const round = nav_lookahead(walk, from, slot, *grid)) {
      auto const longer = local_route(space, from, *round);
      if (longer.waypoint.has_value()) {
        leg = longer;
      }
    }
  }
  bool const no_leg =
      !leg.waypoint.has_value() ||
      Game::Systems::planar_length(leg.waypoint->x() - from.x(),
                                   leg.waypoint->z() - from.z()) < 0.05F;
  bool const doubles_back =
      !no_leg && !leg.reaches && (previous.route_hold != 0.0F) &&
      Game::Systems::planar_length(leg.waypoint->x() - previous.route_from_x,
                                   leg.waypoint->z() - previous.route_from_z) <
          k_route_cell;
  if (no_leg || doubles_back) {
    // He has looked for his own way long enough. The company itself walked
    // out of here, so its road exists: he takes that, past whatever stands in
    // one man's way, rather than stand behind a tree for the rest of the
    // battle. Hills and walls still stop him.
    if (grid != nullptr && previous.stranded_seconds >= k_route_force_after_seconds) {
      auto const road =
          ahead.has_value() ? ahead : nav_lookahead(walk, from, slot, *grid);
      QVector3D const target = road.value_or(
          QVector3D(walk.actor.position.x, from.y(), walk.actor.position.z));
      if (Game::Systems::planar_length(target.x() - from.x(), target.z() - from.z()) >
          0.05F) {
        return {QVector3D(target.x(), from.y(), target.z()),
                k_route_commit_seconds,
                false,
                from.x(),
                from.z(),
                true};
      }
    }
    return wait(-k_route_retry_seconds);
  }
  return {QVector3D(leg.waypoint->x(), from.y(), leg.waypoint->z()),
          k_route_commit_seconds,
          false,
          from.x(),
          from.z()};
}

// A slot is re-placed every tick -- stepped aside for a tree, drawn back from a
// hill edge, moved off a neighbour's ground -- and any of those can change its
// mind between two ticks. The goal a soldier walks to is last tick's goal,
// carried along with the unit, and moved towards the new answer no faster than
// he can walk.
void steady_goal(const SlotWalk& walk,
                 const Soldier& previous,
                 const WalkTiming& timing,
                 QVector3D& destination) {
  if (walk.worker || !previous.goal_valid || timing.dt <= 0.0F ||
      !walk.formation.motion_root_valid) {
    return;
  }
  float const turned =
      signed_yaw_delta(walk.formation.motion_root_yaw, walk.actor.rotation.y);
  if (std::abs(turned) > k_goal_reface_degrees) {
    return;
  }
  Engine::Core::TransformComponent before = walk.actor;
  before.position.x = walk.formation.motion_root_x;
  before.position.z = walk.formation.motion_root_z;
  before.rotation.y = walk.formation.motion_root_yaw;
  auto const held = world_to_local(before, previous.goal_x, previous.goal_z);
  auto const carried = local_to_world(walk.actor, held.first, held.second);
  float const dx = destination.x() - carried.x();
  float const dz = destination.z() - carried.z();
  float const jump = Game::Systems::planar_length(dx, dz);
  float const reach = std::max(k_goal_slew_floor, timing.max_speed) * timing.dt;
  if (jump > reach) {
    destination.setX(carried.x() + dx / jump * reach);
    destination.setZ(carried.z() + dz / jump * reach);
  }
}

auto aim_at_slot(const SlotWalk& walk,
                 const Soldier& previous,
                 const Soldier& soldier,
                 QVector3D destination,
                 const WalkTiming& timing,
                 Pathfinding* pathfinder,
                 const Game::Map::WorldPropClearanceIndex& props) -> SlotAim {
  destination.setX(destination.x() + soldier.crowd_offset_x);
  destination.setZ(destination.z() + soldier.crowd_offset_z);
  QVector3D const slot_destination = destination;
  if (!walk.worker && timing.dt > 0.0F) {
    float const turn_rate =
        signed_yaw_delta(walk.formation.motion_root_yaw, walk.actor.rotation.y) *
        std::numbers::pi_v<float> / 180.0F / timing.dt;
    float const march_x =
        (walk.actor.position.x - walk.formation.motion_root_x) / timing.dt +
        turn_rate * (destination.z() - walk.actor.position.z);
    float const march_z =
        (walk.actor.position.z - walk.formation.motion_root_z) / timing.dt -
        turn_rate * (destination.x() - walk.actor.position.x);
    float const march = Game::Systems::planar_length(march_x, march_z);
    if (march > k_side_step_min_speed) {
      auto const shift = props.side_step(destination.x(),
                                         destination.z(),
                                         march_x,
                                         march_z,
                                         prop_clearance_of(walk),
                                         k_side_step_lookahead);
      float const commit = std::min(1.0F, march / k_side_step_full_speed);
      destination.setX(destination.x() + shift.x * commit);
      destination.setZ(destination.z() + shift.z * commit);
    }
  }
  {
    float x = destination.x();
    float z = destination.z();
    if (props.push_out(x, z, prop_clearance_of(walk))) {
      destination.setX(x);
      destination.setZ(z);
    }
  }
  if (pathfinder != nullptr) {
    pull_onto_terrain(
        *pathfinder, walk.actor.position.x, walk.actor.position.z, destination);
  }
  keep_out_of_buildings(walk, destination);
  if (walk.rigid_bodies != nullptr) {
    QVector3D const at(destination.x(), walk.actor.position.y, destination.z());
    auto const outside = Game::Systems::depenetrate_rigid_bodies(
        *walk.rigid_bodies, at, prop_clearance_of(walk) + k_rigid_route_slack);
    if (outside != at && (pathfinder == nullptr ||
                          terrain_walkable_at(*pathfinder, outside.x(), outside.z()))) {
      destination.setX(outside.x());
      destination.setZ(outside.z());
    }
  }

  reserve_slot(walk, &previous, pathfinder, destination);
  steady_goal(walk, previous, timing, destination);
  auto const final_slot = destination;
  SlotAim aim;
  aim.goal_x = final_slot.x();
  aim.goal_z = final_slot.z();
  aim.obstructed = destination != slot_destination || previous.relocation_blocked;
  aim.slot_distance = Game::Systems::planar_length(destination.x() - soldier.world_x,
                                                   destination.z() - soldier.world_z);
  // A wall between a man and his slot is first stepped round at its corner,
  // which hugs the wall's end. The wider search for a way back is for the man
  // that leaves held up.
  bool const cut_off =
      !walk.worker && previous.stranded_seconds >= k_route_around_after_seconds;
  if (walk.worker && pathfinder != nullptr) {
    bool held_short = false;
    auto const waypoint =
        worker_waypoint(walk, soldier, destination, *pathfinder, held_short);
    aim.held_short = held_short;
    aim.obstructed = aim.obstructed || waypoint != destination;
    destination = waypoint;
  }
  if (cut_off) {
    auto const leg =
        follow_route(walk, previous, soldier, final_slot, timing.dt, pathfinder, props);
    aim.route_x = leg.waypoint.x();
    aim.route_z = leg.waypoint.z();
    aim.route_hold = leg.hold;
    aim.route_from_x = leg.from_x;
    aim.route_from_z = leg.from_z;
    aim.route_forced = leg.forced;
    if (!leg.direct) {
      destination = QVector3D(leg.waypoint.x(), destination.y(), leg.waypoint.z());
      aim.routed = true;
      aim.obstructed = true;
    }
  }
  if (!walk.worker && !aim.routed) {
    if (auto const corner = way_round_buildings(walk, soldier, destination)) {
      destination = *corner;
      aim.obstructed = true;
      aim.detoured = true;
    }
    if (auto const corner = props.way_round(soldier.world_x,
                                            soldier.world_z,
                                            destination.x(),
                                            destination.z(),
                                            prop_clearance_of(walk))) {
      destination.setX(corner->x);
      destination.setZ(corner->z);
      aim.obstructed = true;
      aim.detoured = true;
    }
  }
  aim.detoured = aim.detoured || aim.routed;
  aim.heading_change =
      signed_yaw_delta(walk.formation.motion_root_yaw, walk.actor.rotation.y);
  float const dt = timing.dt;
  aim.target_x = destination.x() - walk.actor.position.x;
  aim.target_z = destination.z() - walk.actor.position.z;
  float const heading_rate =
      dt > 0.0F ? aim.heading_change * std::numbers::pi_v<float> / 180.0F / dt : 0.0F;
  aim.slot_velocity_x =
      dt > 0.0F ? (walk.actor.position.x - walk.formation.motion_root_x) / dt +
                      heading_rate * aim.target_z
                : 0.0F;
  aim.slot_velocity_z =
      dt > 0.0F ? (walk.actor.position.z - walk.formation.motion_root_z) / dt -
                      heading_rate * aim.target_x
                : 0.0F;
  if (walk.walking_to_work_posts || aim.detoured) {
    aim.heading_change = 0.0F;
    aim.slot_velocity_x = 0.0F;
    aim.slot_velocity_z = 0.0F;
  }
  aim.dx = destination.x() - soldier.world_x;
  aim.dz = destination.z() - soldier.world_z;
  aim.distance = Game::Systems::planar_length(aim.dx, aim.dz);
  aim.destination = destination;
  return aim;
}

void begin_turn_response(const SlotWalk& walk,
                         Soldier& soldier,
                         const SlotAim& aim,
                         const WalkTiming& timing) {
  if (std::abs(aim.heading_change) > 0.05F && !soldier.turning) {
    float const rear_rank =
        walk.rows > 1 ? static_cast<float>(std::max(0, walk.rows - 1 - soldier.row)) /
                            static_cast<float>(walk.rows - 1)
                      : 0.0F;
    soldier.turn_response_remaining =
        walk.engaged ? 0.0F : 0.035F + timing.variation * 0.14F + rear_rank * 0.20F;
    soldier.turning = true;
  }
  soldier.turn_response_remaining =
      std::max(0.0F, soldier.turn_response_remaining - timing.dt);
}

auto catch_direction(const SlotWalk& walk,
                     const Soldier& soldier,
                     const SlotAim& aim,
                     float personal_space) -> CatchDirection {
  CatchDirection catching;
  catching.x = aim.distance > 0.0001F ? aim.dx / aim.distance : 0.0F;
  catching.z = aim.distance > 0.0001F ? aim.dz / aim.distance : 0.0F;

  float const radial_x = soldier.world_x - walk.actor.position.x;
  float const radial_z = soldier.world_z - walk.actor.position.z;
  float const radius = Game::Systems::planar_length(radial_x, radial_z);
  float const target_radius = Game::Systems::planar_length(aim.target_x, aim.target_z);
  if (!walk.engaged && std::abs(aim.heading_change) > 0.05F && radius > 0.5F &&
      target_radius > 0.5F) {
    float const angle = std::atan2(radial_z * aim.target_x - radial_x * aim.target_z,
                                   radial_x * aim.target_x + radial_z * aim.target_z);
    float const bend = std::clamp((std::abs(angle) - 0.20F) / 0.70F, 0.0F, 1.0F);
    float const sign = angle < 0.0F ? -1.0F : 1.0F;
    float const radial_correction =
        std::clamp((target_radius - radius) / radius, -0.4F, 0.4F);
    catching.x += (sign * radial_z / radius + radial_x / radius * radial_correction -
                   catching.x) *
                  bend;
    catching.z += (-sign * radial_x / radius + radial_z / radius * radial_correction -
                   catching.z) *
                  bend;
  }

  float lateral_bias = 0.0F;
  float const personal_space_sq_clear =
      personal_space * personal_space * k_squared_distance_clear_margin;
  for (const auto& neighbor : walk.neighbors) {
    if (!neighbor.alive || !neighbor.world_motion_valid ||
        neighbor.slot_index == soldier.slot_index) {
      continue;
    }
    float const away_x = soldier.world_x - neighbor.world_x;
    float const away_z = soldier.world_z - neighbor.world_z;
    if ((away_x * away_x) + (away_z * away_z) >= personal_space_sq_clear) {
      continue;
    }
    float const separation = Game::Systems::planar_length(away_x, away_z);
    if (separation > 0.001F && separation < personal_space) {
      // Steer across the path. A neighbour ahead must never cancel or reverse
      // the velocity towards this soldier's own slot.
      float const lateral = (-aim.dz * away_x + aim.dx * away_z) /
                            std::max(0.001F, aim.distance * separation);
      float const side =
          std::abs(lateral) > 0.05F
              ? lateral
              : (soldier.slot_index < neighbor.slot_index ? -0.05F : 0.05F);
      lateral_bias += side * (1.0F - separation / personal_space);
    }
  }
  float const lean = std::clamp(lateral_bias, -0.45F, 0.45F);
  float const forward_x = catching.x;
  catching.x -= catching.z * lean;
  catching.z += forward_x * lean;
  float const catch_length = Game::Systems::planar_length(catching.x, catching.z);
  if (catch_length > 0.0001F) {
    catching.x /= catch_length;
    catching.z /= catch_length;
  }
  return catching;
}

auto plan_steering(const SlotWalk& walk,
                   const Soldier& soldier,
                   const SlotAim& aim,
                   const CatchDirection& catching,
                   const WalkTiming& timing) -> Steering {
  float const catch_up_cap =
      std::max(1.0F, walk.march_speed * 0.6F) * (0.94F + timing.variation * 0.12F);
  float const catch_up_speed = std::min(catch_up_cap, aim.distance * 4.0F);

  Steering steering;
  steering.desired_x = aim.slot_velocity_x + catching.x * catch_up_speed;
  steering.desired_z = aim.slot_velocity_z + catching.z * catch_up_speed;
  steering.desired_magnitude =
      Game::Systems::planar_length(steering.desired_x, steering.desired_z);
  if (steering.desired_magnitude > timing.max_speed &&
      steering.desired_magnitude > 0.0001F) {
    float const scale = timing.max_speed / steering.desired_magnitude;
    steering.desired_x *= scale;
    steering.desired_z *= scale;
    steering.desired_magnitude = timing.max_speed;
  }
  float const facing_speed =
      walk.worker && aim.distance > k_slot_settle_distance ? 0.01F : 0.25F;
  steering.travel_yaw = steering.desired_magnitude > facing_speed
                            ? std::atan2(steering.desired_x, steering.desired_z) *
                                  180.0F / std::numbers::pi_v<float>
                            : timing.desired_facing;
  steering.facing_target = !walk.engaged && steering.desired_magnitude > facing_speed
                               ? steering.travel_yaw
                               : timing.desired_facing;
  steering.responding = soldier.turn_response_remaining <= 0.0F;
  steering.acceleration_step = std::max(timing.max_speed, steering.desired_magnitude) /
                               (walk.mounted ? 0.45F : 0.28F) * timing.dt;
  return steering;
}

void steer_mounted(Soldier& soldier,
                   const SlotAim& aim,
                   const Steering& steering,
                   const WalkTiming& timing) {
  float const dt = timing.dt;
  if (steering.responding) {
    bool const slot_behind =
        steering.desired_magnitude > 0.25F &&
        std::abs(signed_yaw_delta(timing.desired_facing, steering.travel_yaw)) >
            k_mounted_slot_behind_degrees &&
        aim.distance < k_mounted_slot_behind_distance;
    float const heading_target =
        slot_behind ? timing.desired_facing : steering.facing_target;
    float const ground_speed = Game::Systems::planar_length(soldier.world_velocity_x,
                                                            soldier.world_velocity_z);
    float const arc_rate =
        ground_speed / k_mounted_turn_radius * 180.0F / std::numbers::pi_v<float>;
    float const turn_rate = std::min(k_mounted_turn_cap_degrees,
                                     std::max(k_mounted_pivot_degrees, arc_rate)) *
                            (0.85F + timing.variation * 0.30F);
    soldier.world_yaw =
        turn_yaw_toward(soldier.world_yaw, heading_target, turn_rate * dt);
  }
  float const yaw_radians = soldier.world_yaw * std::numbers::pi_v<float> / 180.0F;
  float const forward_x = std::sin(yaw_radians);
  float const forward_z = std::cos(yaw_radians);
  float const side_x = forward_z;
  float const side_z = -forward_x;
  float forward_speed = std::max(0.0F,
                                 soldier.world_velocity_x * forward_x +
                                     soldier.world_velocity_z * forward_z);
  float side_speed =
      soldier.world_velocity_x * side_x + soldier.world_velocity_z * side_z;
  float const wanted_forward =
      steering.responding
          ? std::max(0.0F,
                     steering.desired_x * forward_x + steering.desired_z * forward_z)
          : forward_speed;
  float const wanted_side =
      steering.responding
          ? std::clamp(steering.desired_x * side_x + steering.desired_z * side_z,
                       -k_mounted_sidestep_speed,
                       k_mounted_sidestep_speed)
          : std::clamp(side_speed, -k_mounted_sidestep_speed, k_mounted_sidestep_speed);
  forward_speed += std::clamp(wanted_forward - forward_speed,
                              -steering.acceleration_step,
                              steering.acceleration_step);
  side_speed += std::clamp(wanted_side - side_speed,
                           -steering.acceleration_step,
                           steering.acceleration_step);
  soldier.world_velocity_x = forward_x * forward_speed + side_x * side_speed;
  soldier.world_velocity_z = forward_z * forward_speed + side_z * side_speed;
}

void steer_on_foot(const SlotWalk& walk,
                   Soldier& soldier,
                   Steering steering,
                   const WalkTiming& timing) {
  if (steering.responding) {
    // He turns fast to a new heading and eases onto it. At one fixed rate the
    // last degree was taken at full speed, so a heading that wavered by a
    // degree or two had him twitching after it every tick.
    float const off =
        std::abs(signed_yaw_delta(soldier.world_yaw, steering.facing_target));
    float const rate =
        std::min((walk.mounted ? 125.0F : 185.0F) * (0.85F + timing.variation * 0.30F),
                 std::max(k_facing_ease_floor, off * k_facing_ease_gain));
    soldier.world_yaw =
        turn_yaw_toward(soldier.world_yaw, steering.facing_target, rate * timing.dt);
  }
  float const alignment =
      std::cos(signed_yaw_delta(soldier.world_yaw, steering.travel_yaw) *
               std::numbers::pi_v<float> / 180.0F);
  float const mobility =
      walk.engaged ? 1.0F : std::clamp((alignment - 0.15F) / 0.85F, 0.0F, 1.0F);
  if (steering.responding) {
    steering.desired_x *= mobility;
    steering.desired_z *= mobility;
  } else {
    steering.desired_x = soldier.world_velocity_x;
    steering.desired_z = soldier.world_velocity_z;
  }
  float const velocity_dx = steering.desired_x - soldier.world_velocity_x;
  float const velocity_dz = steering.desired_z - soldier.world_velocity_z;
  float const velocity_change = Game::Systems::planar_length(velocity_dx, velocity_dz);
  float const velocity_blend =
      velocity_change > 0.0001F
          ? std::min(1.0F, steering.acceleration_step / velocity_change)
          : 1.0F;
  soldier.world_velocity_x += velocity_dx * velocity_blend;
  soldier.world_velocity_z += velocity_dz * velocity_blend;
}

auto plan_step(const SlotWalk& walk,
               const Soldier& soldier,
               const SlotAim& aim,
               const WalkTiming& timing) -> StepPlan {
  StepPlan plan;
  plan.x = soldier.world_velocity_x * timing.dt;
  plan.z = soldier.world_velocity_z * timing.dt;
  if (walk.position_is_authored) {
    plan.x = aim.dx;
    plan.z = aim.dz;
    float const pace = timing.max_speed * k_obstacle_catch_up_ratio * timing.dt;
    float const carried = aim.obstructed ? 0.0F : timing.root_travel;
    float const in_step = std::clamp((k_stranded_distance - aim.distance) /
                                         (k_stranded_distance - k_straggler_distance),
                                     0.0F,
                                     1.0F);
    float const catch_up_limit =
        std::max(carried, pace) + std::min(carried, pace) * in_step;
    if (aim.distance > catch_up_limit) {
      plan.x *= catch_up_limit / aim.distance;
      plan.z *= catch_up_limit / aim.distance;
    }
  } else if (!aim.detoured && walk.foreign_neighbors.empty() &&
             Game::Systems::planar_length(soldier.crowd_offset_x,
                                          soldier.crowd_offset_z) <
                 k_crowd_offset_settled &&
             aim.distance > 0.0001F && aim.distance < k_slot_settle_distance &&
             (!walk.mounted ||
              Game::Systems::planar_length(aim.slot_velocity_x, aim.slot_velocity_z) <
                  k_mounted_settle_slot_speed)) {
    plan.x = aim.dx;
    plan.z = aim.dz;
    float const settle_limit =
        (Game::Systems::planar_length(aim.slot_velocity_x, aim.slot_velocity_z) +
         timing.max_speed * k_obstacle_catch_up_ratio) *
        timing.dt;
    if (aim.distance > settle_limit) {
      plan.x *= settle_limit / aim.distance;
      plan.z *= settle_limit / aim.distance;
    } else {
      plan.settled = true;
    }
  }
  plan.wanted = Game::Systems::planar_length(plan.x, plan.z);
  return plan;
}

void constrain_step(const SlotWalk& walk,
                    Soldier& soldier,
                    StepPlan& plan,
                    const Pathfinding* pathfinder,
                    const Game::Map::WorldPropClearanceIndex& props,
                    const WalkTiming& timing) {
  if (!walk.position_is_authored && pathfinder != nullptr &&
      constrain_step_to_ground(
          *pathfinder,
          QVector3D(soldier.world_x, walk.actor.position.y, soldier.world_z),
          plan.x,
          plan.z,
          walk.passability)) {
    soldier.relocation_blocked = true;
  }
  if (pathfinder != nullptr &&
      constrain_step_to_terrain(
          *pathfinder, soldier.world_x, soldier.world_z, plan.x, plan.z)) {
    soldier.relocation_blocked = true;
  }
  float landing_x = soldier.world_x + plan.x;
  float landing_z = soldier.world_z + plan.z;
  if (props.push_out(landing_x, landing_z, prop_clearance_of(walk))) {
    float to_x = landing_x - soldier.world_x;
    float to_z = landing_z - soldier.world_z;
    float const reach = Game::Systems::planar_length(to_x, to_z);
    float const limit =
        std::max(Game::Systems::planar_length(plan.x, plan.z),
                 timing.max_speed * k_obstacle_catch_up_ratio * timing.dt);
    if (reach > limit && reach > 0.0001F) {
      to_x *= limit / reach;
      to_z *= limit / reach;
    }
    bool const onto_slope =
        pathfinder != nullptr && !terrain_walkable_at(*pathfinder,
                                                      soldier.world_x + to_x,
                                                      soldier.world_z + to_z);
    float const clearance = prop_clearance_of(walk);
    bool const deeper =
        props.overlap_depth(soldier.world_x + to_x, soldier.world_z + to_z, clearance) >
        props.overlap_depth(soldier.world_x, soldier.world_z, clearance) + 1.0e-4F;
    bool const hold = onto_slope || deeper;
    plan.x = hold ? 0.0F : to_x;
    plan.z = hold ? 0.0F : to_z;
    soldier.relocation_blocked = true;
  }
}

void land_step(const SlotWalk& walk,
               const Soldier& previous,
               Soldier& soldier,
               StepPlan& plan,
               const SlotAim& aim,
               Pathfinding* pathfinder,
               const Game::Map::WorldPropClearanceIndex& props,
               const WalkTiming& timing) {
  float const dt = timing.dt;
  bool const stopped_dead =
      plan.wanted > 1.0e-4F && Game::Systems::planar_length(plan.x, plan.z) < 1.0e-4F;
  bool const far_from_slot = aim.slot_distance > k_straggler_distance;
  bool const lost = aim.slot_distance > k_lost_distance;
  bool const stranded = (stopped_dead && far_from_slot) || lost;
  if (!walk.worker && dt > 0.0F && stranded && aim.distance > 1.0e-4F) {
    float const wanted =
        std::min(aim.distance, timing.max_speed * k_obstacle_catch_up_ratio * dt);
    float slip_x = aim.dx / aim.distance * wanted;
    float slip_z = aim.dz / aim.distance * wanted;
    if (pathfinder != nullptr) {
      constrain_step_to_terrain(
          *pathfinder, soldier.world_x, soldier.world_z, slip_x, slip_z);
    }

    float landing_x = soldier.world_x + slip_x;
    float landing_z = soldier.world_z + slip_z;
    if (props.push_out(landing_x, landing_z, prop_clearance_of(walk))) {
      slip_x = landing_x - soldier.world_x;
      slip_z = landing_z - soldier.world_z;
    }
    float const slip = Game::Systems::planar_length(slip_x, slip_z);
    if (slip > k_stranded_walk_progress * wanted) {
      float const scale = std::min(1.0F, wanted / slip);
      plan.x = slip_x * scale;
      plan.z = slip_z * scale;
    }
  }
  auto const walled_in = [&] {
    // Open ground his company cannot be reached from is a pocket in a slope.
    if (walk.worker || previous.stranded_seconds < k_pocket_after_seconds) {
      return false;
    }
    auto const here = pathfinder->world_to_grid(soldier.world_x, soldier.world_z);
    // Only a hillside walls a man in like that; walls and buildings are not
    // terrain, so a man shut out by a gate is never walked through it.
    int slope = 0;
    for (int dz = -2; dz <= 2; ++dz) {
      for (int dx = -2; dx <= 2; ++dx) {
        slope += pathfinder->is_terrain_walkable(here.x + dx, here.y + dz) ? 0 : 1;
      }
    }
    if (slope < k_pocket_slope_cells) {
      return false;
    }
    auto const company =
        pathfinder->world_to_grid(walk.actor.position.x, walk.actor.position.z);
    return terrain_walkable_at(
               *pathfinder, walk.actor.position.x, walk.actor.position.z) &&
           !pathfinder->can_reach(here, company, walk.passability);
  };
  if (pathfinder != nullptr && dt > 0.0F &&
      (!terrain_walkable_at(*pathfinder, soldier.world_x, soldier.world_z) ||
       walled_in())) {
    QVector3D ground = aim.destination;
    auto const here = pathfinder->world_to_grid(soldier.world_x, soldier.world_z);
    auto const company =
        pathfinder->world_to_grid(walk.actor.position.x, walk.actor.position.z);
    auto const standable = NavGrid::find_nearest_walkable_grid(here, 3);
    // The nearest open cell on a hillside can be a pocket the slope walls in:
    // led onto it, he would stand there for the rest of the battle. Only ground
    // his company can be reached from will do; otherwise he heads for the
    // company itself, down the slope he is already on.
    if (standable.has_value() &&
        pathfinder->can_reach(*standable, company, walk.passability)) {
      ground = pathfinder->grid_to_world(*standable);
    } else if (standable.has_value() ||
               !terrain_walkable_at(*pathfinder, ground.x(), ground.z())) {
      ground = QVector3D(walk.actor.position.x, 0.0F, walk.actor.position.z);
    }
    float const back_x = ground.x() - soldier.world_x;
    float const back_z = ground.z() - soldier.world_z;
    float const back = Game::Systems::planar_length(back_x, back_z);
    if (back > 1.0e-4F) {
      float const pace =
          std::min(back, timing.max_speed * k_obstacle_catch_up_ratio * dt);
      plan.x = back_x / back * pace;
      plan.z = back_z / back * pace;
    }
  }
  if (walk.worker) {

    float const step = Game::Systems::planar_length(plan.x, plan.z);
    float const budget = std::max(walk.march_speed, walk.squad_speed) *
                         (walk.walking_to_work_posts ? 1.0F : 1.2F) * dt;
    if (step > budget && step > 0.0001F) {
      plan.x *= budget / step;
      plan.z *= budget / step;
    }
  }
  if (stop_step_at_buildings(walk, soldier, plan.x, plan.z)) {
    soldier.relocation_blocked = true;
  }
  if (walk.rigid_body_world != nullptr) {
    const QVector3D from(soldier.world_x, walk.actor.position.y, soldier.world_z);
    const auto wanted = from + QVector3D(plan.x, 0.0F, plan.z);
    const auto safe = slide_along_rigid_bodies(
        walk.rigid_body_world, from, wanted, prop_clearance_of(walk));
    if (safe != wanted) {
      const bool standable =
          pathfinder == nullptr ||
          pathfinder->is_world_position_walkable(safe, walk.passability);
      plan.x = standable ? safe.x() - from.x() : 0.0F;
      plan.z = standable ? safe.z() - from.z() : 0.0F;
      plan.settled = false;
      soldier.relocation_blocked = true;
    }
  }
  // Every constraint has had its say: a soldier is held up when what is left of
  // the step no longer carries him towards where he was sent.
  float const progress = aim.distance > 1.0e-4F
                             ? (plan.x * aim.dx + plan.z * aim.dz) / aim.distance
                             : 0.0F;
  bool const stalled =
      plan.wanted > 1.0e-4F && progress < k_stranded_walk_progress * plan.wanted;
  bool const held_up = (stalled && soldier.relocation_blocked) || lost || aim.routed;
  if (dt > 0.0F) {
    soldier.stranded_seconds = !walk.worker && far_from_slot && held_up
                                   ? previous.stranded_seconds + dt
                                   : 0.0F;
  } else {
    soldier.stranded_seconds = previous.stranded_seconds;
  }
  soldier.world_x += plan.x;
  soldier.world_z += plan.z;
  if (dt > 0.0F) {
    soldier.world_velocity_x = plan.settled ? aim.slot_velocity_x : plan.x / dt;
    soldier.world_velocity_z = plan.settled ? aim.slot_velocity_z : plan.z / dt;
    if (walk.position_is_authored) {
      float const blend = std::min(1.0F, dt / k_authored_velocity_smoothing_seconds);
      soldier.world_velocity_x =
          previous.world_velocity_x +
          (soldier.world_velocity_x - previous.world_velocity_x) * blend;
      soldier.world_velocity_z =
          previous.world_velocity_z +
          (soldier.world_velocity_z - previous.world_velocity_z) * blend;
    }
    soldier.angular_speed =
        std::abs(signed_yaw_delta(previous.world_yaw, soldier.world_yaw)) / dt;
  }
}

void write_local_frame(const SlotWalk& walk,
                       const Soldier& previous,
                       Soldier& soldier) {
  auto const local = world_to_local(walk.actor, soldier.world_x, soldier.world_z);
  soldier.local_x = local.first;
  soldier.local_z = local.second;
  soldier.local_yaw = signed_yaw_delta(walk.actor.rotation.y, soldier.world_yaw);
  auto const previous_local =
      world_to_local(walk.actor, previous.world_x, previous.world_z);
  soldier.previous_local_x = previous_local.first;
  soldier.previous_local_z = previous_local.second;
  auto const [relocation_vx, relocation_vz] = world_vector_to_local(
      walk.actor, soldier.world_velocity_x, soldier.world_velocity_z);
  soldier.relocation_velocity_x = relocation_vx;
  soldier.relocation_velocity_z = relocation_vz;
}

void update_reforming_flags(Soldier& soldier,
                            const SlotAim& aim,
                            const StepPlan& plan,
                            const WalkTiming& timing) {
  float const remaining = Game::Systems::planar_length(
      aim.destination.x() - soldier.world_x, aim.destination.z() - soldier.world_z);
  float const facing_error =
      std::abs(signed_yaw_delta(soldier.world_yaw, timing.desired_facing));
  soldier.reforming = remaining > 0.06F || facing_error > 5.0F ||
                      Game::Systems::planar_length(plan.x, plan.z) > 0.001F;
  if (std::abs(aim.heading_change) < 0.05F && remaining < 0.08F &&
      facing_error < 3.0F) {
    soldier.turning = false;
  }
}

} // namespace

auto foreign_gather_radius(float spacing, bool mounted) -> float {
  float const personal_space = personal_space_of(spacing);
  return mounted ? std::max(k_mounted_crowd_width, personal_space) /
                       k_mounted_crowd_length_ratio
                 : personal_space;
}

void walk_formation_slot(const SlotWalk& walk,
                         const Soldier* previous,
                         Soldier& soldier) {
  auto* pathfinder = NavGrid::get_pathfinder();
  QVector3D destination = local_to_world(walk.actor, soldier.local_x, soldier.local_z);
  if (pathfinder != nullptr) {
    pull_onto_terrain(
        *pathfinder, walk.actor.position.x, walk.actor.position.z, destination);
  }
  keep_out_of_buildings(walk, destination);
  WalkTiming const timing = measure_timing(walk, previous, soldier);
  if (timing.reset || (walk.external_reform && !walk.worker)) {
    if (walk.rigid_body_world != nullptr) {
      const auto clear = depenetrate_rigid_bodies(
          walk.rigid_body_world, destination, prop_clearance_of(walk));
      if (pathfinder == nullptr ||
          pathfinder->is_world_position_walkable(clear, walk.passability)) {
        destination = clear;
      }
    }
    reserve_slot(walk, previous, pathfinder, destination);
    snap_to_slot(walk, previous, soldier, destination, timing);
    soldier.goal_x = destination.x();
    soldier.goal_z = destination.z();
    soldier.goal_valid = true;
    auto const local = world_to_local(walk.actor, destination.x(), destination.z());
    soldier.local_x = local.first;
    soldier.local_z = local.second;
    return;
  }

  inherit_previous_motion(*previous, soldier);
  float const personal_space = personal_space_of(walk.spacing);
  relax_crowd_offset(walk, *previous, soldier, personal_space, timing.dt);

  static const Game::Map::WorldPropClearanceIndex k_open_ground;
  auto const& props = walk.props != nullptr ? *walk.props : k_open_ground;
  SlotAim const aim =
      aim_at_slot(walk, *previous, soldier, destination, timing, pathfinder, props);
  soldier.relocation_blocked = soldier.relocation_blocked || aim.held_short;
  soldier.route_x = aim.route_x;
  soldier.route_z = aim.route_z;
  soldier.route_hold = aim.route_hold;
  soldier.route_from_x = aim.route_from_x;
  soldier.route_from_z = aim.route_from_z;
  soldier.route_forced = aim.route_forced;
  soldier.goal_x = aim.goal_x;
  soldier.goal_z = aim.goal_z;
  soldier.goal_valid = true;
  begin_turn_response(walk, soldier, aim, timing);

  CatchDirection const catching = catch_direction(walk, soldier, aim, personal_space);
  Steering const steering = plan_steering(walk, soldier, aim, catching, timing);
  if (walk.mounted && !walk.engaged) {
    steer_mounted(soldier, aim, steering, timing);
  } else {
    steer_on_foot(walk, soldier, steering, timing);
  }

  StepPlan plan = plan_step(walk, soldier, aim, timing);
  auto const& in_his_way = aim.route_forced ? k_open_ground : props;
  constrain_step(walk, soldier, plan, pathfinder, in_his_way, timing);
  land_step(walk, *previous, soldier, plan, aim, pathfinder, in_his_way, timing);
  write_local_frame(walk, *previous, soldier);
  update_reforming_flags(soldier, aim, plan, timing);
}

} // namespace Game::Systems::Combat
