#include "production_system_shared_site.h"

#include <QCoreApplication>

#include <algorithm>
#include <cmath>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

#include "build_site.h"
#include "construction_cost_catalog.h"
#include "core/ambient_session.h"
#include "core/component_gameplay.h"
#include "core/event_manager.h"
#include "core/local_audience.h"
#include "core/world.h"
#include "production_system_approach.h"
#include "production_system_builder_task.h"
#include "systems/builder_product_types.h"
#include "systems/owner_registry.h"
#include "systems/player_feedback.h"
#include "units/siege_operators.h"
#include "units/squad.h"

namespace Game::Systems::ProductionTasks {

namespace {

struct SharedSiteKey {
  int owner_id = 0;
  std::string product_type;
  float x = 0.0F;
  float z = 0.0F;
  float rotation_y = 0.0F;

  [[nodiscard]] auto operator==(const SharedSiteKey& other) const -> bool = default;
};

struct SharedSite {
  SharedSiteKey key;
  int required_builders{0};
  std::vector<Engine::Core::EntityID> crews;
  std::vector<Engine::Core::EntityID> assigned_to_siege;
};

auto crew_hands(const Engine::Core::World& world, Engine::Core::EntityID id) -> float {
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
  return unit != nullptr ? std::max(0.05F, Game::Units::squad_fraction(*unit)) : 1.0F;
}

auto collect_shared_sites(Engine::Core::World& world) -> std::vector<SharedSite> {
  std::vector<SharedSite> sites;
  const auto find_site = [&sites](SharedSiteKey key, int required) -> SharedSite& {
    auto site = std::ranges::find(sites, key, &SharedSite::key);
    if (site != sites.end()) {
      return *site;
    }
    return sites.emplace_back(SharedSite{.key = std::move(key),
                                         .required_builders = required,
                                         .crews = {},
                                         .assigned_to_siege = {}});
  };
  for (auto [entity_ref, builder] :
       world.entity_view<Engine::Core::BuilderProductionComponent>()) {
    const bool raising = raises_shared_site(builder);
    if (!raising && builder.queued_structure_sites.empty()) {
      continue;
    }
    const Engine::Core::EntityID id = entity_ref.get_id();
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    const int owner = unit != nullptr ? unit->owner_id : 0;
    if (raising) {
      const int required = siege_crew_required(builder.product_type);
      auto& site = find_site({owner,
                              builder.product_type,
                              builder.construction_site_x,
                              builder.construction_site_z,
                              builder.construction_site_rotation_y},
                             required);
      site.crews.push_back(id);
      if (required > 0) {
        site.assigned_to_siege.push_back(id);
      }
    }
    for (const auto& queued : builder.queued_structure_sites) {
      const int required = siege_crew_required(queued.construction_type);
      if (required > 0) {
        find_site(
            {owner, queued.construction_type, queued.x, queued.z, queued.rotation_y},
            required)
            .assigned_to_siege.push_back(id);
      }
    }
  }
  for (auto& site : sites) {
    std::sort(site.crews.begin(), site.crews.end());
    std::ranges::sort(site.assigned_to_siege);
    const auto duplicates = std::ranges::unique(site.assigned_to_siege);
    site.assigned_to_siege.erase(duplicates.begin(), duplicates.end());
  }
  return sites;
}

void release_helper_crew(Engine::Core::World& world,
                         Engine::Core::EntityID crew,
                         bool completed = true) {
  auto* builder = world.try_get<Engine::Core::BuilderProductionComponent>(crew);
  auto* movement = world.try_get<Engine::Core::MovementComponent>(crew);
  if (builder == nullptr) {
    return;
  }
  if (movement != nullptr && builder->at_construction_site) {
    movement->stop();
  } else if (movement != nullptr) {
    abandon_site_route(*builder, movement);
  }
  builder->in_progress = false;
  builder->time_remaining = 0.0F;
  builder->construction_complete = completed;
  builder->has_construction_site = false;
  builder->at_construction_site = false;
  reset_site_approach(*builder);
  clear_builder_task_target(world, builder, false);
}

struct SiteWork {
  float progress{0.0F};
  float hands{0.0F};
  Engine::Core::EntityID lead{0};
  int builders_at_posts{0};
  std::vector<Engine::Core::EntityID> operators_from;
};

auto measure_site_work(Engine::Core::World& world,
                       const SharedSite& site,
                       int required) -> SiteWork {
  SiteWork work;
  for (const auto crew : site.crews) {
    const auto& builder =
        *world.try_get<Engine::Core::BuilderProductionComponent>(crew);
    work.progress = std::max(work.progress, site_progress(builder));
    if (builder.at_construction_site && builder.in_progress &&
        crew_at_posts(world, crew, builder)) {
      if (required > 0) {
        const int men = available_siege_builders(world, crew, site.key.owner_id);
        if (men == 0) {
          continue;
        }
        work.builders_at_posts += men;
        work.operators_from.push_back(crew);
      }
      work.hands += crew_hands(world, crew);
      if (work.lead == 0) {
        work.lead = crew;
      }
    }
  }
  return work;
}

void publish_crew_pace(Engine::Core::World& world,
                       const SharedSite& site,
                       float progress,
                       float seconds_at_this_pace) {
  for (const auto crew : site.crews) {
    auto& builder = *world.try_get<Engine::Core::BuilderProductionComponent>(crew);
    builder.build_time = seconds_at_this_pace;
    builder.time_remaining = (1.0F - progress) * seconds_at_this_pace;
  }
}

auto belongs_to_human_player(const Engine::Core::World& world, int owner_id) -> bool {
  const auto* owners = Game::Session::services_for(world).owners;
  return owners != nullptr && owners->is_player(owner_id);
}

auto matches_queued_site(
    const Engine::Core::BuilderProductionComponent::QueuedStructureSite& queued,
    const SharedSiteKey& key) -> bool {
  return queued.construction_type == key.product_type && queued.x == key.x &&
         queued.z == key.z && queued.rotation_y == key.rotation_y;
}

void clear_queued_siege_site(Engine::Core::World& world, const SharedSite& site) {
  for (const auto id : site.assigned_to_siege) {
    if (std::ranges::binary_search(site.crews, id)) {
      continue;
    }
    auto& queue = world.try_get<Engine::Core::BuilderProductionComponent>(id)
                      ->queued_structure_sites;
    const auto pending = std::ranges::find_if(queue, [&](const auto& queued) {
      return matches_queued_site(queued, site.key);
    });
    if (pending != queue.end()) {
      queue.erase(pending);
    }
  }
}

void cancel_understaffed_site(Engine::Core::World& world, const SharedSite& site) {
  clear_queued_siege_site(world, site);
  for (const auto crew : site.crews) {
    release_helper_crew(world, crew, false);
  }
  grant_resources_at(site.key.owner_id,
                     site.key.x,
                     0.0F,
                     site.key.z,
                     construction_cost_info(site.key.product_type).resource_costs);
  if (belongs_to_human_player(world, site.key.owner_id)) {
    Engine::Core::EventManager::instance().publish(
        Engine::Core::MissionAnnouncementEvent::for_owner(
            site.key.owner_id,
            QCoreApplication::translate("BuilderTask",
                                        "Too few builders remained to crew the siege "
                                        "engine. Its cost was refunded.")));
  }
}

} // namespace

auto siege_crew_required(const std::string& product_type) -> int {
  const auto type = Game::Units::spawn_typeFromString(product_type);
  return type ? Game::Units::siege_operator_count(*type) : 0;
}

auto available_siege_builders(const Engine::Core::World& world,
                              Engine::Core::EntityID id,
                              int owner_id) -> int {
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
  if (unit == nullptr || unit->owner_id != owner_id ||
      unit->spawn_type != Game::Units::SpawnType::Builder || unit->health <= 0 ||
      world.has<Engine::Core::PendingRemovalComponent>(id)) {
    return 0;
  }
  const auto* builder = world.try_get<Engine::Core::BuilderProductionComponent>(id);
  const auto* carry = world.try_get<Engine::Core::ResourceCarryComponent>(id);
  if (builder == nullptr || (carry != nullptr && !carry->empty())) {
    return 0;
  }
  return Game::Units::squad_survivors(*unit);
}

auto available_siege_builders(const Engine::Core::World& world,
                              std::span<const Engine::Core::EntityID> ids,
                              int owner_id) -> int {
  int count = 0;
  for (const auto id : ids) {
    count += available_siege_builders(world, id, owner_id);
  }
  return count;
}

auto raises_shared_site(const Engine::Core::BuilderProductionComponent& builder)
    -> bool {
  return builder.has_construction_site && builder.construction_site_entity_id == 0 &&
         !builder.product_type.empty() &&
         !is_wall_builder_product(builder.product_type) &&
         !is_gather_builder_product(builder.product_type) &&
         builder.product_type != k_builder_product_repair &&
         builder.product_type != k_builder_product_dismantle;
}

auto site_progress(const Engine::Core::BuilderProductionComponent& builder) -> float {
  if (!builder.in_progress || builder.build_time <= 0.0F) {
    return 0.0F;
  }
  return std::clamp(1.0F - (builder.time_remaining / builder.build_time), 0.0F, 1.0F);
}

auto crew_gather_pace(const Engine::Core::World& world,
                      Engine::Core::EntityID id) -> float {
  constexpr float k_gather_crew_exponent = 1.5F;
  constexpr float k_min_gather_pace = 0.02F;
  const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
  if (unit == nullptr) {
    return 1.0F;
  }
  float const fraction = std::clamp(Game::Units::squad_fraction(*unit), 0.0F, 1.0F);
  return std::max(k_min_gather_pace, std::pow(fraction, k_gather_crew_exponent));
}

auto refund_abandoned_site(Engine::Core::World& world,
                           Engine::Core::EntityID crew) -> bool {
  const auto* builder = world.try_get<Engine::Core::BuilderProductionComponent>(crew);
  if (builder == nullptr || !raises_shared_site(*builder)) {
    return false;
  }
  const auto owner_of = [&world](Engine::Core::EntityID id) {
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    return unit != nullptr ? unit->owner_id : 0;
  };
  const int owner_id = owner_of(crew);
  for (auto [other_ref, other] :
       world.entity_view<Engine::Core::BuilderProductionComponent>()) {
    if (other_ref.get_id() != crew && raises_shared_site(other) &&
        owner_of(other_ref.get_id()) == owner_id &&
        other.product_type == builder->product_type &&
        other.construction_site_x == builder->construction_site_x &&
        other.construction_site_z == builder->construction_site_z &&
        other.construction_site_rotation_y == builder->construction_site_rotation_y) {
      return false;
    }
  }
  const auto* transform = world.try_get<Engine::Core::TransformComponent>(crew);
  grant_resources_at(owner_id,
                     builder->construction_site_x,
                     transform != nullptr ? transform->position.y : 0.0F,
                     builder->construction_site_z,
                     construction_cost_info(builder->product_type).resource_costs);
  return true;
}

void refund_queued_sites(Engine::Core::World& world, Engine::Core::EntityID crew) {
  auto* builder = world.try_get<Engine::Core::BuilderProductionComponent>(crew);
  if (builder == nullptr || builder->queued_structure_sites.empty()) {
    return;
  }
  const auto owner_of = [&world](Engine::Core::EntityID id) {
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    return unit != nullptr ? unit->owner_id : 0;
  };
  const int owner_id = owner_of(crew);
  const auto sites = std::move(builder->queued_structure_sites);
  builder->queued_structure_sites.clear();
  for (const auto& site : sites) {
    const auto same = [&site](const std::string& type, float x, float z, float yaw) {
      return type == site.construction_type && x == site.x && z == site.z &&
             yaw == site.rotation_y;
    };
    bool still_wanted = false;
    for (auto [other_ref, other] :
         world.entity_view<Engine::Core::BuilderProductionComponent>()) {
      if (other_ref.get_id() == crew || owner_of(other_ref.get_id()) != owner_id) {
        continue;
      }
      if ((raises_shared_site(other) && same(other.product_type,
                                             other.construction_site_x,
                                             other.construction_site_z,
                                             other.construction_site_rotation_y)) ||
          std::any_of(other.queued_structure_sites.begin(),
                      other.queued_structure_sites.end(),
                      [&](const auto& queued) {
                        return same(queued.construction_type,
                                    queued.x,
                                    queued.z,
                                    queued.rotation_y);
                      })) {
        still_wanted = true;
        break;
      }
    }
    if (!still_wanted) {
      grant_resources_at(owner_id,
                         site.x,
                         0.0F,
                         site.z,
                         construction_cost_info(site.construction_type).resource_costs);
    }
  }
}

void abandon_paid_site(Engine::Core::World& world,
                       Engine::Core::EntityID crew,
                       int owner_id,
                       Engine::Core::BuilderTaskFault fault) {
  if (!refund_abandoned_site(world, crew)) {
    return;
  }

  if (!belongs_to_human_player(world, owner_id)) {
    return;
  }
  const QString text =
      fault == Engine::Core::BuilderTaskFault::Unreachable
          ? QCoreApplication::translate(
                "BuilderTask",
                "Builders could not reach their construction site. The building was "
                "abandoned and its cost refunded.")
          : QCoreApplication::translate(
                "BuilderTask",
                "Builders were pulled off their construction site. The building was "
                "abandoned and its cost refunded.");
  Engine::Core::EventManager::instance().publish(
      Engine::Core::MissionAnnouncementEvent::for_owner(owner_id, text));
}

auto advance_shared_sites(Engine::Core::World& world,
                          float delta_time) -> FinishedSites {
  FinishedSites finishing;
  for (auto& site : collect_shared_sites(world)) {
    const int required = site.required_builders;
    if (required > 0 &&
        available_siege_builders(world, site.assigned_to_siege, site.key.owner_id) <
            required) {
      cancel_understaffed_site(world, site);
      continue;
    }
    if (site.crews.empty()) {
      continue;
    }
    const float work = construction_build_time(site.key.product_type);
    if (work <= 0.0F) {
      continue;
    }

    SiteWork measured = measure_site_work(world, site, required);
    if (measured.lead == 0 || measured.builders_at_posts < required) {
      continue;
    }

    const float progress = std::min(
        1.0F, measured.progress + (std::max(0.0F, delta_time) * measured.hands / work));
    publish_crew_pace(world, site, progress, work / measured.hands);
    if (progress < 1.0F) {
      continue;
    }

    clear_queued_siege_site(world, site);
    for (const auto crew : site.crews) {
      if (crew != measured.lead) {
        release_helper_crew(world, crew);
      }
    }
    world.try_get<Engine::Core::BuilderProductionComponent>(measured.lead)
        ->time_remaining = 0.0F;
    finishing.push_back({.lead = measured.lead,
                         .crews = std::move(site.crews),
                         .operators_from = std::move(measured.operators_from)});
  }
  return finishing;
}

} // namespace Game::Systems::ProductionTasks
