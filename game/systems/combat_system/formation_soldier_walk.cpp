#include <cstdlib>
#include "formation_soldier_walk.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include "../../util/planar_math.h"
#include "../../util/planar_vector.h"
#include "../navigation/nav_grid.h"
#include "formation_local_frame.h"
#include "formation_terrain_constraint.h"

namespace Game::Systems::Combat {
namespace {

using Soldier = Engine::Core::FormationSoldierPresentation;

constexpr float k_sidestep_speed = 1.4F;
// Room that is missing already is made up over this long.
constexpr float k_sidestep_ease_seconds = 0.55F;
// Closer than this two men are walking straight at each other.
constexpr float k_head_on = 0.02F;
// Slower than this nobody sees him move, and he stands.
constexpr float k_sidestep_creep = 0.015F;
// Between others who leave him no room he lets the last few centimetres be.
constexpr float k_squeezed_creep = 0.06F;
// Slower than this a man who means to stand still does.
constexpr float k_standing_speed = 0.01F;
constexpr float k_crowd_offset_relax_seconds = 2.5F;
constexpr float k_crowd_offset_max_spacing = 0.9F;
constexpr float k_crowd_offset_settled = 0.04F;
constexpr float k_authored_velocity_smoothing_seconds = 0.10F;
constexpr float k_obstacle_step_smoothing_seconds = 0.05F;

constexpr float k_slot_settle_distance = 0.12F;
constexpr float k_squared_distance_clear_margin = 1.001F;
constexpr float k_obstacle_catch_up_ratio = 1.25F;

// The least room between his middle and whatever he steps round, and how much more he
// allows where he has to go round its corner.
constexpr float k_min_berth = 0.22F;
constexpr float k_obstacle_corner_margin = 0.06F;
constexpr float k_side_step_lookahead = 2.0F;
static_assert(k_side_step_lookahead < k_obstacle_awareness);
constexpr float k_side_step_min_speed = 0.15F;
constexpr float k_side_step_full_speed = 0.6F;

constexpr float k_wall_standoff = 0.3F;
constexpr float k_wall_shy_share = 0.5F;
constexpr float k_wall_corner_margin = 0.12F;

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
// How long to prefer a local sidestep on the road back to the company.
constexpr float k_aside_progress = 0.02F;
constexpr float k_aside_patience = 0.4F;
constexpr float k_road_look_seconds = 0.5F;
// Reach the actual corner before choosing another one. The margin around
// a prop is smaller than the distance between two ordinary road points.
constexpr float k_road_point_reached = 0.05F;
constexpr std::size_t k_road_look_ahead_cells = 14U;
constexpr int k_road_end_cells = 2;
constexpr float k_road_detour_ratio = 2.5F;
constexpr float k_road_detour_slack = 6.0F;
constexpr float k_facing_ease_gain = 9.0F;
constexpr float k_facing_ease_floor = 6.0F;
constexpr float k_goal_slew_floor = 1.5F;
constexpr float k_goal_reface_degrees = 45.0F;

[[nodiscard]] auto personal_space_of(float spacing) -> float {
  return 2.0F * soldier_room(spacing, false).radius;
}

[[nodiscard]] auto place_of(const Soldier& soldier) -> PlanarPoint {
  return {.x = soldier.world_x, .z = soldier.world_z};
}

[[nodiscard]] auto velocity_of(const Soldier& soldier) -> PlanarPoint {
  return {.x = soldier.world_velocity_x, .z = soldier.world_velocity_z};
}

void set_velocity(Soldier& soldier, PlanarPoint velocity) {
  soldier.world_velocity_x = velocity.x;
  soldier.world_velocity_z = velocity.z;
}

[[nodiscard]] auto company_place(const SlotWalk& walk) -> PlanarPoint {
  return {.x = walk.actor.position.x, .z = walk.actor.position.z};
}

// Where the company stood when it was drawn last.
[[nodiscard]] auto company_place_before(const SlotWalk& walk) -> PlanarPoint {
  return {.x = walk.formation.motion_root_x, .z = walk.formation.motion_root_z};
}

[[nodiscard]] auto company_turn(const SlotWalk& walk) -> float {
  return signed_yaw_delta(walk.formation.motion_root_yaw, walk.actor.rotation.y);
}

// The same place for whoever asks in three dimensions.
[[nodiscard]] auto on_his_level(const SlotWalk& walk, PlanarPoint place) -> QVector3D {
  return {place.x, walk.actor.position.y, place.z};
}

[[nodiscard]] auto radians(float degrees) -> float {
  return degrees * std::numbers::pi_v<float> / 180.0F;
}

// The share of his pace a man has while he still turns into his way.
auto pace_while_turning(float yaw, float way_yaw) -> float {
  float const alignment = std::cos(radians(signed_yaw_delta(yaw, way_yaw)));
  return std::clamp((alignment - 0.15F) / 0.85F, 0.0F, 1.0F);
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
  // His place in the ranks, and where he heads on his way there.
  PlanarPoint goal;
  PlanarPoint destination;
  PlanarPoint way;
  float distance{0.0F};
  float slot_distance{0.0F};
  PlanarPoint slot_velocity;
  float heading_change{0.0F};
  bool obstructed{false};
  bool avoiding{false};
  bool held_short{false};
  bool detoured{false};
};

struct Steering {
  PlanarPoint desired;
  float travel_yaw{0.0F};
  float facing_target{0.0F};
  float acceleration_step{0.0F};
  bool responding{false};
};

struct StepPlan {
  PlanarPoint step;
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
  timing.root_travel = planar_length(company_place(walk) - company_place_before(walk));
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

void snap_to_slot(const Soldier* previous,
                  Soldier& soldier,
                  PlanarPoint destination,
                  const WalkTiming& timing) {
  soldier.world_x = destination.x;
  soldier.world_z = destination.z;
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

// Where on the line from -spine to +spine a point `to` away from its middle is nearest.
auto along_spine(PlanarPoint spine, PlanarPoint to) -> float {
  float const length_sq = planar_dot(spine, spine);
  return length_sq > 0.0F ? std::clamp(planar_dot(to, spine) / length_sq, -1.0F, 1.0F)
                          : 0.0F;
}

// Two bodies on their way past each other: how soon they are closest, and what lies
// between the nearest parts of the two then.
struct Passing {
  float in_seconds{0.0F};
  PlanarPoint between;
};

auto passing_of(PlanarPoint gap,
                PlanarPoint spine,
                PlanarPoint closing,
                const Passerby& other,
                float foresight_seconds) -> Passing {
  float const in_seconds = seconds_to_passing(
      planar_dot(gap, closing), planar_dot(closing, closing), foresight_seconds);
  PlanarPoint const then = gap - closing * in_seconds;
  PlanarPoint const his_spine{.x = other.spine_x, .z = other.spine_z};
  PlanarPoint const to_him = then + his_spine * along_spine(his_spine, then * -1.0F);
  return {.in_seconds = in_seconds,
          .between = to_him - spine * along_spine(spine, to_him)};
}

// The way clear of the other. Two who come straight at each other both step to their
// own right, and one who stands in another's place goes wherever `turn` sends him.
auto clear_of(const Passing& passing,
              float apart,
              PlanarPoint closing,
              float turn) -> PlanarPoint {
  if (apart > k_head_on) {
    return passing.between * (-1.0F / apart);
  }
  if (passing.in_seconds > 0.0F) {
    float const speed = planar_length(closing);
    return {.x = closing.z / speed, .z = -closing.x / speed};
  }
  float const angle = turn * 2.0F * std::numbers::pi_v<float>;
  return {.x = std::cos(angle), .z = std::sin(angle)};
}

// The step that keeps a man off the others in his way, as a velocity. He makes up
// what room will be missing as they pass by the time they do. The other sees the same
// from his side, so both give way.
auto make_way(const SlotWalk& walk,
              const Soldier& previous,
              const Soldier& soldier) -> PlanarPoint {
  if (walk.in_the_way.empty()) {
    return {};
  }
  auto const room = soldier_room(walk.spacing, walk.mounted);
  PlanarPoint const spine =
      direction_from_yaw_degrees(soldier.world_yaw) * room.half_length;
  float const turn = hash_unit_float(walk.seed, soldier.slot_index * 211U + 7U);
  PlanarPoint way;
  for (const auto& other : walk.in_the_way) {
    PlanarPoint const closing =
        velocity_of(previous) -
        PlanarPoint{.x = other.velocity_x, .z = other.velocity_z};
    PlanarPoint const gap = PlanarPoint{.x = other.x, .z = other.z} - place_of(soldier);
    auto const passing = passing_of(gap, spine, closing, other, walk.foresight_seconds);
    float const apart = planar_length(passing.between);
    float const missing = room.radius + other.room - apart;
    if (missing > 0.0F) {
      float const speed =
          missing / std::max(passing.in_seconds, k_sidestep_ease_seconds);
      way = way + clear_of(passing, apart, closing, turn) * speed;
    }
  }
  return no_longer_than(way, k_sidestep_speed);
}

// How far beside his place he stands: he steps out of the way of others, comes back
// when it is clear, and leaves it be once the next step would be too small to see.
void step_aside(const SlotWalk& walk,
                const Soldier& previous,
                Soldier& soldier,
                float dt) {
  PlanarPoint const was{.x = previous.crowd_offset_x, .z = previous.crowd_offset_z};
  // On the march he keeps the space he made. Once the ranks stand still and the
  // last man has passed, he can step back as readily as he stepped aside.
  bool const clear = walk.in_the_way.empty();
  bool const returning = clear && company_place(walk) == company_place_before(walk) &&
                         company_turn(walk) == 0.0F;
  float const ease = returning ? k_sidestep_ease_seconds : k_crowd_offset_relax_seconds;
  float const back = std::exp(-dt / ease) - 1.0F;
  PlanarPoint const step =
      no_longer_than(was * back + make_way(walk, previous, soldier) * dt,
                     std::max(0.0F, walk.crowd_step_budget));
  PlanarPoint const stands =
      no_longer_than(was + step, walk.spacing * k_crowd_offset_max_spacing);
  float const creep = clear ? k_sidestep_creep : k_squeezed_creep;
  PlanarPoint const beside = planar_length(stands - was) < creep * dt ? was : stands;
  soldier.crowd_offset_x = beside.x;
  soldier.crowd_offset_z = beside.z;
}

// The room he keeps between his middle and whatever he steps round.
[[nodiscard]] auto berth_of(const SlotWalk& walk) -> float {
  return std::max(walk.body_radius, k_min_berth);
}

// Search in rings, preferring the side he comes from when two places
// are equally near. Recovery and ordinary reservations use the same search.
template <typename Accept>
auto nearest_place(PlanarPoint goal, PlanarPoint from, float taken, Accept&& accepts)
    -> std::optional<PlanarPoint> {
  constexpr int k_rings = 8;
  constexpr int k_bearings = 12;
  auto const from_him = [from](PlanarPoint place) {
    return planar_dot(place - from, place - from);
  };
  std::optional<PlanarPoint> best;
  for (int ring = 1; ring <= k_rings && !best.has_value(); ++ring) {
    for (int bearing = 0; bearing < k_bearings; ++bearing) {
      float const angle = static_cast<float>(bearing) * 2.0F *
                          std::numbers::pi_v<float> / static_cast<float>(k_bearings);
      PlanarPoint const place =
          goal + PlanarPoint{.x = std::cos(angle), .z = std::sin(angle)} *
                     (static_cast<float>(ring) * taken * 1.02F);
      bool const nearer = !best.has_value() || from_him(place) < from_him(*best);
      if (nearer && accepts(place)) {
        best = place;
      }
    }
  }
  return best;
}

auto clears_solids(const SlotWalk& walk, PlanarPoint place) -> bool {
  constexpr float k_rounding = 1.0e-3F;
  float const berth = berth_of(walk);
  return deepest_overlap(walk.walls, place, berth) <= k_rounding &&
         deepest_overlap(walk.obstacles, place, berth) <= k_rounding;
}

[[nodiscard]] auto clear_of_walls(const SlotWalk& walk,
                                  PlanarPoint place) -> PlanarPoint {
  if (walk.walls.empty()) {
    return place;
  }
  float const berth = berth_of(walk);
  auto const moved = clear_place(walk.walls, place, berth);
  if (!moved || clears_solids(walk, *moved)) {
    return moved.value_or(place);
  }
  // Opposing faces can keep pushing him into one another. Find a place
  // outside the whole cluster, even for workers and riders without a
  // reservation list. Only a failed push-out pays for the search.
  auto const* grid = NavGrid::get_pathfinder();
  auto const open = [&](PlanarPoint at) {
    return clears_solids(walk, at) &&
           (grid == nullptr || soldier_may_stand(*grid, walk.footing, at.x, at.z));
  };
  auto const company = company_place(walk);
  if (auto const nearby = nearest_place(place, company, berth, open)) {
    return *nearby;
  }
  if (auto const outside = nearest_place(*moved, company, 2.0F * berth, open)) {
    return *outside;
  }
  return open(company) ? company : *moved;
}

// Marching, rejoining and reforming all sweep the same body. A wall
// slide beside a prop must still clear the prop.
auto step_clear_of_solids(const SlotWalk& walk,
                          PlanarPoint from,
                          PlanarPoint step) -> PlanarPoint {
  float const berth = berth_of(walk);
  if (walk.obstacles.empty()) {
    return walk.walls.empty() ? step : slide_disc(walk.walls, from, step, berth);
  }
  auto const beside = slide_disc(walk.obstacles, from, step, berth);
  if (walk.walls.empty()) {
    return beside;
  }
  auto const along = slide_disc(walk.walls, from, beside, berth);
  if (beside == along) {
    return along;
  }
  return along * first_blockage(walk.obstacles, from, from + along, berth).open;
}

// How his place in the ranks itself moves, with the company's turn.
auto slot_velocity(const SlotWalk& walk, PlanarPoint place, float dt) -> PlanarPoint {
  if (dt <= 0.0F) {
    return {};
  }
  float const turning = radians(company_turn(walk)) / dt;
  PlanarPoint const march = company_place(walk) - company_place_before(walk);
  PlanarPoint const out = place - company_place(walk);
  return {.x = march.x / dt + turning * out.z, .z = march.z / dt - turning * out.x};
}

// His place clear of what stands about. A file on the march leans aside before a tree
// comes up, and nobody is sent to stand in one.
auto beside_obstacles(const SlotWalk& walk,
                      PlanarPoint place,
                      float dt) -> PlanarPoint {
  if (walk.obstacles.empty()) {
    return place;
  }
  float const berth = berth_of(walk);
  auto const march = walk.worker ? PlanarPoint{} : slot_velocity(walk, place, dt);
  float const pace = planar_length(march);
  if (pace > k_side_step_min_speed) {
    place =
        place + side_step(walk.obstacles, place, march, berth, k_side_step_lookahead) *
                    std::min(1.0F, pace / k_side_step_full_speed);
  }
  return clear_place(walk.obstacles, place, berth).value_or(place);
}

// His place on the side of every wall that his company is on. The men furthest out are
// drawn in the most, and all keep their order.
auto this_side_of_walls(const SlotWalk& walk, PlanarPoint place) -> PlanarPoint {
  PlanarPoint const company = company_place(walk);
  float const distance = planar_length(place - company);
  // Workers can have posts all around their site. They walk round the
  // building to get there. Contact slots inside a wall still follow its face.
  float const berth = berth_of(walk);
  if (walk.walls.empty() || distance < 1.0e-3F || walk.walking_to_work_posts ||
      (walk.closed_with_target && deepest_overlap(walk.walls, place, berth) <= 0.0F)) {
    return place;
  }
  PlanarPoint const out = (place - company) * (1.0F / distance);
  float const margin = std::max(0.0F, k_wall_standoff - berth);
  float const probe = distance / k_wall_shy_share + margin;
  auto const wall = first_blockage(walk.walls, company, company + out * probe, berth);
  float const room = std::max(0.0F, wall.open * probe - margin);
  float const at_ease = room * k_wall_shy_share;
  if (wall.box == nullptr || distance <= at_ease) {
    return place;
  }
  float const band = room - at_ease;
  float const squeezed =
      band > 1.0e-3F ? at_ease + band * (1.0F - std::exp(-(distance - at_ease) / band))
                     : room;
  return company + out * squeezed;
}

// A place his company could give him: on ground it may walk, on its side of the walls.
auto on_company_ground(const SlotWalk& walk,
                       const Pathfinding* pathfinder,
                       PlanarPoint place) -> PlanarPoint {
  if (pathfinder != nullptr && !walk.on_open_terrain(place)) {
    auto pulled = on_his_level(walk, place);
    pull_onto_terrain(*pathfinder,
                      walk.actor.position.x,
                      walk.actor.position.z,
                      pulled,
                      walk.footing);
    place = on_the_ground(pulled);
  }
  return clear_of_walls(walk, this_side_of_walls(walk, place));
}

// Every route, including the road back to the company, must leave room for
// the whole body on the way there.
auto open_to_him(const SlotWalk& walk, PlanarPoint from, PlanarPoint corner) -> bool {
  return first_blockage(walk.walls, from, corner, berth_of(walk)).box == nullptr;
}

auto clear_leg(const SlotWalk& walk, PlanarPoint from, PlanarPoint to) -> bool {
  return open_to_him(walk, from, to) &&
         first_blockage(walk.obstacles, from, to, berth_of(walk)).box == nullptr;
}

// Round the corner of the wall or the obstacle between him and his place. That is as
// far as he looks for a way of his own.
auto way_round_wall(const SlotWalk& walk,
                    PlanarPoint from,
                    PlanarPoint to) -> std::optional<PlanarPoint> {
  return way_round(walk.walls,
                   from,
                   to,
                   berth_of(walk),
                   k_wall_corner_margin,
                   [&](PlanarPoint corner) { return open_to_him(walk, from, corner); });
}

auto way_round_obstacle(const SlotWalk& walk,
                        PlanarPoint from,
                        PlanarPoint to) -> std::optional<PlanarPoint> {
  // A corner of the expanded box can be in the way even though the
  // soldier's round body passes clear. Only detour for a real collision.
  if (walk.worker ||
      first_blockage(walk.obstacles, from, to, berth_of(walk)).box == nullptr) {
    return std::nullopt;
  }
  return way_round(walk.obstacles,
                   from,
                   to,
                   berth_of(walk),
                   k_obstacle_corner_margin,
                   [&](PlanarPoint corner) { return clear_leg(walk, from, corner); });
}

// Whether he can stand here, out of everything's way and off the places of the others.
auto may_take(const SlotWalk& walk,
              const Pathfinding* pathfinder,
              PlanarPoint place) -> bool {
  float const gap = soldier_place_gap(walk.spacing, walk.body_radius);
  bool const footing = pathfinder == nullptr || walk.on_open_terrain(place) ||
                       soldier_may_stand(*pathfinder, walk.footing, place.x, place.z);
  return footing && clears_solids(walk, place) &&
         (walk.closed_with_target || open_to_him(walk, company_place(walk), place)) &&
         std::ranges::none_of(*walk.reserved_places, [&](PlanarPoint other) {
           PlanarPoint const apart = other - place;
           return planar_dot(apart, apart) < gap * gap;
         });
}

// A company standing still keeps the places it found. Searching again each
// tick let one man's choice unseat the next man's.
auto kept_place(const SlotWalk& walk,
                const Soldier* previous,
                const Pathfinding* pathfinder,
                PlanarPoint goal) -> std::optional<PlanarPoint> {
  bool const company_at_rest =
      previous != nullptr && previous->goal_valid && walk.formation.motion_root_valid &&
      planar_length(company_place(walk) - company_place_before(walk)) < 1.0e-3F &&
      std::abs(company_turn(walk)) < 0.05F;
  if (!company_at_rest) {
    return std::nullopt;
  }
  float const taken = soldier_place_gap(walk.spacing, walk.body_radius);
  PlanarPoint const kept{.x = previous->goal_x, .z = previous->goal_z};
  return planar_length(kept - goal) <= 8.5F * taken && may_take(walk, pathfinder, kept)
             ? std::optional(kept)
             : std::nullopt;
}

// The nearest free place round his own. Of those as near he takes the one on the side
// he comes from, so a settled man keeps his as the squad turns beside a tree or cliff.
auto free_place(const SlotWalk& walk,
                const Soldier* previous,
                const Pathfinding* pathfinder,
                PlanarPoint goal) -> std::optional<PlanarPoint> {
  float const taken = soldier_place_gap(walk.spacing, walk.body_radius);
  PlanarPoint const from = previous != nullptr && previous->world_motion_valid
                               ? place_of(*previous)
                               : company_place(walk);
  return nearest_place(goal, from, taken, [&](PlanarPoint place) {
    return may_take(walk, pathfinder, place) &&
           (pathfinder == nullptr || pathfinder->is_world_position_walkable(
                                         on_his_level(walk, place), walk.passability));
  });
}

auto reserve_place(const SlotWalk& walk,
                   const Soldier* previous,
                   const Pathfinding* pathfinder,
                   PlanarPoint goal) -> PlanarPoint {
  // Riders keep their own lines, except on a hilltop, where pulling them in from
  // the edge would otherwise heap them on one another.
  if (walk.reserved_places == nullptr || walk.worker ||
      (walk.mounted && !walk.footing.active())) {
    return goal;
  }
  if (!may_take(walk, pathfinder, goal)) {
    auto const kept = kept_place(walk, previous, pathfinder, goal);
    goal = kept.has_value()
               ? *kept
               : free_place(walk, previous, pathfinder, goal).value_or(goal);
  }
  walk.reserved_places->push_back(goal);
  return goal;
}

struct WorkerWay {
  PlanarPoint next;
  // As near as he can get to a place he cannot reach.
  bool held_short{false};
};

auto worker_way(const SlotWalk& walk,
                PlanarPoint from,
                PlanarPoint to,
                Pathfinding& pathfinder) -> WorkerWay {
  constexpr float k_close = 0.2F;
  auto const here = on_his_level(walk, from);
  auto const there = on_his_level(walk, to);
  if (!pathfinder.is_world_position_walkable(here, walk.passability) ||
      pathfinder.is_world_segment_walkable(here, there, walk.passability)) {
    return {.next = to};
  }
  auto const start = pathfinder.world_to_grid(from.x, from.z);
  auto end = pathfinder.world_to_grid(to.x, to.z);
  bool held_short = false;
  if (!pathfinder.is_world_position_walkable(there, walk.passability)) {
    auto const reachable =
        pathfinder.find_nearest_connected_point(end, start, 3, walk.passability);
    if (!reachable.has_value()) {
      return {.next = to};
    }
    end = *reachable;
    to = on_the_ground(pathfinder.path_waypoint_world_position(end));
    held_short = planar_length(to - from) < k_slot_settle_distance;
  }
  if (planar_length(to - from) <= k_close) {
    return {.next = to, .held_short = held_short};
  }
  auto const route = pathfinder.find_path(start, end, walk.passability);
  for (auto it = route.rbegin(); it != route.rend(); ++it) {
    auto const point = pathfinder.path_waypoint_world_position(*it);
    if (planar_length(on_the_ground(point) - from) > k_close &&
        pathfinder.is_world_segment_walkable(here, point, walk.passability)) {
      return {.next = on_the_ground(point), .held_short = held_short};
    }
  }
  return {.next = to, .held_short = held_short};
}

// Back in the ranks. A soldier is in one of two states and no third: in the
// ranks, where he walks to his place and gives way to whatever stands in one
// man's way, or rejoining, below. Nothing else decides where he may go.
[[nodiscard]] auto rejoin_distance(const SlotWalk& walk) -> float {
  return std::max(k_rejoin_min_distance, walk.spacing * k_rejoin_spacings);
}

[[nodiscard]] auto rejoin_speed(const SlotWalk& walk,
                                const WalkTiming& timing) -> float {
  // A gap in a moving column closes behind him. Sprint while crossing
  // it, then return to the ordinary rejoining pace.
  const float pace =
      !walk.mounted && !walk.moving_obstacles.empty() && std::getenv("SOI_CONVOY") != nullptr && *std::getenv("SOI_CONVOY") == '3' ? 1.8F : k_rejoin_pace;
  return std::max(k_rejoin_min_speed,
                  std::max(walk.march_speed, walk.squad_speed) * pace) *
         (0.94F + timing.variation * 0.12F);
}

// How far it is along a road over the navigation grid.
auto road_length(const Pathfinding& grid, const std::vector<Point>& road) -> float {
  float cells = 0.0F;
  for (std::size_t i = 1U; i < road.size(); ++i) {
    cells += planar_length(static_cast<float>(road[i].x - road[i - 1U].x),
                           static_cast<float>(road[i].y - road[i - 1U].y));
  }
  return cells * grid.grid_cell_size();
}

// A soldier can be wedged between two props with neither corner of
// the one ahead accessible. Find a short chain of visible corners to
// leave the cluster. Only the first leg is kept, just as on the road.
auto round_cluster(const SlotWalk& walk,
                   const Pathfinding& grid,
                   PlanarPoint from,
                   PlanarPoint goal) -> std::optional<PlanarPoint> {
  float const berth = berth_of(walk);
  auto const probe = from + no_longer_than(goal - from, k_obstacle_awareness);
  if (walk.obstacles.size() < 2U ||
      first_blockage(walk.obstacles, from, probe, berth).box == nullptr) {
    return std::nullopt;
  }

  constexpr float k_reach = 2.0F * k_obstacle_awareness;
  constexpr std::size_t k_limit = 48U;
  struct Corner {
    PlanarPoint at;
    PlanarPoint first;
    float walked = std::numeric_limits<float>::infinity();
    bool closed = false;
  };
  std::vector<Corner> corners{{.at = from, .first = from, .walked = 0.0F}};
  for (auto const& box : walk.obstacles) {
    auto const grown = box.grown(berth + k_obstacle_corner_margin);
    for (float x : {-grown.half_x, grown.half_x}) {
      for (float z : {-grown.half_z, grown.half_z}) {
        auto const at = box.world({x, z});
        float const distance = planar_length(at - from);
        if (distance > k_road_point_reached && distance <= k_reach &&
            terrain_walkable_at(grid, at.x, at.z) && clears_solids(walk, at)) {
          if (corners.size() == k_limit) {
            return std::nullopt;
          }
          corners.push_back({.at = at, .first = at});
        }
      }
    }
  }

  // Visit the cheapest estimated route first, as in the navigation grid.
  for (;;) {
    Corner* next = nullptr;
    float best = std::numeric_limits<float>::infinity();
    for (auto& corner : corners) {
      float const cost = corner.walked + planar_length(goal - corner.at);
      if (!corner.closed && cost < best) {
        next = &corner;
        best = cost;
      }
    }
    if (next == nullptr) {
      return std::nullopt;
    }
    next->closed = true;
    auto const ahead = next->at + no_longer_than(goal - next->at, k_reach);
    if (next->at != from && clear_leg(walk, next->at, ahead)) {
      return next->first;
    }
    for (auto& corner : corners) {
      float const cost = next->walked + planar_length(corner.at - next->at);
      if (!corner.closed && cost < corner.walked &&
          clear_leg(walk, next->at, corner.at)) {
        corner.walked = cost;
        corner.first = next->at == from ? corner.at : next->first;
      }
    }
  }
}

// The nearest ground of the navigation grid he can reach in a straight line.
auto onto_the_road(const SlotWalk& walk,
                   const Pathfinding& grid,
                   PlanarPoint from) -> std::optional<PlanarPoint> {
  constexpr int k_cells = 3;
  auto const cell = grid.world_to_grid(from.x, from.z);
  std::optional<PlanarPoint> nearest;
  for (int dz = -k_cells; dz <= k_cells; ++dz) {
    for (int dx = -k_cells; dx <= k_cells; ++dx) {
      Point const other{cell.x + dx, cell.y + dz};
      auto const place = on_the_ground(grid.path_waypoint_world_position(other));
      bool const nearer = !nearest.has_value() ||
                          planar_length(place - from) < planar_length(*nearest - from);
      if (nearer && grid.is_walkable(other.x, other.y, walk.passability) &&
          clear_leg(walk, from, place)) {
        nearest = place;
      }
    }
  }
  return nearest;
}

// Where a soldier out of his company's reach heads next. The company's own
// position is the one the game knows and the navigation grid is the ground it
// was allowed to cross to get there, so the road back is a route over that
// grid to the company, and a point on it is one a man can walk straight to.
// With no road (a gate shut behind the company), he tries the local route
// around the first obstruction. No answer means he is already at the centre.
auto road_back(const SlotWalk& walk,
               PlanarPoint from,
               PlanarPoint goal,
               Pathfinding* grid) -> std::optional<PlanarPoint> {
  if (grid == nullptr) {
    return goal;
  }
  auto const here = on_his_level(walk, from);
  bool const on_the_road = grid->is_world_position_walkable(here, walk.passability);
  auto const straight_to = [&](PlanarPoint place) {
    return grid->is_world_segment_walkable(
               here, on_his_level(walk, place), walk.passability) &&
           clear_leg(walk, from, place);
  };
  if (on_the_road && straight_to(goal)) {
    return goal;
  }
  PlanarPoint const company = walk.stair_foot.value_or(company_place(walk));
  auto const end = grid->world_to_grid(company.x, company.z);
  auto const road =
      grid->find_path(grid->world_to_grid(from.x, from.z), end, walk.passability);
  bool const reaches_company =
      !road.empty() && std::max(std::abs(road.back().x - end.x),
                                std::abs(road.back().y - end.y)) <= k_road_end_cells;
  // Allow the longer route if a wall cuts him off from the company.
  if (!reaches_company ||
      (open_to_him(walk, from, goal) &&
       road_length(*grid, road) >
           planar_length(company - from) * k_road_detour_ratio + k_road_detour_slack)) {
    return goal;
  }
  if (auto const corner = round_cluster(walk, *grid, from, goal)) {
    return corner;
  }
  auto const point = [&](std::size_t index) {
    return on_the_ground(grid->path_waypoint_world_position(road[index]));
  };
  std::size_t ahead = std::min(road.size() - 1U, k_road_look_ahead_cells);
  // A step around a tree can put him just off the road. Prefer a clear
  // point ahead to the nearest cell behind him, or he can circle forever
  // between the same two cells on the way to a narrow entrance.
  while (ahead > 0U) {
    if (straight_to(point(ahead))) {
      return point(ahead);
    }
    --ahead;
  }
  // A road cell can lie inside a tree's clearance. Aiming at that cell
  // disables the corner detour because the obstacle holds the destination.
  // Aim beyond it and let the local walk find a way around the obstruction.
  if (!on_the_road) {
    return onto_the_road(walk, *grid, from).value_or(goal);
  }
  return road.size() > 1U ? std::optional(goal) : std::nullopt;
}

// The step along the face of what he touched, in whichever sense leads on down the
// road, for as long as that gets him anywhere.
auto step_past(const SlotWalk& walk,
               PlanarPoint from,
               PlanarPoint step,
               PlanarPoint pushed_to) -> std::optional<PlanarPoint> {
  PlanarPoint const push = pushed_to - (from + step);
  float const pushed = planar_length(push);
  if (pushed <= 1.0e-6F) {
    return std::nullopt;
  }
  PlanarPoint const face{.x = -push.z / pushed, .z = push.x / pushed};
  float const length = planar_length(step);
  float const sense = planar_dot(face, step) >= 0.0F ? length : -length;
  PlanarPoint const beside = from + face * sense;
  PlanarPoint const aside = no_longer_than(
      clear_place(walk.obstacles, beside, berth_of(walk)).value_or(beside) - from,
      length);
  bool const gains = planar_dot(aside, step) >= k_aside_progress * length * length;
  return gains ? std::optional(aside) : std::nullopt;
}

// A gap between passing wagons travels with them. Aim through the gap once
// abreast of it, or a soldier can chase its near corner the whole way down
// the road. The lead is for steering only. Every step still sweeps all boxes.
auto through_gap(const SlotWalk& walk,
                 PlanarPoint from,
                 PlanarPoint goal) -> std::optional<PlanarPoint> {
  const int probe = std::getenv("SOI_CONVOY") != nullptr ? std::atoi(std::getenv("SOI_CONVOY")) : 3;
  const float k_lead = probe == 1 ? 1.0F / 3.0F : probe == 2 ? 0.5F : probe == 4 ? 0.25F : 0.4F;
  constexpr float k_front_margin = 0.1F;
  float const berth = berth_of(walk);
  for (auto const& box : walk.moving_obstacles) {
    auto const here = box.local(from);
    auto const there = box.local(goal);
    float const side = box.half_x + berth;
    float const end = box.half_z + berth;
    if (std::abs(here.x) > side + 2.0F * berth ||
        std::abs(here.z) > end + 2.0F * k_min_berth || std::abs(there.x) < side ||
        (here.x * there.x > 0.0F && std::abs(here.x) >= side)) {
      continue;
    }
    // When walking against the traffic, let the wagon pass and take its rear.
    bool const crossing = here.z < -end + berth || here.z >= end - k_front_margin ||
                          std::abs(here.x) < side - k_obstacle_corner_margin;
    float const turn = there.z < here.z ? end : box.half_x;
    float const x = crossing ? there.x : here.x;
    float const z = crossing ? here.z : here.z - turn;
    float const across = std::copysign(side + k_obstacle_corner_margin, x);
    float const along = std::copysign(end + k_min_berth, z);
    auto const corner = box.world({.x = across, .z = along});
    if (clears_solids(walk, corner) && open_to_him(walk, from, corner)) {
      float const lead = crossing ? k_lead * planar_length(corner - from) : 0.0F;
      return corner + box.out_of_body(0.0F, lead);
    }
  }
  return std::nullopt;
}

// One tick of the way back: he turns to the road and runs along it, faster
// than the company marches, so the gap can only close. An obstacle beside the road
// turns him aside. Even a stale waypoint cannot lead him through a wall.
void rejoin_step(const SlotWalk& walk,
                 const Soldier& previous,
                 Soldier& soldier,
                 PlanarPoint waypoint,
                 const WalkTiming& timing) {
  float const dt = timing.dt;
  PlanarPoint const from = place_of(soldier);
  auto const corner = way_round_wall(walk, from, waypoint);
  auto const next = corner.value_or(waypoint);
  auto const detour = way_round_obstacle(walk, from, next);
  auto const gap = through_gap(walk, from, {.x = soldier.goal_x, .z = soldier.goal_z});
  PlanarPoint const target = gap.value_or(detour.value_or(next));
  // Keep the chosen corner as the current leg. Picking a new one every
  // tick can send a rider back and forth between two neighbouring props.
  if (!gap && (detour || corner)) {
    soldier.route_x = target.x;
    soldier.route_z = target.z;
    soldier.route_hold = k_road_look_seconds;
  }
  PlanarPoint const way = target - from;
  float const distance = planar_length(way);
  float const pace = rejoin_speed(walk, timing);
  float mobility = 1.0F;
  if (distance > 1.0e-4F) {
    float const road_yaw = yaw_degrees_from_direction(way.x, way.z);
    soldier.world_yaw = turn_yaw_toward(
        soldier.world_yaw,
        road_yaw,
        (walk.mounted ? k_mounted_turn_cap_degrees : k_rejoin_turn_degrees) * dt);
    mobility = pace_while_turning(soldier.world_yaw, road_yaw);
  }
  float const moving = planar_length(velocity_of(previous));
  float const speed =
      std::min(pace * mobility, moving + pace / k_rejoin_spur_seconds * dt);
  float const length = std::min(distance, speed * dt);
  if (length > 1.0e-5F) {
    PlanarPoint const ahead = way * (length / distance);
    auto const pushed = clear_place(walk.obstacles, from + ahead, berth_of(walk));
    bool const patient = previous.held_seconds < k_aside_patience;
    auto const aside =
        pushed && patient ? step_past(walk, from, ahead, *pushed) : std::nullopt;
    PlanarPoint const free = aside.value_or(ahead);
    PlanarPoint const step = step_clear_of_solids(walk, from, free);
    bool const loses_time =
        planar_dot(step, way) / distance < k_stranded_walk_progress * length;
    float const passed = pushed ? 0.0F : -dt;
    soldier.held_seconds =
        std::max(0.0F, previous.held_seconds + (loses_time ? dt : passed));
    soldier.world_x += step.x;
    soldier.world_z += step.z;
  }
  if (dt > 0.0F) {
    set_velocity(soldier, (place_of(soldier) - place_of(previous)) * (1.0F / dt));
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
                     Pathfinding* grid) -> std::optional<PlanarPoint> {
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
  bool const out_of_reach = walk.stair_foot ||
                            aim.slot_distance > rejoin_distance(walk) ||
                            previous.held_seconds >= k_rejoin_held_seconds;
  bool const back = aim.slot_distance <= k_back_in_ranks;
  if (back || !(previous.rejoining || out_of_reach)) {
    return std::nullopt;
  }
  PlanarPoint const from = place_of(soldier);
  PlanarPoint const leg{.x = previous.route_x, .z = previous.route_z};
  float const left = previous.route_hold - timing.dt;
  bool const same_route = !walk.stair_foot || (previous.goal_x == aim.goal.x &&
                                               previous.goal_z == aim.goal.z);
  bool const walking_a_leg = same_route && previous.rejoining && left > 0.0F &&
                             planar_length(leg - from) > k_road_point_reached;
  auto const waypoint =
      walking_a_leg ? std::optional(leg) : road_back(walk, from, aim.goal, grid);
  if (waypoint.has_value()) {
    soldier.rejoining = true;
    soldier.route_x = waypoint->x;
    soldier.route_z = waypoint->z;
    soldier.route_hold = walking_a_leg ? left : k_road_look_seconds;
  }
  return waypoint;
}

// A slot is re-placed every tick -- stepped aside for a tree, drawn back from a
// hill edge, moved off a neighbour's ground -- and any of those can change its
// mind between two ticks. The goal a soldier walks to is last tick's goal,
// carried along with the unit, and moved towards the new answer no faster than
// he can walk.
auto steady_goal(const SlotWalk& walk,
                 const Soldier& previous,
                 const WalkTiming& timing,
                 PlanarPoint goal) -> PlanarPoint {
  if (walk.worker || !previous.goal_valid || timing.dt <= 0.0F ||
      !walk.formation.motion_root_valid ||
      std::abs(company_turn(walk)) > k_goal_reface_degrees) {
    return goal;
  }
  Engine::Core::TransformComponent before = walk.actor;
  before.position.x = walk.formation.motion_root_x;
  before.position.z = walk.formation.motion_root_z;
  before.rotation.y = walk.formation.motion_root_yaw;
  auto const held = world_to_local(before, previous.goal_x, previous.goal_z);
  PlanarPoint const carried =
      on_the_ground(local_to_world(walk.actor, held.first, held.second));
  float const reach = std::max(k_goal_slew_floor, timing.max_speed) * timing.dt;
  PlanarPoint const jump = goal - carried;
  return planar_length(jump) > reach ? carried + no_longer_than(jump, reach) : goal;
}

auto aim_at_slot(const SlotWalk& walk,
                 const Soldier& previous,
                 const Soldier& soldier,
                 PlanarPoint slot,
                 const WalkTiming& timing,
                 Pathfinding* pathfinder) -> SlotAim {
  PlanarPoint const from = place_of(soldier);
  if (walk.stair_foot) {
    // The stair is a fixed entrance. Moving this goal with the ranks
    // above can strand the last soldier against the base of the wall.
    SlotAim aim;
    aim.goal = aim.destination = *walk.stair_foot;
    aim.way = aim.goal - from;
    aim.slot_distance = aim.distance = planar_length(aim.way);
    return aim;
  }
  PlanarPoint const place =
      slot + PlanarPoint{.x = soldier.crowd_offset_x, .z = soldier.crowd_offset_z};
  PlanarPoint const beside = beside_obstacles(walk, place, timing.dt);
  // Lateral clearance can switch sides on consecutive ticks. Keep this
  // separate from terrain constraints, which must track narrow gaps exactly.
  SlotAim aim;
  aim.avoiding = beside != place;
  auto const reserved = reserve_place(
      walk, &previous, pathfinder, on_company_ground(walk, pathfinder, beside));
  aim.goal = steady_goal(walk, previous, timing, reserved);
  // Smoothing can carry the last goal inside a wall. Pushing it back onto
  // the near face each tick strands the soldier there after the company
  // crosses. Follow the clear reservation and walk around the wall instead.
  if (aim.goal != reserved && !clears_solids(walk, aim.goal)) {
    aim.goal = reserved;
  }
  aim.slot_distance = planar_length(aim.goal - from);
  aim.obstructed = aim.goal != place || previous.relocation_blocked;
  aim.destination = aim.goal;
  if (walk.worker && pathfinder != nullptr) {
    auto const way = worker_way(walk, from, aim.goal, *pathfinder);
    aim.destination = way.next;
    aim.held_short = way.held_short;
  }
  if (auto const corner = way_round_wall(walk, from, aim.destination)) {
    aim.destination = *corner;
    aim.detoured = true;
  }
  if (auto const corner = way_round_obstacle(walk, from, aim.destination)) {
    aim.destination = *corner;
    aim.detoured = true;
    aim.avoiding = true;
  }
  aim.obstructed = aim.obstructed || aim.destination != aim.goal;
  aim.way = aim.destination - from;
  aim.distance = planar_length(aim.way);
  if (walk.walking_to_work_posts || aim.detoured) {
    return aim;
  }
  aim.heading_change = company_turn(walk);
  // The traversal slot already follows the company's turn. Its instantaneous
  // tangential velocity can alternate every tick in a crowd. Face along the
  // soldier's filtered travel and let the catch-up term lead him into the turn.
  aim.slot_velocity = timing.marching ? velocity_of(previous)
                                      : slot_velocity(walk, aim.destination, timing.dt);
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

// How strongly the others of his company who stand too near push him off his line, to
// his left or his right. He leans across his path: a neighbour ahead must never cancel
// or reverse the velocity towards this soldier's own slot.
auto lean_from_neighbours(const SlotWalk& walk,
                          const Soldier& soldier,
                          const SlotAim& aim) -> float {
  float const personal_space = personal_space_of(walk.spacing);
  float const clear_sq =
      personal_space * personal_space * k_squared_distance_clear_margin;
  float lean = 0.0F;
  for (const auto& neighbor : walk.formation.soldiers) {
    if (!neighbor.alive || !neighbor.world_motion_valid ||
        neighbor.slot_index == soldier.slot_index) {
      continue;
    }
    PlanarPoint const away = place_of(soldier) - place_of(neighbor);
    if (planar_dot(away, away) >= clear_sq) {
      continue;
    }
    float const separation = planar_length(away);
    if (separation > 0.001F && separation < personal_space) {
      float const lateral = (-aim.way.z * away.x + aim.way.x * away.z) /
                            std::max(0.001F, aim.distance * separation);
      float const side =
          std::abs(lateral) > 0.05F
              ? lateral
              : (soldier.slot_index < neighbor.slot_index ? -0.05F : 0.05F);
      lean += side * (1.0F - separation / personal_space);
    }
  }
  return std::clamp(lean, -0.45F, 0.45F);
}

// Which way he walks to catch up. In a turning company he follows the arc his place
// describes instead of cutting across the ranks.
auto catch_direction(const SlotWalk& walk,
                     const Soldier& soldier,
                     const SlotAim& aim) -> PlanarPoint {
  PlanarPoint catching =
      aim.distance > 0.0001F ? aim.way * (1.0F / aim.distance) : PlanarPoint{};
  PlanarPoint const radial = place_of(soldier) - company_place(walk);
  PlanarPoint const target = aim.destination - company_place(walk);
  float const radius = planar_length(radial);
  float const target_radius = planar_length(target);
  if (!walk.engaged && std::abs(aim.heading_change) > 0.05F && radius > 0.5F &&
      target_radius > 0.5F) {
    float const angle = std::atan2(radial.z * target.x - radial.x * target.z,
                                   planar_dot(radial, target));
    float const bend = std::clamp((std::abs(angle) - 0.20F) / 0.70F, 0.0F, 1.0F);
    float const sign = angle < 0.0F ? -1.0F : 1.0F;
    float const outward = std::clamp((target_radius - radius) / radius, -0.4F, 0.4F);
    PlanarPoint const arc =
        PlanarPoint{.x = radial.z, .z = -radial.x} * (sign / radius) +
        radial * (outward / radius);
    catching = catching + (arc - catching) * bend;
  }
  float const lean = lean_from_neighbours(walk, soldier, aim);
  catching = catching + PlanarPoint{.x = -catching.z, .z = catching.x} * lean;
  float const length = planar_length(catching);
  return length > 0.0001F ? catching * (1.0F / length) : catching;
}

auto plan_steering(const SlotWalk& walk,
                   const Soldier& soldier,
                   const SlotAim& aim,
                   PlanarPoint catching,
                   const WalkTiming& timing) -> Steering {
  float const catch_up_cap =
      std::max(1.0F, walk.march_speed * 0.6F) * (0.94F + timing.variation * 0.12F);
  float const catch_up_speed = std::min(catch_up_cap, aim.distance * 4.0F);
  PlanarPoint const desired =
      no_longer_than(aim.slot_velocity + catching * catch_up_speed, timing.max_speed);

  Steering steering;
  steering.desired = desired;
  float const facing_speed =
      walk.worker && aim.distance > k_slot_settle_distance ? 0.01F : 0.25F;
  steering.travel_yaw = planar_length(desired) > facing_speed
                            ? yaw_degrees_from_direction(desired.x, desired.z)
                            : timing.desired_facing;
  steering.facing_target = walk.engaged ? timing.desired_facing : steering.travel_yaw;
  steering.responding = soldier.turn_response_remaining <= 0.0F;
  steering.acceleration_step =
      timing.max_speed / (walk.mounted ? 0.45F : 0.28F) * timing.dt;
  return steering;
}

void steer_mounted(Soldier& soldier,
                   const SlotAim& aim,
                   const Steering& steering,
                   const WalkTiming& timing) {
  // Back onto a nearby slot behind the horse without wheeling around.
  // At a crawl travel_yaw already faces the ranks. The last few centimetres
  // can still be behind him, so use the direction he actually wants to go.
  auto const facing = direction_from_yaw_degrees(timing.desired_facing);
  bool const backs_up = steering.responding &&
                        aim.distance < k_mounted_slot_behind_distance &&
                        planar_dot(steering.desired, facing) <
                            std::cos(radians(k_mounted_slot_behind_degrees)) *
                                planar_length(steering.desired);
  PlanarPoint const rides = velocity_of(soldier);
  if (steering.responding) {
    float const arc_rate = planar_length(rides) / k_mounted_turn_radius * 180.0F /
                           std::numbers::pi_v<float>;
    float const turn_rate =
        std::clamp(arc_rate, k_mounted_pivot_degrees, k_mounted_turn_cap_degrees) *
        (0.85F + timing.variation * 0.30F);
    soldier.world_yaw =
        turn_yaw_toward(soldier.world_yaw,
                        backs_up ? timing.desired_facing : steering.facing_target,
                        turn_rate * timing.dt);
  }
  // A horse gathers speed ahead and only edges to the side or backwards.
  PlanarPoint const ahead = direction_from_yaw_degrees(soldier.world_yaw);
  PlanarPoint const beside{.x = ahead.z, .z = -ahead.x};
  PlanarPoint const wants = steering.responding ? steering.desired : rides;
  auto const eased = [limit = steering.acceleration_step](float now, float wanted) {
    return now + std::clamp(wanted - now, -limit, limit);
  };
  float const slowest = backs_up ? -k_mounted_sidestep_speed : 0.0F;
  float const forward = eased(std::max(slowest, planar_dot(rides, ahead)),
                              std::max(slowest, planar_dot(wants, ahead)));
  float const sideways = eased(planar_dot(rides, beside),
                               std::clamp(planar_dot(wants, beside),
                                          -k_mounted_sidestep_speed,
                                          k_mounted_sidestep_speed));
  set_velocity(soldier, ahead * forward + beside * sideways);
}

void steer_on_foot(const SlotWalk& walk,
                   Soldier& soldier,
                   const Steering& steering,
                   const WalkTiming& timing) {
  if (!steering.responding) {
    return;
  }
  // Ease into a heading at the same rate on short and long ticks. A
  // linear gain can take the entire correction on a single hillside step
  // and make the soldier turn back and forth after every small detour.
  float const off =
      std::abs(signed_yaw_delta(soldier.world_yaw, steering.facing_target));
  float const turn_limit =
      (walk.mounted ? 125.0F : 185.0F) * (0.85F + timing.variation * 0.30F);
  float const eased = off * (1.0F - std::exp(-timing.dt * k_facing_ease_gain));
  soldier.world_yaw = turn_yaw_toward(
      soldier.world_yaw,
      steering.facing_target,
      std::clamp(eased, k_facing_ease_floor * timing.dt, turn_limit * timing.dt));
  float const mobility =
      walk.engaged ? 1.0F : pace_while_turning(soldier.world_yaw, steering.travel_yaw);
  PlanarPoint const walks = velocity_of(soldier);
  set_velocity(soldier,
               walks + no_longer_than(steering.desired * mobility - walks,
                                      steering.acceleration_step));
}

// The step of a man whose place the march itself draws: straight there, as fast as he
// may catch up.
auto authored_step(const Soldier& soldier,
                   const SlotAim& aim,
                   const WalkTiming& timing) -> PlanarPoint {
  float const pace = timing.max_speed * k_obstacle_catch_up_ratio * timing.dt;
  float const carried = aim.obstructed ? 0.0F : timing.root_travel;
  float const in_step = std::clamp((k_stranded_distance - aim.distance) /
                                       (k_stranded_distance - k_straggler_distance),
                                   0.0F,
                                   1.0F);
  float const limit = std::max(carried, pace) + std::min(carried, pace) * in_step;
  PlanarPoint const step = no_longer_than(aim.way, limit);
  bool const settling = aim.obstructed && aim.distance < k_slot_settle_distance;
  if (!timing.marching || !(aim.avoiding || settling)) {
    return step;
  }
  // Ease sidesteps and small corrections before collision checks. A man
  // held behind at a narrow passage still needs the full catch-up step.
  float const weight = 1.0F - std::exp(-timing.dt / k_obstacle_step_smoothing_seconds);
  PlanarPoint const last = velocity_of(soldier) * timing.dt;
  return no_longer_than(last + (step - last) * weight, std::min(limit, aim.distance));
}

auto plan_step(const SlotWalk& walk,
               const Soldier& soldier,
               const SlotAim& aim,
               const WalkTiming& timing) -> StepPlan {
  if (walk.position_is_authored) {
    return {.step = authored_step(soldier, aim, timing)};
  }
  float const slot_speed = planar_length(aim.slot_velocity);
  bool const nearly_there =
      !aim.detoured &&
      planar_length(soldier.crowd_offset_x, soldier.crowd_offset_z) <
          k_crowd_offset_settled &&
      aim.distance > 0.0001F && aim.distance < k_slot_settle_distance &&
      (!walk.mounted || slot_speed < k_mounted_settle_slot_speed);
  if (!nearly_there) {
    return {.step = velocity_of(soldier) * timing.dt};
  }
  float const limit =
      (slot_speed + timing.max_speed * k_obstacle_catch_up_ratio) * timing.dt;
  return {.step = no_longer_than(aim.way, limit), .settled = aim.distance <= limit};
}

// Builders go to work at their own pace. Nobody else is held to one.
auto at_his_pace(const SlotWalk& walk, PlanarPoint step, float dt) -> PlanarPoint {
  if (!walk.worker) {
    return step;
  }
  float const pace = std::max(walk.march_speed, walk.squad_speed) *
                     (walk.walking_to_work_posts ? 1.0F : 1.2F);
  return no_longer_than(step, pace * dt);
}

// A step that would end nearer than this to one of these things ends beside it instead.
// Nothing if that leads onto a slope or only deeper in.
auto step_beside(Boxes things,
                 float berth,
                 PlanarPoint from,
                 PlanarPoint step,
                 const Pathfinding* pathfinder,
                 const WalkTiming& timing) -> std::optional<PlanarPoint> {
  auto const clear = clear_place(things, from + step, berth);
  if (!clear.has_value()) {
    return step;
  }
  float const limit = std::max(
      planar_length(step), timing.max_speed * k_obstacle_catch_up_ratio * timing.dt);
  PlanarPoint const out = no_longer_than(*clear - from, limit);
  PlanarPoint const landing = from + out;
  bool const onto_slope =
      pathfinder != nullptr && !terrain_walkable_at(*pathfinder, landing.x, landing.z);
  bool const deeper = deepest_overlap(things, landing, berth) >
                      deepest_overlap(things, from, berth) + 1.0e-4F;
  return onto_slope || deeper ? std::nullopt : std::optional(out);
}

// The step is held to exactly what the goal was held to: terrain, obstacles
// and walls at a soldier's own size. The navigation grid is the
// company's ground, drawn with a company's berth; holding a single rider's
// step to it left him creeping at a cell edge short of a place it allowed.
auto constrained_step(const SlotWalk& walk,
                      PlanarPoint from,
                      PlanarPoint step,
                      const Pathfinding* pathfinder,
                      const WalkTiming& timing) -> PlanarPoint {
  if (pathfinder != nullptr && !walk.on_open_terrain(from + step)) {
    constrain_step_to_terrain(
        *pathfinder, from.x, from.z, step.x, step.z, walk.footing);
  }
  float const berth = berth_of(walk);
  step = step_beside(walk.obstacles, berth, from, step, pathfinder, timing)
             .value_or(PlanarPoint{});
  return step_clear_of_solids(walk, from, step);
}

// How long he has been held short of his place, whatever the reason: when what is left
// of his step hardly carries him towards where he was sent. That is all the road back
// needs to know.
auto held_short_for(const SlotWalk& walk,
                    const Soldier& previous,
                    const SlotAim& aim,
                    float wanted,
                    PlanarPoint step,
                    float dt) -> float {
  float const progress =
      aim.distance > 1.0e-4F ? planar_dot(step, aim.way) / aim.distance : 0.0F;
  float const expected =
      std::min(aim.distance, std::max(wanted, k_expected_walk_speed * dt));
  bool const held_up = !walk.worker && aim.slot_distance > k_straggler_distance &&
                       progress < k_stranded_walk_progress * expected;
  // Counted no further than the road back needs: a man the road cannot help
  // (he stands at his company's centre, his place across a wall) is then a
  // soldier who has stopped changing, and his company can be left at rest.
  return held_up ? std::min(previous.held_seconds + dt, k_rejoin_held_seconds)
                 : std::max(0.0F, previous.held_seconds - k_held_forgiveness * dt);
}

// How fast he is seen to go once the step is made.
auto drawn_velocity(const SlotWalk& walk,
                    const Soldier& previous,
                    const SlotAim& aim,
                    const StepPlan& plan,
                    float dt) -> PlanarPoint {
  PlanarPoint const made = plan.settled ? aim.slot_velocity : plan.step * (1.0F / dt);
  if (!walk.position_is_authored) {
    return made;
  }
  float const blend = std::min(1.0F, dt / k_authored_velocity_smoothing_seconds);
  PlanarPoint const eased =
      velocity_of(previous) + (made - velocity_of(previous)) * blend;
  bool const stands = planar_length(plan.step) < k_standing_speed * dt &&
                      planar_length(eased) < k_standing_speed;
  return stands ? PlanarPoint{} : eased;
}

void take_step(const SlotWalk& walk,
               const Soldier& previous,
               Soldier& soldier,
               StepPlan plan,
               const SlotAim& aim,
               const Pathfinding* pathfinder,
               const WalkTiming& timing) {
  float const dt = timing.dt;
  PlanarPoint const planned = plan.step;
  plan.step = constrained_step(walk, place_of(soldier), planned, pathfinder, timing);
  soldier.relocation_blocked =
      soldier.relocation_blocked || aim.held_short || plan.step != planned;
  soldier.held_seconds =
      held_short_for(walk, previous, aim, planar_length(planned), plan.step, dt);
  soldier.world_x += plan.step.x;
  soldier.world_z += plan.step.z;
  if (dt > 0.0F) {
    set_velocity(soldier, drawn_velocity(walk, previous, aim, plan, dt));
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
                            PlanarPoint stood,
                            const WalkTiming& timing) {
  float const remaining = planar_length(aim.destination - place_of(soldier));
  float const facing_error =
      std::abs(signed_yaw_delta(soldier.world_yaw, timing.desired_facing));
  soldier.reforming = remaining > 0.06F || facing_error > 5.0F ||
                      planar_length(place_of(soldier) - stood) > 0.001F;
  if (std::abs(aim.heading_change) < 0.05F && remaining < 0.08F &&
      facing_error < 3.0F) {
    soldier.turning = false;
  }
}

} // namespace

void walk_formation_slot(const SlotWalk& walk,
                         const Soldier* previous,
                         Soldier& soldier) {
  auto* pathfinder = NavGrid::get_pathfinder();
  PlanarPoint const slot = on_company_ground(
      walk,
      pathfinder,
      on_the_ground(local_to_world(walk.actor, soldier.local_x, soldier.local_z)));
  WalkTiming const timing = measure_timing(walk, previous, soldier);
  if (timing.reset || (walk.external_reform && !walk.worker)) {
    auto const beside = clear_place(walk.obstacles, slot, berth_of(walk));
    auto place = reserve_place(
        walk, previous, pathfinder, clear_of_walls(walk, beside.value_or(slot)));
    if (!timing.reset) {
      auto const from = clear_of_walls(walk, place_of(*previous));
      place = from + step_clear_of_solids(walk, from, place - from);
    }
    snap_to_slot(previous, soldier, place, timing);
    soldier.goal_x = place.x;
    soldier.goal_z = place.z;
    soldier.goal_valid = true;
    auto const local = world_to_local(walk.actor, place.x, place.z);
    soldier.local_x = local.first;
    soldier.local_z = local.second;
    return;
  }

  inherit_previous_motion(*previous, soldier);
  // A new building can cover an existing slot. Start from the nearest
  // free face, even when the company itself did not move.
  auto start = clear_of_walls(walk, place_of(*previous));
  // A wagon can roll into him even while he waits to turn.
  if (auto const free = clear_place(walk.moving_obstacles, start, berth_of(walk))) {
    auto const step = no_longer_than(*free - start, timing.max_speed * timing.dt);
    start = start + step_clear_of_solids(walk, start, step);
  }
  soldier.world_x = start.x;
  soldier.world_z = start.z;
  step_aside(walk, *previous, soldier, timing.dt);
  SlotAim const aim = aim_at_slot(walk, *previous, soldier, slot, timing, pathfinder);
  soldier.goal_x = aim.goal.x;
  soldier.goal_z = aim.goal.z;
  soldier.goal_valid = true;

  if (auto const waypoint =
          rejoin_waypoint(walk, *previous, soldier, aim, timing, pathfinder)) {
    rejoin_step(walk, *previous, soldier, *waypoint, timing);
    write_local_frame(walk, *previous, soldier);
    return;
  }

  begin_turn_response(walk, soldier, aim, timing);
  Steering const steering =
      plan_steering(walk, soldier, aim, catch_direction(walk, soldier, aim), timing);
  if (walk.mounted && !walk.engaged) {
    steer_mounted(soldier, aim, steering, timing);
  } else {
    steer_on_foot(walk, soldier, steering, timing);
  }
  StepPlan plan = plan_step(walk, soldier, aim, timing);
  plan.step = at_his_pace(walk, plan.step, timing.dt);
  take_step(walk, *previous, soldier, plan, aim, pathfinder, timing);
  write_local_frame(walk, *previous, soldier);
  update_reforming_flags(soldier, aim, place_of(*previous), timing);
}

} // namespace Game::Systems::Combat
