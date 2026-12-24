#include "gate_service.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <utility>
#include <vector>

#include "core/ambient_session.h"
#include "core/entity.h"
#include "core/wall_walk_geometry.h"
#include "core/world.h"
#include "nav_grid.h"
#include "navigation_service.h"
#include "pathfinding.h"
#include "systems/building_collision_registry.h"
#include "systems/owner_registry.h"

namespace Game::Systems {

namespace {

using Engine::Core::GateComponent;
using Engine::Core::PendingRemovalComponent;
using Engine::Core::TransformComponent;
using Engine::Core::UnitComponent;

auto blocker_storage() -> std::vector<GateBlocker>& {
  return NavigationService::active().gate_blockers();
}

auto crosses(const GateBlocker& gate,
             const QVector3D& from,
             const QVector3D& to) -> bool {
  float t_enter = 0.0F;
  float t_exit = 1.0F;
  auto const slab = [&](float start, float end, float min_bound, float max_bound) {
    constexpr float k_epsilon = 1.0e-5F;
    float const delta = end - start;
    if (std::abs(delta) <= k_epsilon) {
      return start >= min_bound && start <= max_bound;
    }
    auto const [t0, t1] =
        std::minmax({(min_bound - start) / delta, (max_bound - start) / delta});
    t_enter = std::max(t_enter, t0);
    t_exit = std::min(t_exit, t1);
    return t_enter <= t_exit;
  };
  return slab(from.x(), to.x(), gate.min_x, gate.max_x) &&
         slab(from.z(), to.z(), gate.min_z, gate.max_z);
}

auto same_blocker(const GateBlocker& lhs, const GateBlocker& rhs) -> bool {
  return lhs.min_x == rhs.min_x && lhs.max_x == rhs.max_x && lhs.min_z == rhs.min_z &&
         lhs.max_z == rhs.max_z && lhs.owner_id == rhs.owner_id &&
         lhs.entity_id == rhs.entity_id;
}

auto hanging_grates(const GateComponent& gate,
                    const TransformComponent& transform) -> Mass {
  auto grates = WallWalk::grates(
      GateComponent::road(transform.rotation.y),
      WallWalk::portcullis_lift(WallWalk::k_gatehouse, gate.open_amount));
  grates.ground =
      grates.ground.moved({.x = transform.position.x, .z = transform.position.z});
  grates.bottom += transform.position.y;
  grates.top += transform.position.y;
  return grates;
}

void publish_navigation_blocker_change(std::span<const GateBlocker> previous,
                                       std::span<const GateBlocker> current) {
  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder == nullptr) {
    return;
  }
  const auto mark = [pathfinder](const GateBlocker& blocker) {
    pathfinder->mark_building_region_dirty((blocker.min_x + blocker.max_x) * 0.5F,
                                           (blocker.min_z + blocker.max_z) * 0.5F,
                                           blocker.max_x - blocker.min_x,
                                           blocker.max_z - blocker.min_z);
  };
  for (const auto& blocker : previous) {
    mark(blocker);
  }
  for (const auto& blocker : current) {
    mark(blocker);
  }
  const auto released =
      std::find_if(previous.begin(), previous.end(), [&current](const auto& blocker) {
        return std::none_of(
            current.begin(), current.end(), [&blocker](const auto& now) {
              return same_blocker(blocker, now);
            });
      });
  if (released != previous.end()) {
    pathfinder->mark_obstruction_released_at((released->min_x + released->max_x) * 0.5F,
                                             (released->min_z + released->max_z) *
                                                 0.5F);
  }
}

} // namespace

auto GateService::structure_extent(float rotation_y) -> GateExtent {
  const bool spans_x = GateComponent::spans_x_axis(rotation_y);
  return {.half_x = spans_x ? WallWalk::k_gatehouse.half_span()
                            : GateComponent::k_cross_half_extent,
          .half_z = spans_x ? GateComponent::k_cross_half_extent
                            : WallWalk::k_gatehouse.half_span()};
}

auto GateService::passage_extent(float rotation_y) -> GateExtent {
  const bool spans_x = GateComponent::spans_x_axis(rotation_y);
  return {.half_x = spans_x ? WallWalk::k_gatehouse.passage_half
                            : GateComponent::k_cross_half_extent,
          .half_z = spans_x ? GateComponent::k_cross_half_extent
                            : WallWalk::k_gatehouse.passage_half};
}

auto GateService::lane_half_width() -> float {
  auto* pathfinder = NavGrid::get_pathfinder();
  constexpr float k_fallback_cell_size = 1.0F;
  const float cell_size =
      pathfinder != nullptr ? pathfinder->grid_cell_size() : k_fallback_cell_size;
  return cell_size * 0.5F;
}

auto GateService::lane_center(float center_x, float center_z) -> QVector3D {
  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder == nullptr) {
    return {center_x, 0.0F, center_z};
  }
  return pathfinder->grid_to_world(pathfinder->world_to_grid(center_x, center_z));
}

auto GateService::lane_extent(float rotation_y) -> GateExtent {
  const bool spans_x = GateComponent::spans_x_axis(rotation_y);
  const float lane_half = lane_half_width();

  const float crossing_half = GateComponent::k_cross_half_extent +
                              BuildingCollisionRegistry::get_grid_padding();
  return {.half_x = spans_x ? lane_half : crossing_half,
          .half_z = spans_x ? crossing_half : lane_half};
}

