#include "target_focus.h"

#include <algorithm>
#include <ranges>
#include <unordered_map>
#include <unordered_set>

#include "../core/component_structures.h"
#include "../core/world.h"
#include "../map/render_visibility_rules.h"
#include "../units/spawn_type.h"
#include "attack_targeting.h"
#include "combat_system/target_rules.h"
#include "owner_registry.h"

namespace Game::Systems {

namespace {

auto hostile_to(const OwnerRegistry* owners,
                int local_owner_id,
                Engine::Core::Entity& entity) -> bool {
  if (owners == nullptr) {
    const auto* unit = entity.get_component<Engine::Core::UnitComponent>();
    return unit != nullptr && unit->owner_id != local_owner_id;
  }
  return Combat::evaluate_target(
             *owners,
             local_owner_id,
             &entity,
             {.intent = Combat::EngagementIntent::Ordered, .allow_buildings = true}) ==
         Combat::TargetRefusal::None;
}

auto visible(const Game::Map::VisibilityService::Snapshot* visibility,
             float x,
             float z) -> bool {
  return visibility == nullptr ||
         Game::Map::should_render_non_local_unit(*visibility, x, z);
}

auto make_marker(Engine::Core::Entity& entity,
                 TargetFocusRole role,
                 bool hostile) -> TargetFocusMarker {
  const auto* unit = entity.get_component<Engine::Core::UnitComponent>();
  const auto* transform = entity.get_component<Engine::Core::TransformComponent>();
  TargetFocusMarker marker;
  marker.entity_id = entity.get_id();
  marker.role = role;
  marker.hostile = hostile;
  marker.is_building = entity.has_component<Engine::Core::BuildingComponent>();
  if (transform != nullptr) {
    marker.world_x = transform->position.x;
    marker.world_y = transform->position.y;
    marker.world_z = transform->position.z;
  }
  marker.radius =
      unit != nullptr ? attack_marker_radius(entity, *unit, marker.is_building) : 0.5F;
  return marker;
}

auto is_skeleton(const Engine::Core::UnitComponent& unit) -> bool {
  using Game::Units::SpawnType;
  return unit.nation_id == NationID::IronSepulcher &&
         (unit.spawn_type == SpawnType::SkeletonSwordsman ||
          unit.spawn_type == SpawnType::SkeletonArcher);
}

auto overlaps_incoming_skeleton(const Engine::Core::World& world,
                                const std::vector<TargetFocusMarker>& markers,
                                const TargetFocusMarker& candidate) -> bool {
  return std::ranges::any_of(markers, [&](const TargetFocusMarker& shown) {
    if (shown.role != TargetFocusRole::IncomingAttacker) {
      return false;
    }
    const float dx = candidate.world_x - shown.world_x;
    const float dz = candidate.world_z - shown.world_z;
    const float separation = candidate.radius + shown.radius;
    if (dx * dx + dz * dz >= separation * separation) {
      return false;
    }
    const auto* other = world.try_get<Engine::Core::UnitComponent>(shown.entity_id);
    return other != nullptr && is_skeleton(*other);
  });
}

} // namespace

auto collect_target_focus_markers(const TargetFocusRequest& request)
    -> std::vector<TargetFocusMarker> {
  std::vector<TargetFocusMarker> markers;
  auto* world = request.world;
  if (world == nullptr) {
    return markers;
  }
  const OwnerRegistry* owners = request.owners;

  auto alive_unit = [&](Engine::Core::EntityID id) -> Engine::Core::Entity* {
    auto* entity = world->get_entity(id);
    const auto* unit = entity != nullptr
                           ? entity->get_component<Engine::Core::UnitComponent>()
                           : nullptr;
    if (unit == nullptr || unit->health <= 0) {
      return nullptr;
    }
    const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    if (transform == nullptr) {
      return nullptr;
    }
    if (unit->owner_id != request.local_owner_id &&
        !visible(request.visibility, transform->position.x, transform->position.z)) {
      return nullptr;
    }
    if (const auto* cover = entity->get_component<Engine::Core::ForestCoverComponent>();
        cover != nullptr && cover->hidden_from(request.local_owner_id)) {
      return nullptr;
    }
    return entity;
  };

  if (request.inspected != Engine::Core::NULL_ENTITY) {
    if (auto* entity = alive_unit(request.inspected)) {
      const bool hostile = hostile_to(owners, request.local_owner_id, *entity);
      markers.push_back(make_marker(*entity, TargetFocusRole::Inspected, hostile));
    }
  }

  if (request.selection == nullptr || request.selection->empty()) {
    return markers;
  }

  std::unordered_map<Engine::Core::EntityID, int> locked;
  std::unordered_set<Engine::Core::EntityID> selected;
  for (const auto id : *request.selection) {
    auto* entity = world->get_entity(id);
    const auto* unit = entity != nullptr
                           ? entity->get_component<Engine::Core::UnitComponent>()
                           : nullptr;
    if (unit == nullptr || unit->owner_id != request.local_owner_id) {
      continue;
    }
    selected.insert(id);
    const auto* attack = entity->get_component<Engine::Core::AttackTargetComponent>();
    if (attack == nullptr || attack->target_id == Engine::Core::NULL_ENTITY) {
      continue;
    }
    ++locked[attack->target_id];
  }
  if (selected.empty()) {
    return markers;
  }

  std::vector<std::pair<Engine::Core::EntityID, int>> ordered(locked.begin(),
                                                              locked.end());
  std::sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) {
    return a.second != b.second ? a.second > b.second : a.first < b.first;
  });
  std::size_t locked_count = 0;
  for (const auto& [target_id, weight] : ordered) {
    if (locked_count >= request.max_locked_targets) {
      break;
    }
    if (target_id == request.inspected) {
      continue;
    }
    auto* entity = alive_unit(target_id);
    if (entity == nullptr) {
      continue;
    }
    auto marker = make_marker(*entity,
                              TargetFocusRole::LockedTarget,
                              hostile_to(owners, request.local_owner_id, *entity));
    marker.weight = weight;
    markers.push_back(marker);
    ++locked_count;
  }

  std::size_t incoming_count = 0;
  for (auto [entity, attack, unit] :
       world->entity_view<Engine::Core::AttackTargetComponent,
                          Engine::Core::UnitComponent>()) {
    if (incoming_count >= request.max_incoming_attackers) {
      break;
    }
    if (unit.health <= 0) {
      continue;
    }
    if (!hostile_to(owners, request.local_owner_id, entity)) {
      continue;
    }
    if (selected.count(attack.target_id) == 0) {
      continue;
    }
    if (entity.get_id() == request.inspected || locked.count(entity.get_id()) != 0) {
      continue;
    }
    if (alive_unit(entity.get_id()) == nullptr) {
      continue;
    }
    const auto marker = make_marker(entity, TargetFocusRole::IncomingAttacker, true);
    // Let a packed rank share a chevron so a distant attacker can still be marked.
    if (is_skeleton(unit) && overlaps_incoming_skeleton(*world, markers, marker)) {
      continue;
    }
    markers.push_back(marker);
    ++incoming_count;
  }

  return markers;
}

} // namespace Game::Systems
