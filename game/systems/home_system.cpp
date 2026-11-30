#include "home_system.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "../core/component_economy.h"
#include "../core/world.h"
#include "../units/spawn_type.h"
#include "player_feedback.h"

namespace Game::Systems {

namespace {

auto home_manpower_capacity(const Engine::Core::ProductionComponent* home_prod) -> int {
  if (home_prod == nullptr) {
    return 0;
  }

  int const committed_civilians = home_prod->produced_count +
                                  (home_prod->in_progress ? 1 : 0) +
                                  static_cast<int>(home_prod->production_queue.size());
  int const remaining_recruit_slots =
      std::max(0, home_prod->max_units - committed_civilians);
  int const civilian_cost = std::max(0, home_prod->villager_cost);
  return remaining_recruit_slots * civilian_cost;
}

} // namespace

void HomeSystem::update(Engine::Core::World* world, float delta_time) {
  if (world == nullptr) {
    return;
  }

  // A city holds thousands of homes and every one of them carries a
  // ProductionComponent, so letting each home walk that whole view to find its
  // barracks made the refresh quadratic. The barracks are listed once, in view
  // order so ties resolve exactly as before, the first time a home needs them.
  struct BarracksSite {
    Engine::Core::EntityID id;
    int owner_id;
    float x;
    float z;
  };
  thread_local std::vector<BarracksSite> barracks_sites;
  bool barracks_listed = false;
  auto const list_barracks = [&] {
    barracks_sites.clear();
    for (auto [barracks_id, production, barracks_transform, barracks_unit] :
         world->view<Engine::Core::ProductionComponent,
                     const Engine::Core::TransformComponent,
                     const Engine::Core::UnitComponent>()) {
      (void)production;
      if (barracks_unit.spawn_type != Game::Units::SpawnType::Barracks ||
          barracks_unit.health <= 0) {
        continue;
      }
      barracks_sites.push_back({barracks_id,
                                barracks_unit.owner_id,
                                barracks_transform.position.x,
                                barracks_transform.position.z});
    }
    barracks_listed = true;
  };

  for (auto [home_id, home_comp_ref, home_transform_ref, home_unit_ref] :
       world->view<Engine::Core::HomeComponent,
                   const Engine::Core::TransformComponent,
                   const Engine::Core::UnitComponent>()) {
    auto* home_comp = &home_comp_ref;
    const auto* home_transform = &home_transform_ref;
    const auto* home_unit = &home_unit_ref;
    auto* home_prod = world->try_get<Engine::Core::ProductionComponent>(home_id);
    if (home_unit->health <= 0) {
      continue;
    }

    home_comp->update_cooldown -= delta_time;
    home_comp->family_generation_cooldown -= delta_time;
    if (home_comp->update_cooldown > 0.0F) {
      continue;
    }

    home_comp->update_cooldown = k_update_interval;

    float min_distance = std::numeric_limits<float>::max();
    Engine::Core::EntityID nearest_barracks = 0;

    if (!barracks_listed) {
      list_barracks();
    }
    for (auto const& site : barracks_sites) {
      if (site.owner_id != home_unit->owner_id) {
        continue;
      }

      float dx = site.x - home_transform->position.x;
      float dz = site.z - home_transform->position.z;
      float distance = std::sqrt(dx * dx + dz * dz);

      if (distance < min_distance && distance <= k_max_search_radius) {
        min_distance = distance;
        nearest_barracks = site.id;
      }
    }

    home_comp->nearest_barracks_id = nearest_barracks;

    if ((home_prod != nullptr) && (home_comp->family_generation_interval > 0.0F) &&
        (home_comp->family_manpower_value > 0) &&
        (home_comp->family_generation_cooldown <= 0.0F)) {

      int const capacity = home_manpower_capacity(home_prod);
      if (home_prod->manpower_available > capacity) {
        home_prod->manpower_available = capacity;
      } else {
        grant_manpower(home_unit->owner_id,
                       home_id,
                       *home_prod,
                       home_comp->family_manpower_value,
                       capacity);
      }
      home_comp->family_generation_cooldown = home_comp->family_generation_interval;
    }
  }
}

auto HomeSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<TransformComponent, UnitComponent>{},
                               Writes<HomeComponent, ProductionComponent>{});
}

} // namespace Game::Systems
