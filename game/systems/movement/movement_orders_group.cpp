#include "movement_orders_group.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

#include "core/component_gameplay.h"
#include "core/world.h"
#include "movement_orders_assignment.h"
#include "movement_orders_prepared.h"
#include "movement_orders_targets.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"
#include "systems/navigation/route_corridor_planner.h"
#include "units/spawn_type.h"
#include "util/planar_vector.h"

namespace Game::Systems {

using namespace MovementTargeting;

namespace {

constexpr float k_own_route_detour = 1.35F;
constexpr float k_own_route_slack_metres = 2.0F;

} // namespace

struct MovementSystem::GroupIssue::GroupRoute {
  Road road;
  QVector3D slot_center;
  QVector3D right;
};

auto MovementSystem::GroupIssue::prepare_all(
    Engine::Core::World& world,
    const std::vector<Engine::Core::EntityID>& units,
    const std::vector<QVector3D>& targets,
    const CommandService::MoveOptions& options) -> std::vector<PreparedMove> {
  std::vector<PreparedMove> prepared;
  prepared.reserve(units.size());
  for (std::size_t i = 0; i < units.size(); ++i) {
    prepared.push_back(prepare_move(world, units[i], targets[i], options));
  }
  return prepared;
}

void MovementSystem::GroupIssue::declare_group_pace(
    Engine::Core::World& world, std::vector<PreparedMove>& prepared) {
  float declared_group_pace = std::numeric_limits<float>::max();
  for (auto const& move : prepared) {
    const auto* unit =
        move.entity != nullptr
            ? world.try_get<Engine::Core::UnitComponent>(move.entity->get_id())
            : nullptr;
    if (move.movement != nullptr && unit != nullptr && unit->speed > 0.0F) {
      declared_group_pace = std::min(declared_group_pace, unit->speed);
    }
  }
  if (!std::isfinite(declared_group_pace)) {
    return;
  }
  for (auto& move : prepared) {
    if (move.movement != nullptr) {
      move.movement->declared_group_pace = declared_group_pace;
    }
  }
}

void MovementSystem::GroupIssue::route_individually(
    Engine::Core::World& world,
    std::vector<PreparedMove>& prepared,
    const std::vector<QVector3D>& targets) {
  for (std::size_t i = 0; i < prepared.size(); ++i) {
    if (prepared[i].is_ready()) {
      MovementSystem::Assignment::send(world, *prepared[i].entity, targets[i]);
    }
  }
}

auto MovementSystem::GroupIssue::plan_group_route(
    Pathfinding& pathfinder,
    const std::vector<PreparedMove>& prepared,
    const std::vector<QVector3D>& targets) -> GroupRoute {
  auto group_passability = Pathfinding::Passability::Light;
  float group_clearance = 0.0F;
  for (auto const& move : prepared) {
    if (move.movement != nullptr && !move.movement->get_can_enter_forest()) {
      group_passability = Pathfinding::Passability::Heavy;
    }
    if (move.movement != nullptr) {
      group_clearance = std::max(group_clearance, move.traveller.clearance);
    }
  }

  std::vector<std::size_t> canonical_members;
  canonical_members.reserve(prepared.size());
  for (std::size_t index = 0; index < prepared.size(); ++index) {
    if (prepared[index].is_ready()) {
      canonical_members.push_back(index);
    }
  }
  std::sort(canonical_members.begin(),
            canonical_members.end(),
            [&](std::size_t lhs, std::size_t rhs) {
              return prepared[lhs].entity->get_id() < prepared[rhs].entity->get_id();
            });

  QVector3D group_start;
  QVector3D group_target;
  for (std::size_t const index : canonical_members) {
    group_start += QVector3D(prepared[index].transform->position.x,
                             0.0F,
                             prepared[index].transform->position.z);
    group_target += targets[index];
  }
  float const member_count = static_cast<float>(canonical_members.size());
  group_start /= member_count;
  group_target /= member_count;
  GroupRoute route;
  route.slot_center = group_target;
  group_start = NavGrid::snap_to_walkable_ground(group_start, 16);
  group_target = NavGrid::snap_to_walkable_ground(group_target, 16);
  route.road = RouteCorridorPlanner::lay(
      pathfinder,
      group_start,
      group_target,
      {.passability = group_passability,
       .clearance = group_clearance,
       .doors_of = prepared[canonical_members.front()].traveller.doors_of});

  // Lanes are measured across the direction of the whole march, not across
  // the road's last leg: a road that ends by turning along the line
  // (out through a gap, then sideways to the destination) would otherwise
  // project every troop of a broad line onto the middle and file the
  // whole army through in single file, and a sharp last turn would swap
  // left and right so the lanes crossed.
  QVector3D const travel = group_target - group_start;
  bool const leads_away =
      Game::Systems::planar_length(travel.x(), travel.z()) > 1.0F || route.road.empty();
  route.right = leads_away ? QVector3D(travel.z(), 0.0F, -travel.x()).normalized()
                           : route.road.back().right;
  return route;
}

class MovementSystem::GroupIssue::MemberRouter {
public:
  MemberRouter(Engine::Core::World& world,
               Pathfinding& pathfinder,
               const GroupRoute& route,
               const CommandService::MoveOptions& options)
      : m_world(world)
      , m_pathfinder(pathfinder)
      , m_route(route)
      , m_options(options)
      , m_later(world.get_system<MovementSystem>()) {}

