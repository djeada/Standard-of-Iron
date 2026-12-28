#include "forest_cover_system.h"

#include <array>
#include <cstdint>
#include <vector>

#include "../core/ambient_session.h"
#include "../core/component_combat.h"
#include "../core/component_core.h"
#include "../core/component_economy.h"
#include "../core/component_gameplay.h"
#include "../core/component_structures.h"
#include "../core/world.h"
#include "../units/spawn_type.h"
#include "owner_registry.h"
#include "systems/movement/order_service.h"
#include "systems/navigation/nav_grid.h"
#include "systems/navigation/pathfinding.h"

namespace Game::Systems {

namespace {

using Engine::Core::ForestCoverComponent;

class FellowMasks {
public:
  explicit FellowMasks(const OwnerRegistry* owners)
      : m_owners(owners) {}

  auto of(int owner_id) -> std::uint64_t {
    const std::uint64_t own = ForestCoverComponent::owner_bit(owner_id);
    if (own == 0U) {
      return 0U;
    }
    const auto slot = static_cast<std::size_t>(owner_id);
    if (!m_known[slot]) {
      std::uint64_t mask = own;
      if (m_owners != nullptr) {
        for (const int ally : m_owners->get_allies_of(owner_id)) {
          mask |= ForestCoverComponent::owner_bit(ally);
        }
      }
      m_masks[slot] = mask;
      m_known[slot] = true;
    }
    return m_masks[slot];
  }

private:
  const OwnerRegistry* m_owners;
  std::array<std::uint64_t, 64> m_masks{};
  std::array<bool, 64> m_known{};
};

auto may_take_cover(const Engine::Core::Entity& entity,
                    const Engine::Core::UnitComponent& unit) -> bool {
  return unit.health > 0 && !Game::Units::is_flying(unit.spawn_type) &&
         !entity.has_component<Engine::Core::BuildingComponent>() &&
         !entity.has_component<Engine::Core::WildlifeComponent>() &&
         !entity.has_component<Engine::Core::PendingRemovalComponent>();
}

auto forest_region_at(const Engine::Core::TransformComponent& transform,
                      const Pathfinding& pathfinder) -> std::uint32_t {
  const Point cell = NavGrid::world_to_grid(transform.position.x, transform.position.z);
  return pathfinder.forest_region(cell.x, cell.y);
}

} // namespace

void ForestCoverSystem::update(Engine::Core::World* world, float) {
  if (world == nullptr) {
    return;
  }
  const auto* pathfinder = NavGrid::get_pathfinder();
  const auto units = world->collect_entities_with<Engine::Core::UnitComponent>();

  std::vector<Covered> covered;
  std::vector<Engine::Core::Entity*> sheltered;
  for (auto* entity : units) {
    const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    const auto* transform = entity->get_component<Engine::Core::TransformComponent>();
    auto* cover = entity->get_component<ForestCoverComponent>();
    const std::uint32_t region = pathfinder != nullptr && unit != nullptr &&
                                         transform != nullptr &&
                                         may_take_cover(*entity, *unit)
                                     ? forest_region_at(*transform, *pathfinder)
                                     : 0U;
    if (region == 0U) {
      if (cover != nullptr) {
        cover->in_forest = false;
        // The dead behind a portal are not on the field yet.
        const auto* arrival =
            entity->get_component<Engine::Core::PortalArrivalComponent>();
        cover->concealed = arrival != nullptr && arrival->is_beyond();
        cover->seen_by = 0U;
        cover->kin = 0U;
      }
      continue;
    }
    if (cover == nullptr) {
      sheltered.push_back(entity);
    }
    covered.push_back({entity, region});
  }
  for (auto* entity : sheltered) {
    entity->add_component<ForestCoverComponent>();
  }
  if (covered.empty()) {
    return;
  }
  spot(*world, *pathfinder, covered);
  lose_track_of_the_hidden(*world);
}

void ForestCoverSystem::spot(Engine::Core::World& world,
                             const Pathfinding& pathfinder,
                             const std::vector<Covered>& covered) {

  FellowMasks fellows(Game::Session::services_for(world).owners);
  for (const auto& [entity, region] : covered) {
    const auto* unit = entity->get_component<Engine::Core::UnitComponent>();
    const auto& position =
        entity->get_component<Engine::Core::TransformComponent>()->position;
    const std::uint64_t kin = fellows.of(unit->owner_id);
    std::uint64_t seen_by = kin;
    world.spatial_index().for_each_in_radius(
        position.x,
        position.z,
        k_forest_spot_distance,
        [&](const Engine::Core::WorldSpatialIndex::Entry& entry) {
          if (entry.id == entity->get_id() ||
              !entry.is(Engine::Core::WorldSpatialIndex::k_alive) ||
              entry.is(Engine::Core::WorldSpatialIndex::k_pending_removal)) {
            return;
          }
          const auto* watcher = world.get_entity(entry.id);
          const auto* watcher_unit =
              watcher != nullptr ? watcher->get_component<Engine::Core::UnitComponent>()
                                 : nullptr;
          const auto* watcher_transform =
              watcher != nullptr
                  ? watcher->get_component<Engine::Core::TransformComponent>()
                  : nullptr;
          if (watcher_unit == nullptr || watcher_transform == nullptr ||
              !may_take_cover(*watcher, *watcher_unit)) {
            return;
          }
          const float dx = watcher_transform->position.x - position.x;
          const float dz = watcher_transform->position.z - position.z;
          if ((dx * dx) + (dz * dz) > k_forest_spot_distance * k_forest_spot_distance) {
            return;
          }
          // Only a man among the same trees can pick out another: from the
          // tree line, or from the road cut through the wood, the shadows
          // hide everything, however close.
          if (forest_region_at(*watcher_transform, pathfinder) != region) {
            return;
          }
          seen_by |= fellows.of(watcher_unit->owner_id);
        });

    auto* cover = entity->get_component<ForestCoverComponent>();
    cover->in_forest = true;
    cover->concealed = true;
    cover->seen_by = seen_by;
    cover->kin = kin;
  }
}

void ForestCoverSystem::lose_track_of_the_hidden(Engine::Core::World& world) {
  std::vector<Engine::Core::Entity*> lost;
  for (auto [id, target] : world.view<Engine::Core::AttackTargetComponent>()) {
    if (target.target_id == 0) {
      continue;
    }
    const auto* prey = world.get_entity(target.target_id);
    const auto* cover =
        prey != nullptr ? prey->get_component<ForestCoverComponent>() : nullptr;
    auto* hunter = world.get_entity(id);
    const auto* hunter_unit = hunter != nullptr
                                  ? hunter->get_component<Engine::Core::UnitComponent>()
                                  : nullptr;
    if (cover != nullptr && hunter_unit != nullptr &&
        cover->hidden_from(hunter_unit->owner_id)) {
      lost.push_back(hunter);
    }
  }
  for (auto* hunter : lost) {
    OrderService::clear_attack_target(hunter);
  }
}

} // namespace Game::Systems
