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
constexpr float k_obstacle_step_smoothing_seconds = 0.05F;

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
constexpr float k_stranded_walk_progress = 0.25F;
// The least a man walking to his place is expected to make towards it.
constexpr float k_expected_walk_speed = 0.6F;
// A held-up man is forgiven at half the rate he is counted, so one who is
// stopped every other step still adds up.
constexpr float k_held_forgiveness = 0.5F;

// Rejoining. Further from his place than this, or held short of it for this
// long, a soldier stops finding his own way and takes the company's road back.
constexpr float k_rejoin_min_distance = 3.0F;
constexpr float k_rejoin_spacings = 2.5F;
constexpr float k_rejoin_held_seconds = 0.6F;
constexpr float k_back_in_ranks = 0.6F;
// He runs: a pace the company's march cannot match, so the gap always closes.
constexpr float k_rejoin_pace = 1.6F;
constexpr float k_rejoin_min_speed = 2.4F;
constexpr float k_rejoin_spur_seconds = 0.3F;
constexpr float k_rejoin_turn_degrees = 300.0F;
// On the road a prop may turn a step aside while the step still gains ground,
// and only for so long without gaining much: after that he walks through it.
constexpr float k_aside_progress = 0.02F;
constexpr float k_aside_patience = 0.4F;
constexpr float k_road_look_seconds = 0.5F;
constexpr float k_road_point_reached = 0.3F;
constexpr std::size_t k_road_look_ahead_cells = 14U;
constexpr int k_road_end_cells = 2;
constexpr float k_road_detour_ratio = 2.5F;
constexpr float k_road_detour_slack = 6.0F;
constexpr float k_facing_ease_gain = 9.0F;
constexpr float k_facing_ease_floor = 6.0F;
constexpr float k_goal_slew_floor = 1.5F;
constexpr float k_goal_reface_degrees = 45.0F;
constexpr float k_rigid_body_slack = 0.04F;

[[nodiscard]] auto personal_space_of(float spacing) -> float {
  return std::max(0.28F, spacing * 0.72F);
}

struct WalkTiming {
  float dt{0.0F};
  float variation{0.0F};
  float max_speed{0.0F};
  float root_travel{0.0F};
  float desired_facing{0.0F};
  bool marching{false};
  bool reset{false};
};