auto GateService::passage_blocker_bounds(float center_x,
                                         float center_z,
                                         float rotation_y) -> WorldRect {
  const QVector3D lane = lane_center(center_x, center_z);
  const float lane_half = lane_half_width();
  const bool spans_x = GateComponent::spans_x_axis(rotation_y);

  const float half_x = spans_x ? lane_half : GateComponent::k_cross_half_extent;
  const float half_z = spans_x ? GateComponent::k_cross_half_extent : lane_half;
  const float axis_x = spans_x ? lane.x() : center_x;
  const float axis_z = spans_x ? center_z : lane.z();

  return {.min_x = axis_x - half_x,
          .max_x = axis_x + half_x,
          .min_z = axis_z - half_z,
          .max_z = axis_z + half_z};
}

auto GateService::is_gate(const Engine::Core::Entity& entity) -> bool {
  return entity.get_component<GateComponent>() != nullptr;
}

auto GateService::serves_owner(const Engine::Core::World& world,
                               int gate_owner_id,
                               int unit_owner_id) -> bool {
  if (gate_owner_id <= 0 || unit_owner_id <= 0) {
    return false;
  }
  return Game::Session::services_for(world).owners->are_allies(gate_owner_id,
                                                               unit_owner_id);
}

auto GateService::opens_for(const GateBlocker& gate, int owner_id) -> bool {
  return gate.owner_id > 0 && owner_id > 0 &&
         OwnerRegistry::instance().are_allies(gate.owner_id, owner_id);
}

auto GateService::gate_at(Engine::Core::World& world,
                          Engine::Core::EntityID entity_id) -> Engine::Core::Entity* {
  auto* entity = world.get_entity(entity_id);
  if (entity == nullptr || entity->get_component<GateComponent>() == nullptr) {
    return nullptr;
  }
  return entity;
}

void GateService::refresh_blockers(Engine::Core::World& world) {
  auto& storage = blocker_storage();
  std::vector<GateBlocker> refreshed;

  for (auto [entity_id, gate, transform, unit] :
       world.view<GateComponent, TransformComponent, UnitComponent>()) {
    if (world.has<PendingRemovalComponent>(entity_id)) {
      continue;
    }

    if (unit.health <= 0 || !gate.blocks_movement()) {
      continue;
    }

    const auto bounds = passage_blocker_bounds(
        transform.position.x, transform.position.z, transform.rotation.y);

    refreshed.push_back(GateBlocker{
        .min_x = bounds.min_x,
        .max_x = bounds.max_x,
        .min_z = bounds.min_z,
        .max_z = bounds.max_z,
        .owner_id = unit.owner_id,
        .entity_id = entity_id,
        .grates = hanging_grates(gate, transform),
    });
  }

  const auto previous = std::exchange(storage, std::move(refreshed));
  if (!std::ranges::equal(previous, storage, same_blocker)) {
    publish_navigation_blocker_change(previous, storage);
  }
}

void GateService::clear_blockers() {
  auto& storage = blocker_storage();
  if (storage.empty()) {
    return;
  }
  const std::vector<GateBlocker> previous = std::move(storage);
  storage.clear();
  publish_navigation_blocker_change(previous, {});
}

auto GateService::blockers() -> const std::vector<GateBlocker>& {
  return blocker_storage();
}

auto GateService::blocks_move(const QVector3D& current,
                              const QVector3D& target) -> bool {
  const auto& storage = blocker_storage();
  if (storage.empty()) {
    return false;
  }

  for (const auto& blocker : storage) {
    if (!blocker.contains(target.x(), target.z())) {
      continue;
    }
    if (blocker.contains(current.x(), current.z())) {
      continue;
    }
    return true;
  }

  return false;
}

auto GateService::blocks_line(const QVector3D& from, const QVector3D& to) -> bool {
  return std::ranges::any_of(blocker_storage(), [&](const GateBlocker& gate) {
    return !gate.contains(from.x(), from.z()) && !gate.contains(to.x(), to.z()) &&
           crosses(gate, from, to);
  });
}

auto GateService::gate_between(const QVector3D& outside,
                               const QVector3D& inside,
                               int side) -> Engine::Core::EntityID {
  auto* pathfinder = NavGrid::get_pathfinder();
  if (pathfinder == nullptr) {
    return Engine::Core::NULL_ENTITY;
  }
  Engine::Core::EntityID outermost = Engine::Core::NULL_ENTITY;
  QVector3D at = inside;
  for (const auto& cell :
       pathfinder->find_path(NavGrid::world_to_grid(inside.x(), inside.z()),
                             NavGrid::world_to_grid(outside.x(), outside.z()),
                             Pathfinding::Passability::Light,
                             0.0F,
                             side)) {
    QVector3D const next = NavGrid::grid_to_world(cell);
    for (const auto& gate : blocker_storage()) {
      if (opens_for(gate, side) && crosses(gate, at, next)) {
        outermost = gate.entity_id;
      }
    }
    at = next;
  }
  return outermost;
}

auto GateService::set_manual_mode(Engine::Core::Entity& gate, ManualMode mode) -> bool {
  auto* component = gate.get_component<GateComponent>();
  if (component == nullptr || component->manual_mode == mode) {
    return false;
  }
  component->manual_mode = mode;
  return true;
}

auto GateService::cycle_manual_mode(Engine::Core::Entity& gate) -> ManualMode {
  auto* component = gate.get_component<GateComponent>();
  if (component == nullptr) {
    return ManualMode::Automatic;
  }

  switch (component->manual_mode) {
  case ManualMode::Automatic:
    component->manual_mode = ManualMode::ForcedOpen;
    break;
  case ManualMode::ForcedOpen:
    component->manual_mode = ManualMode::ForcedClosed;
    break;
  case ManualMode::ForcedClosed:
    component->manual_mode = ManualMode::Automatic;
    break;
  }
  return component->manual_mode;
}

} // namespace Game::Systems