  void route(PreparedMove& move, const QVector3D& target) {
    QVector3D const current(
        move.transform->position.x, 0.0F, move.transform->position.z);
    QVector3D const place =
        resolve_walkable_target_toward(target, current, move.traveller.passability);

    auto road = MovementSystem::Assignment::road_out_of_a_seal(
        m_pathfinder, current, *move.movement, place, move.traveller.doors_of);
    bool const is_sealed_in = !road.corners.empty();
    if (road.corners.empty()) {
      road.corners = its_own_way(move, current, place);
    }
    if (road.corners.empty()) {
      road.corners = beside_the_others(move, current, place);
    }
    if (road.corners.empty()) {
      search_for_road(move, current, target);
      return;
    }
    move.movement->send_to(on_the_ground(is_sealed_in ? target : place));
    move.movement->take_road(MovementSystem::Assignment::lay(current, road));
  }

private:
  // Not much longer than the straight line, or there is no point in leaving the others.
  auto its_own_way(const PreparedMove& move,
                   const QVector3D& current,
                   const QVector3D& place) -> std::vector<QVector3D> {
    bool const straight_to_its_place =
        m_options.kind == MoveOrderKind::FormationMove &&
        is_direct_path_walkable(
            current, place, move.traveller.passability, move.traveller.clearance);
    if (!straight_to_its_place && !m_options.prefer_own_routes) {
      return {};
    }
    auto corners =
        RouteCorridorPlanner::plan(m_pathfinder, current, place, move.traveller);
    float length = 0.0F;
    QVector3D previous = current;
    for (const auto& corner : corners) {
      length += planar_length(on_the_ground(corner - previous));
      previous = corner;
    }
    float const longest =
        planar_length(on_the_ground(place - current)) * k_own_route_detour +
        k_own_route_slack_metres;
    return length <= longest ? corners : std::vector<QVector3D>{};
  }

  auto beside_the_others(const PreparedMove& move,
                         const QVector3D& current,
                         const QVector3D& place) -> std::vector<QVector3D> {
    float const offset =
        QVector3D::dotProduct(place - m_route.slot_center, m_route.right);
    return RouteCorridorPlanner::plan_beside(
        m_pathfinder, m_route.road, current, place, offset, move.traveller);
  }

  // A few of them at once. The others get theirs in the next ticks.
  void search_for_road(PreparedMove& move,
                       const QVector3D& current,
                       const QVector3D& target) {
    bool const is_direct = is_direct_path_walkable(
        current, target, move.traveller.passability, move.traveller.clearance);
    if (is_direct || m_later == nullptr ||
        m_searches < MovementSystem::k_searches_per_tick) {
      MovementSystem::Assignment::send(m_world, *move.entity, target);
      m_searches += is_direct ? 0U : 1U;
      return;
    }
    move.movement->leave_road();
    move.movement->send_to(on_the_ground(target));
    m_later->look_for_a_road_later(move.entity->get_id());
  }

  Engine::Core::World& m_world;
  Pathfinding& m_pathfinder;
  const GroupRoute& m_route;
  const CommandService::MoveOptions& m_options;
  MovementSystem* m_later;
  std::size_t m_searches{0};
};

void MovementSystem::GroupIssue::issue(Engine::Core::World& world,
                                       const std::vector<Engine::Core::EntityID>& units,
                                       const std::vector<QVector3D>& targets,
                                       const CommandService::MoveOptions& options) {
  if (units.size() != targets.size() || units.empty()) {
    return;
  }

  std::vector<PreparedMove> prepared = prepare_all(world, units, targets, options);
  declare_group_pace(world, prepared);

  // Flyers keep the company's pace and destination slots but take no space in
  // its ground corridor. Keep the indices aligned with the supplied targets.
  for (std::size_t i = 0; i < prepared.size(); ++i) {
    auto const* unit = world.try_get<Engine::Core::UnitComponent>(units[i]);
    if (prepared[i].is_ready() && unit != nullptr &&
        Game::Units::is_flying(unit->spawn_type)) {
      Assignment::send(world, *prepared[i].entity, targets[i]);
      prepared[i] = {};
    }
  }

  auto* pathfinder = NavGrid::get_pathfinder();
  std::size_t member = 0;
  bool const somebody_climbs =
      std::ranges::any_of(prepared, [&](const PreparedMove& move) {
        auto const& target = targets[member++];
        return move.is_ready() && MovementSystem::Assignment::goes_over_a_wall(
                                      world, *move.entity, target);
      });
  if (pathfinder == nullptr || units.size() < 2U || somebody_climbs ||
      std::ranges::none_of(prepared, &PreparedMove::is_ready)) {
    route_individually(world, prepared, targets);
    return;
  }

  GroupRoute const route = plan_group_route(*pathfinder, prepared, targets);
  MemberRouter router(world, *pathfinder, route, options);
  for (std::size_t i = 0; i < prepared.size(); ++i) {
    if (prepared[i].is_ready()) {
      router.route(prepared[i], targets[i]);
    }
  }
}

} // namespace Game::Systems