struct SlotAim {
  QVector3D destination;
  bool obstructed{false};
  bool avoiding_prop{false};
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
  bool detoured{false};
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
  // Keep the march through a distant pursuit. Once the company closes with
  // its target or turns in place, each man needs to face his slot directly.
  timing.marching = walk.position_is_authored && !walk.closed_with_target &&
                    !walk.worker &&
                    timing.root_travel > k_side_step_full_speed * timing.dt;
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
  // Riders keep their own lines, except on a hilltop, where pulling them in from
  // the edge would otherwise heap them on one another.
  if (walk.reserved_destinations == nullptr || walk.worker ||
      (walk.mounted && !walk.footing.active())) {
    return;
  }
  auto& reserved = *walk.reserved_destinations;
  float const taken = soldier_place_gap(walk.spacing, walk.body_radius);
  auto available = [&](const QVector3D& p, float gap) {
    if ((pathfinder && !walk.on_open_terrain(p.x(), p.z()) &&
         !soldier_may_stand(*pathfinder, walk.footing, p.x(), p.z())) ||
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

// Back in the ranks. A soldier is in one of two states and no third: in the
// ranks, where he walks to his place and gives way to whatever stands in one
// man's way, or rejoining, below. Nothing else decides where he may go.
[[nodiscard]] auto rejoin_distance(const SlotWalk& walk) -> float {
  return std::max(k_rejoin_min_distance, walk.spacing * k_rejoin_spacings);
}

[[nodiscard]] auto rejoin_speed(const SlotWalk& walk,
                                const WalkTiming& timing) -> float {
  return std::max(k_rejoin_min_speed,
                  std::max(walk.march_speed, walk.squad_speed) * k_rejoin_pace) *
         (0.94F + timing.variation * 0.12F);
}

// Where a soldier out of his company's reach heads next. The company's own
// position is the one the game knows and the navigation grid is the ground it
// was allowed to cross to get there, so the road back is a route over that
// grid to the company, and a point on it is one a man can walk straight to.
// Nothing sized for a single soldier is consulted: those obstacles are what he
// fell behind at. With no road at all (a gate shut behind the company), or
// only one that leads far round, he heads straight for his place; nothing here
// ever answers "stay where you are" to a man who is not yet back. No answer means the
// road has nothing left to give: he stands at the company's centre and his place is a
// step away.
auto road_back(const SlotWalk& walk,
               const Soldier& soldier,
               const QVector3D& goal,
               Pathfinding* grid) -> std::optional<QVector3D> {
  if (grid == nullptr) {
    return goal;
  }
  QVector3D const from(soldier.world_x, goal.y(), soldier.world_z);
  QVector3D const company(walk.actor.position.x, goal.y(), walk.actor.position.z);
  bool const on_the_road = grid->is_world_position_walkable(from, walk.passability);
  if (on_the_road && grid->is_world_segment_walkable(from, goal, walk.passability)) {
    return goal;
  }
  auto const start = grid->world_to_grid(from.x(), from.z());
  auto const end = grid->world_to_grid(company.x(), company.z());
  auto const road = grid->find_path(start, end, walk.passability);
  bool const reaches_company =
      !road.empty() && std::max(std::abs(road.back().x - end.x),
                                std::abs(road.back().y - end.y)) <= k_road_end_cells;
  if (!reaches_company) {
    return goal;
  }
  // A road many times longer than the gap is a way round the far end of a
  // wall or a ridge: nothing a man a few paces from his company should take.
  float length = 0.0F;
  for (std::size_t i = 1U; i < road.size(); ++i) {
    length +=
        Game::Systems::planar_length(static_cast<float>(road[i].x - road[i - 1U].x),
                                     static_cast<float>(road[i].y - road[i - 1U].y));
  }
  float const gap =
      Game::Systems::planar_length(company.x() - from.x(), company.z() - from.z());
  if (length * grid->grid_cell_size() >
      gap * k_road_detour_ratio + k_road_detour_slack) {
    return goal;
  }
  auto const point = [&](std::size_t index) {
    auto at = grid->path_waypoint_world_position(road[index]);
    at.setY(goal.y());
    return at;
  };
  if (!on_the_road) {
    return point(0);
  }
  if (road.size() < 2U) {
    return std::nullopt;
  }
  for (std::size_t ahead = std::min(road.size() - 1U, k_road_look_ahead_cells);
       ahead > 1U;
       --ahead) {
    if (grid->is_world_segment_walkable(from, point(ahead), walk.passability)) {
      return point(ahead);
    }
  }
  return point(1U);
}

// One tick of the way back: he turns to the road and runs along it, faster
// than the company marches, so the gap can only close. A prop beside the road
// turns him aside; nothing on it stops him.
void rejoin_step(const SlotWalk& walk,
                 const Soldier& previous,
                 Soldier& soldier,
                 const QVector3D& waypoint,
                 const Game::Map::WorldPropClearanceIndex& props,
                 const WalkTiming& timing) {
  float const dt = timing.dt;
  float const dx = waypoint.x() - soldier.world_x;
  float const dz = waypoint.z() - soldier.world_z;
  float const distance = Game::Systems::planar_length(dx, dz);
  float const pace = rejoin_speed(walk, timing);
  float mobility = 1.0F;
  if (distance > 1.0e-4F) {
    float const road_yaw = std::atan2(dx, dz) * 180.0F / std::numbers::pi_v<float>;
    soldier.world_yaw = turn_yaw_toward(
        soldier.world_yaw,
        road_yaw,
        (walk.mounted ? k_mounted_turn_cap_degrees : k_rejoin_turn_degrees) * dt);
    float const alignment = std::cos(signed_yaw_delta(soldier.world_yaw, road_yaw) *
                                     std::numbers::pi_v<float> / 180.0F);
    mobility = std::clamp((alignment - 0.15F) / 0.85F, 0.0F, 1.0F);
  }
  float const moving = Game::Systems::planar_length(previous.world_velocity_x,
                                                    previous.world_velocity_z);
  float const speed =
      std::min(pace * mobility, moving + pace / k_rejoin_spur_seconds * dt);
  float const step = std::min(distance, speed * dt);
  if (step > 1.0e-5F) {
    float step_x = dx / distance * step;
    float step_z = dz / distance * step;
    float const clearance = prop_clearance_of(walk);
    float out_x = soldier.world_x + step_x;
    float out_z = soldier.world_z + step_z;
    bool const touching = props.push_out(out_x, out_z, clearance);
    soldier.held_seconds =
        touching ? previous.held_seconds : std::max(0.0F, previous.held_seconds - dt);
    if (touching && previous.held_seconds < k_aside_patience) {
      // He follows the prop's face in whichever sense leads on down the road,
      // for as long as that gets him anywhere.
      float normal_x = out_x - (soldier.world_x + step_x);
      float normal_z = out_z - (soldier.world_z + step_z);
      float const push = Game::Systems::planar_length(normal_x, normal_z);
      if (push > 1.0e-6F) {
        normal_x /= push;
        normal_z /= push;
        float const sense = (-normal_z * dx + normal_x * dz) >= 0.0F ? 1.0F : -1.0F;
        float along_x = soldier.world_x - normal_z * sense * step;
        float along_z = soldier.world_z + normal_x * sense * step;
        props.push_out(along_x, along_z, clearance);
        float aside_x = along_x - soldier.world_x;
        float aside_z = along_z - soldier.world_z;
        float const aside = Game::Systems::planar_length(aside_x, aside_z);
        if (aside > step) {
          aside_x *= step / aside;
          aside_z *= step / aside;
        }
        float const gained = (aside_x * dx + aside_z * dz) / distance;
        if (gained >= k_aside_progress * step) {
          step_x = aside_x;
          step_z = aside_z;
          if (gained < k_stranded_walk_progress * step) {
            soldier.held_seconds = previous.held_seconds + dt;
          }
        }
      }
    }
    soldier.world_x += step_x;
    soldier.world_z += step_z;
  }
  if (dt > 0.0F) {
    soldier.world_velocity_x = (soldier.world_x - previous.world_x) / dt;
    soldier.world_velocity_z = (soldier.world_z - previous.world_z) / dt;
    soldier.angular_speed =
        std::abs(signed_yaw_delta(previous.world_yaw, soldier.world_yaw)) / dt;
  }
  soldier.turning = false;
  soldier.turn_response_remaining = 0.0F;
  soldier.relocation_blocked = false;
  soldier.reforming = true;
}

// Whether this tick is spent on the road back, and to which point of it. A
// soldier leaves the ranks when his place has got out of reach or he has been
// held short of it, and is back in them when he stands at it again.
auto rejoin_waypoint(const SlotWalk& walk,
                     const Soldier& previous,
                     Soldier& soldier,
                     const SlotAim& aim,
                     const WalkTiming& timing,
                     Pathfinding* grid) -> std::optional<QVector3D> {
  if (walk.worker) {
    return std::nullopt;
  }
  if (timing.dt <= 0.0F) {
    soldier.rejoining = previous.rejoining;
    soldier.route_x = previous.route_x;
    soldier.route_z = previous.route_z;
    soldier.route_hold = previous.route_hold;
    return std::nullopt;
  }
  bool const out_of_reach = aim.slot_distance > rejoin_distance(walk) ||
                            previous.held_seconds >= k_rejoin_held_seconds;
  bool const back = aim.slot_distance <= k_back_in_ranks;
  if (back || !(previous.rejoining || out_of_reach)) {
    return std::nullopt;
  }
  QVector3D const goal(aim.goal_x, walk.actor.position.y, aim.goal_z);
  QVector3D waypoint(previous.route_x, goal.y(), previous.route_z);
  float const left = previous.route_hold - timing.dt;
  bool const walking_a_leg = previous.rejoining && left > 0.0F &&
                             Game::Systems::planar_length(
                                 waypoint.x() - soldier.world_x,
                                 waypoint.z() - soldier.world_z) > k_road_point_reached;
  if (!walking_a_leg) {
    auto const next = road_back(walk, soldier, goal, grid);
    if (!next.has_value()) {
      return std::nullopt;
    }
    waypoint = *next;
  }
  soldier.rejoining = true;
  soldier.route_x = waypoint.x();
  soldier.route_z = waypoint.z();
  soldier.route_hold = walking_a_leg ? left : k_road_look_seconds;
  return waypoint;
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
  if (walk.props != nullptr && !walk.worker && timing.dt > 0.0F) {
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
    if (walk.props != nullptr && props.push_out(x, z, prop_clearance_of(walk))) {
      destination.setX(x);
      destination.setZ(z);
    }
  }
  // Lateral clearance can switch sides on consecutive ticks. Keep this
  // separate from terrain constraints, which must track narrow gaps exactly.
  SlotAim aim;
  aim.avoiding_prop = destination != slot_destination;
  if (pathfinder != nullptr &&
      !walk.on_open_terrain(destination.x(), destination.z())) {
    pull_onto_terrain(*pathfinder,
                      walk.actor.position.x,
                      walk.actor.position.z,
                      destination,
                      walk.footing);
  }
  keep_out_of_buildings(walk, destination);
  if (walk.rigid_bodies != nullptr) {
    QVector3D const at(destination.x(), walk.actor.position.y, destination.z());
    auto const outside = Game::Systems::depenetrate_rigid_bodies(
        *walk.rigid_bodies, at, prop_clearance_of(walk) + k_rigid_body_slack);
    if (outside != at && (pathfinder == nullptr ||
                          terrain_walkable_at(*pathfinder, outside.x(), outside.z()))) {
      destination.setX(outside.x());
      destination.setZ(outside.z());
    }
  }

  reserve_slot(walk, &previous, pathfinder, destination);
  steady_goal(walk, previous, timing, destination);
  auto const final_slot = destination;
  aim.goal_x = final_slot.x();
  aim.goal_z = final_slot.z();
  aim.obstructed = destination != slot_destination || previous.relocation_blocked;
  aim.slot_distance = Game::Systems::planar_length(destination.x() - soldier.world_x,
                                                   destination.z() - soldier.world_z);
  if (walk.worker && pathfinder != nullptr) {
    bool held_short = false;
    auto const waypoint =
        worker_waypoint(walk, soldier, destination, *pathfinder, held_short);
    aim.held_short = held_short;
    aim.obstructed = aim.obstructed || waypoint != destination;
    destination = waypoint;
  }
  // A wall or a prop between a man and his place is stepped round at its
  // corner. That is as far as he looks for a way of his own.
  if (!walk.worker) {
    if (auto const corner = way_round_buildings(walk, soldier, destination)) {
      destination = *corner;
      aim.obstructed = true;
      aim.detoured = true;
    }
  }
  if (!walk.worker && walk.props != nullptr) {
    if (auto const corner = props.way_round(soldier.world_x,
                                            soldier.world_z,
                                            destination.x(),
                                            destination.z(),
                                            prop_clearance_of(walk))) {
      aim.avoiding_prop = true;
      destination.setX(corner->x);
      destination.setZ(corner->z);
      aim.obstructed = true;
      aim.detoured = true;
    }
  }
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
  // The traversal slot already follows the company's turn. Its instantaneous
  // tangential velocity can alternate every tick in a crowd. Face along the
  // soldier's filtered travel and let the catch-up term lead him into the turn.
  if (timing.marching) {
    aim.slot_velocity_x = previous.world_velocity_x;
    aim.slot_velocity_z = previous.world_velocity_z;
  }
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
  steering.facing_target = walk.engaged ? timing.desired_facing : steering.travel_yaw;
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
  // Back onto a nearby slot behind the horse without wheeling around.
  bool const backs_up =
      steering.responding && aim.distance < k_mounted_slot_behind_distance &&
      std::abs(signed_yaw_delta(timing.desired_facing, steering.travel_yaw)) >
          k_mounted_slot_behind_degrees;
  if (steering.responding) {
    float const heading_target =
        backs_up ? timing.desired_facing : steering.facing_target;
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
  float const reverse = backs_up ? -k_mounted_sidestep_speed : 0.0F;
  float forward_speed = std::max(reverse,
                                 soldier.world_velocity_x * forward_x +
                                     soldier.world_velocity_z * forward_z);
  float side_speed =
      soldier.world_velocity_x * side_x + soldier.world_velocity_z * side_z;
  float const wanted_forward =
      steering.responding
          ? std::max(reverse,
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
    // Ease into a heading at the same rate on short and long ticks. A
    // linear gain can take the entire correction on a single hillside step
    // and make the soldier turn back and forth after every small detour.
    float const off =
        std::abs(signed_yaw_delta(soldier.world_yaw, steering.facing_target));
    float const turn_limit =
        (walk.mounted ? 125.0F : 185.0F) * (0.85F + timing.variation * 0.30F);
    float const eased = off * (1.0F - std::exp(-timing.dt * k_facing_ease_gain));
    float const turn =
        std::clamp(eased, k_facing_ease_floor * timing.dt, turn_limit * timing.dt);
    soldier.world_yaw =
        turn_yaw_toward(soldier.world_yaw, steering.facing_target, turn);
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
    bool const settling = aim.obstructed && aim.distance < k_slot_settle_distance;
    if (timing.marching && (aim.avoiding_prop || settling)) {
      // Ease sidesteps and small corrections before collision checks. A man
      // held behind at a narrow passage still needs the full catch-up step.
      float const weight =
          1.0F - std::exp(-timing.dt / k_obstacle_step_smoothing_seconds);
      plan.x = std::lerp(soldier.world_velocity_x * timing.dt, plan.x, weight);
      plan.z = std::lerp(soldier.world_velocity_z * timing.dt, plan.z, weight);
      float const limit = std::min(catch_up_limit, aim.distance);
      float const length = Game::Systems::planar_length(plan.x, plan.z);
      if (length > limit) {
        plan.x *= limit / length;
        plan.z *= limit / length;
      }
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
  // The step is held to exactly what the goal was held to: terrain, props,
  // buildings and carts at a soldier's own size. The navigation grid is the
  // company's ground, drawn with a company's berth; holding a single rider's
  // step to it left him creeping at a cell edge short of a place it allowed.
  if (pathfinder != nullptr &&
      !walk.on_open_terrain(soldier.world_x + plan.x, soldier.world_z + plan.z) &&
      constrain_step_to_terrain(*pathfinder,
                                soldier.world_x,
                                soldier.world_z,
                                plan.x,
                                plan.z,
                                walk.footing)) {
    soldier.relocation_blocked = true;
  }
  float landing_x = soldier.world_x + plan.x;
  float landing_z = soldier.world_z + plan.z;
  if (walk.props != nullptr &&
      props.push_out(landing_x, landing_z, prop_clearance_of(walk))) {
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
               const Pathfinding* pathfinder,
               const WalkTiming& timing) {
  float const dt = timing.dt;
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
    float const clearance = prop_clearance_of(walk);
    const auto safe = slide_along_rigid_bodies(
        rigid_bodies_near(walk.rigid_body_world, from, wanted, clearance),
        from,
        wanted,
        clearance);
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
  // Every constraint has had its say. A soldier short of his place is held up
  // when what is left of the step hardly carries him towards where he was
  // sent, whatever the reason: that is all the road back needs to know.
  float const progress = aim.distance > 1.0e-4F
                             ? (plan.x * aim.dx + plan.z * aim.dz) / aim.distance
                             : 0.0F;
  float const expected =
      std::min(aim.distance, std::max(plan.wanted, k_expected_walk_speed * dt));
  bool const held_up = !walk.worker && aim.slot_distance > k_straggler_distance &&
                       progress < k_stranded_walk_progress * expected;
  // Counted no further than the road back needs: a man the road cannot help
  // (he stands at his company's centre, his place across a wall) is then a
  // soldier who has stopped changing, and his company can be left at rest.
  soldier.held_seconds =
      held_up ? std::min(previous.held_seconds + dt, k_rejoin_held_seconds)
              : std::max(0.0F, previous.held_seconds - k_held_forgiveness * dt);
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
  if (pathfinder != nullptr &&
      !walk.on_open_terrain(destination.x(), destination.z())) {
    pull_onto_terrain(*pathfinder,
                      walk.actor.position.x,
                      walk.actor.position.z,
                      destination,
                      walk.footing);
  }
  keep_out_of_buildings(walk, destination);
  WalkTiming const timing = measure_timing(walk, previous, soldier);
  if (timing.reset || (walk.external_reform && !walk.worker)) {
    if (walk.rigid_body_world != nullptr) {
      float const clearance = prop_clearance_of(walk);
      const auto clear = depenetrate_rigid_bodies(
          rigid_bodies_near(walk.rigid_body_world, destination, destination, clearance),
          destination,
          clearance);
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
  soldier.goal_x = aim.goal_x;
  soldier.goal_z = aim.goal_z;
  soldier.goal_valid = true;

  if (auto const waypoint =
          rejoin_waypoint(walk, *previous, soldier, aim, timing, pathfinder)) {
    rejoin_step(walk, *previous, soldier, *waypoint, props, timing);
    write_local_frame(walk, *previous, soldier);
    return;
  }

  soldier.relocation_blocked = soldier.relocation_blocked || aim.held_short;
  begin_turn_response(walk, soldier, aim, timing);

  CatchDirection const catching = catch_direction(walk, soldier, aim, personal_space);
  Steering const steering = plan_steering(walk, soldier, aim, catching, timing);
  if (walk.mounted && !walk.engaged) {
    steer_mounted(soldier, aim, steering, timing);
  } else {
    steer_on_foot(walk, soldier, steering, timing);
  }

  StepPlan plan = plan_step(walk, soldier, aim, timing);
  constrain_step(walk, soldier, plan, pathfinder, props, timing);
  land_step(walk, *previous, soldier, plan, aim, pathfinder, timing);
  write_local_frame(walk, *previous, soldier);
  update_reforming_flags(soldier, aim, plan, timing);
}

} // namespace Game::Systems::Combat
