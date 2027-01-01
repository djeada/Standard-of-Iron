#include "capture_system.h"

#include <QCoreApplication>
#include <qvectornd.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "core/ambient_session.h"
#include "core/component_gameplay.h"
#include "core/component_structures.h"
#include "core/event_manager.h"
#include "core/gold_vein_query.h"
#include "core/ownership_constants.h"
#include "core/world.h"
#include "production_system_training.h"
#include "systems/building_collision_registry.h"
#include "systems/nation_registry.h"
#include "systems/owner_queries.h"
#include "systems/owner_registry.h"
#include "systems/recruitment_rules.h"
#include "systems/troop_profile_service.h"
#include "units/spawn_type.h"
#include "units/troop_config.h"
#include "units/troop_type.h"
#include "visuals/building_asset_key.h"

namespace Game::Systems {

void CaptureSystem::update(Engine::Core::World* world, float delta_time) {
  process_barrack_capture(world, delta_time);
}

void CaptureSystem::tally_nearby_troops(std::span<const CaptureTroop> troops,
                                        float barrack_x,
                                        float barrack_z,
                                        float radius,
                                        std::vector<OwnerTroopTally>& out) {
  out.clear();
  float const radius_sq = radius * radius;

  for (const auto& troop : troops) {
    float const dx = troop.x - barrack_x;
    float const dz = troop.z - barrack_z;
    if ((dx * dx) + (dz * dz) > radius_sq) {
      continue;
    }

    int const production_cost = std::max(
        1, Game::Units::TroopConfig::instance().get_population_cost(troop.spawn_type));

    auto tally = std::find_if(
        out.begin(), out.end(), [owner_id = troop.owner_id](const OwnerTroopTally& t) {
          return t.owner_id == owner_id;
        });
    if (tally == out.end()) {
      out.push_back({troop.owner_id, production_cost});
      continue;
    }
    tally->troops += production_cost;
  }
}

void CaptureSystem::transfer_barrack_ownership(Engine::Core::World* world,
                                               Engine::Core::Entity* barrack,
                                               int new_owner_id) {
  const auto barrack_id = barrack->get_id();
  auto* unit = world->try_get<Engine::Core::UnitComponent>(barrack_id);
  auto* renderable = world->try_get<Engine::Core::RenderableComponent>(barrack_id);
  auto* transform = world->try_get<Engine::Core::TransformComponent>(barrack_id);
  auto* prod = world->try_get<Engine::Core::ProductionComponent>(barrack_id);

  if ((unit == nullptr) || (renderable == nullptr) || (transform == nullptr)) {
    return;
  }

  int const previous_owner_id = unit->owner_id;
  unit->owner_id = new_owner_id;

  const auto& services = Game::Session::services_for(*world);
  services.building_collision->update_building_owner(barrack->get_id(), new_owner_id);

  if (services.owners != nullptr && services.owners->is_ai(new_owner_id)) {
    if (!world->has<Engine::Core::AIControlledComponent>(barrack_id)) {
      (void)world->emplace<Engine::Core::AIControlledComponent>(barrack_id);
    }
  } else {
    (void)world->remove<Engine::Core::AIControlledComponent>(barrack_id);
  }

  auto resolve_owner_nation = [&](int owner_id) -> Game::Systems::NationID {
    if (services.nations != nullptr) {
      if (const auto* n = services.nations->get_nation_for_player(owner_id)) {
        return n->id;
      }
      return services.nations->default_nation_id();
    }
    return unit->nation_id;
  };

  const auto new_nation = Game::Core::is_neutral_owner(new_owner_id)
                              ? unit->nation_id
                              : resolve_owner_nation(new_owner_id);
  const bool was_sepulcher = unit->nation_id == Game::Systems::NationID::IronSepulcher;
  const bool shrine =
      was_sepulcher && unit->spawn_type == Game::Units::SpawnType::Barracks;
  const bool now_sepulcher = !Game::Core::is_neutral_owner(new_owner_id) &&
                             new_nation == Game::Systems::NationID::IronSepulcher;
  const auto* building = world->try_get<Engine::Core::BuildingComponent>(barrack_id);

  const bool vein = is_gold_vein_anchor(*world, barrack_id);
  if (vein) {
    // The invisible capture anchor never trains troops or changes guise.
    if (prod != nullptr) {
      (void)world->remove<Engine::Core::ProductionComponent>(barrack_id);
    }
  } else if (now_sepulcher) {
    unit->nation_id = Game::Systems::NationID::IronSepulcher;
    renderable->renderer_id = Game::Visuals::building_asset_key(
        Game::Systems::NationID::IronSepulcher, "barracks");
    renderable->structure_foundation_visible = false;
    services.building_collision->set_barracks_guise(
        barrack->get_id(), true, transform->rotation.y);
    if (prod == nullptr) {
      prod = world->emplace<Engine::Core::ProductionComponent>(barrack_id);
    }
    if (prod != nullptr) {
      prod->product_type = Game::Units::TroopType::SkeletonSwordsman;
      prod->max_units = 150;
      prod->in_progress = false;
      prod->time_remaining = 0.0F;
      prod->produced_count = 0;
      prod->manpower_available = 0;
      prod->manpower_ceiling = 0;
      prod->production_queue.clear();
      prod->repeat_active = false;
      prod->has_product_nation = false;
      prod->rally_x = transform->position.x + 4.0F;
      prod->rally_z = transform->position.z + 2.0F;
      prod->rally_set = true;
      prod->rally_default = true;
      prod->assembly_cached = false;
      const auto& profile = TroopProfileService::instance().get_profile_ref(
          unit->nation_id, prod->product_type);
      prod->build_time = profile.production.build_time;
      prod->villager_cost = profile.production.cost;
    }
  } else if (was_sepulcher) {
    const bool converted_living_barracks =
        building != nullptr &&
        building->original_nation_id != Game::Systems::NationID::IronSepulcher;
    if (converted_living_barracks) {
      const auto restored_nation = Game::Core::is_neutral_owner(new_owner_id)
                                       ? building->original_nation_id
                                       : new_nation;
      unit->nation_id = restored_nation;
      renderable->renderer_id =
          Game::Visuals::building_asset_key(restored_nation, "barracks");
      renderable->structure_foundation_visible = true;
      services.building_collision->set_barracks_guise(
          barrack->get_id(), false, transform->rotation.y);
      if (Game::Core::is_neutral_owner(new_owner_id)) {
        (void)world->remove<Engine::Core::ProductionComponent>(barrack_id);
      } else {
        if (prod == nullptr) {
          prod = world->emplace<Engine::Core::ProductionComponent>(barrack_id);
        }
        if (prod != nullptr) {
          prod->product_type = Game::Units::TroopType::Archer;
          prod->max_units = 150;
          prod->in_progress = false;
          prod->time_remaining = 0.0F;
          prod->produced_count = 0;
          prod->manpower_available = 0;
          prod->manpower_ceiling = k_built_barracks_reserve_ceiling;
          prod->production_queue.clear();
          prod->repeat_active = false;
          prod->has_product_nation = false;
          prod->rally_x = transform->position.x + 4.0F;
          prod->rally_z = transform->position.z + 2.0F;
          prod->rally_set = true;
          prod->rally_default = true;
          prod->assembly_cached = false;
          const auto& profile = TroopProfileService::instance().get_profile_ref(
              unit->nation_id, prod->product_type);
          prod->build_time = profile.production.build_time;
          prod->villager_cost = profile.production.cost;
        }
      }
    } else {
      if (prod != nullptr) {
        (void)world->remove<Engine::Core::ProductionComponent>(barrack_id);
      }
    }
  } else if (!Game::Core::is_neutral_owner(new_owner_id) && (prod == nullptr)) {
    prod = world->emplace<Engine::Core::ProductionComponent>(barrack_id);
    if (prod != nullptr) {
      prod->product_type = Game::Units::TroopType::Archer;
      prod->max_units = 150;
      prod->in_progress = false;
      prod->time_remaining = 0.0F;
      prod->produced_count = 0;
      prod->rally_x = transform->position.x + 4.0F;
      prod->rally_z = transform->position.z + 2.0F;
      prod->rally_set = true;
      prod->rally_default = true;
      const auto& profile = TroopProfileService::instance().get_profile_ref(
          unit->nation_id, prod->product_type);
      prod->build_time = profile.production.build_time;
      prod->villager_cost = profile.production.cost;
    }
  } else if (Game::Core::is_neutral_owner(new_owner_id) && (prod != nullptr)) {
    (void)world->remove<Engine::Core::ProductionComponent>(barrack_id);
  } else if (prod != nullptr) {
    prod->produced_count = 0;
    for (const auto product : k_temple_recruits) {
      if ((prod->in_progress && prod->product_type == product) ||
          std::ranges::find(prod->production_queue, product) !=
              prod->production_queue.end()) {
        int commitments = squads_fielded_or_training(*world, new_owner_id, product);
        while (commitments > recruit_squad_limit(product) &&
               ProductionTasks::cancel_temple_training(
                   *world, barrack->get_id(), product)) {
          --commitments;
        }
      }
    }
    const auto& profile = TroopProfileService::instance().get_profile_ref(
        unit->nation_id, prod->product_type);
    prod->build_time = profile.production.build_time;
    prod->villager_cost = profile.production.cost;
  }

  const bool first_claim = Game::Core::is_neutral_owner(previous_owner_id) &&
                           !Game::Core::is_neutral_owner(new_owner_id);
  int garrison = 0;
  if (first_claim && !vein && !shrine && !now_sepulcher) {
    if (auto* camp = world->try_get<Engine::Core::ProductionComponent>(barrack_id)) {
      garrison =
          std::min(k_civilian_delivery_reserve_grant,
                   std::max(0, camp->manpower_limit() - camp->manpower_available));
      camp->manpower_available += garrison;
    }
  }

  auto announce = [](int owner, const QString& text) {
    auto message = Engine::Core::MissionAnnouncementEvent::for_owner(owner, text);
    message.headline = true;
    Engine::Core::EventManager::instance().publish(message);
  };
  if (!shrine && !Game::Core::is_neutral_owner(previous_owner_id)) {
    announce(previous_owner_id,
             vein
                 ? QCoreApplication::translate("CaptureSystem", "Cursed gold vein lost")
                 : QCoreApplication::translate("CaptureSystem", "Barracks lost"));
  }
  // CursedGoldVeinSystem announces its own claim when the payout clock starts.
  if (!vein && !shrine && !Game::Core::is_neutral_owner(new_owner_id)) {
    announce(new_owner_id,
             garrison > 0
                 ? QCoreApplication::translate("CaptureSystem",
                                               "Barracks taken · +%1 reserve")
                       .arg(garrison)
                 : QCoreApplication::translate("CaptureSystem", "Barracks taken"));
  }
  Engine::Core::EventManager::instance().publish(Engine::Core::BarrackCapturedEvent(
      barrack->get_id(), previous_owner_id, new_owner_id, vein));
}

void CaptureSystem::process_barrack_capture(Engine::Core::World* world,
                                            float delta_time) {
  constexpr float capture_radius = Engine::Core::CaptureComponent::k_radius;
  constexpr int troop_advantage_multiplier = 3;

  if (world->entities_with<Engine::Core::BuildingComponent>().empty()) {
    return;
  }

  std::vector<OwnerTroopTally> tallies;
  std::vector<CaptureTroop> troops;
  bool troops_collected = false;
  const auto* owners = Game::Session::services_for(*world).owners;

  for (auto [barrack_ref, building, unit_ref, transform_ref] :
       world->entity_view<Engine::Core::BuildingComponent,
                          Engine::Core::UnitComponent,
                          Engine::Core::TransformComponent>()) {
    (void)building;
    Engine::Core::Entity* barrack = &barrack_ref;
    const auto* unit = &unit_ref;
    const auto* transform = &transform_ref;

    if (unit->spawn_type != Game::Units::SpawnType::Barracks || unit->health <= 0) {
      continue;
    }

    auto* capture =
        Engine::Core::get_or_add_component<Engine::Core::CaptureComponent>(*barrack);
    if (capture == nullptr) {
      continue;
    }

    float const barrack_x = transform->position.x;
    float const barrack_z = transform->position.z;
    int const barrack_owner_id = unit->owner_id;

    int max_enemy_troops = 0;
    int capturing_player_id = -1;

    if (!troops_collected) {
      troops.reserve(world->entities_with<Engine::Core::UnitComponent>().size());
      for (auto [id, troop, position] :
           world->view<Engine::Core::UnitComponent,
                       Engine::Core::TransformComponent>()) {
        (void)id;

        if (troop.health > 0 && Game::Units::is_troop_spawn(troop.spawn_type)) {
          troops.push_back({position.position.x,
                            position.position.z,
                            troop.owner_id,
                            troop.spawn_type});
        }
      }
      troops_collected = true;
    }
    tally_nearby_troops(troops, barrack_x, barrack_z, capture_radius, tallies);

    const bool barrack_is_neutral = Game::Core::is_neutral_owner(barrack_owner_id);
    int defender_troops = 0;
    bool tied = false;
    for (const auto& tally : tallies) {
      if (tally.owner_id == barrack_owner_id ||
          (!barrack_is_neutral && owners != nullptr &&
           owners->are_allies(tally.owner_id, barrack_owner_id))) {
        if (!barrack_is_neutral) {
          defender_troops += tally.troops;
        }
        continue;
      }
      if (Game::Core::is_neutral_owner(tally.owner_id)) {
        continue;
      }
      if (tally.troops > max_enemy_troops) {
        max_enemy_troops = tally.troops;
        capturing_player_id = tally.owner_id;
        tied = false;
      } else if (barrack_is_neutral && tally.troops == max_enemy_troops &&
                 (!owners ||
                  owners->are_enemies(tally.owner_id, capturing_player_id))) {
        tied = true;
      }
    }

    const bool outnumbered =
        max_enemy_troops < defender_troops * troop_advantage_multiplier;
    const bool can_capture = !capture->capture_blocked && !outnumbered;
    capture->contested =
        !capture->capture_blocked && (tied || (max_enemy_troops > 0 && outnumbered));
    capture->receding = false;
    // Keep an existing claim at its current strength while the leading
    // hostile armies are tied. A neutral post has no defending force.
    if (tied && !capture->capture_blocked) {
      continue;
    }

    if (can_capture && capturing_player_id != -1) {
      if (capture->capturing_player_id != capturing_player_id) {
        capture->capturing_player_id = capturing_player_id;
        capture->capture_progress = 0.0F;
      }

      capture->is_being_captured = true;
      capture->capture_progress += delta_time;

      if (capture->capture_progress >= capture->required_time) {
        transfer_barrack_ownership(world, barrack, capturing_player_id);
        capture->capture_progress = 0.0F;
        capture->is_being_captured = false;
        capture->capturing_player_id = -1;
      }
    } else {
      if (capture->is_being_captured) {
        capture->receding = true;
        capture->capture_progress -= delta_time * 2.0F;
        if (capture->capture_progress <= 0.0F) {
          capture->capture_progress = 0.0F;
          capture->receding = false;
          capture->is_being_captured = false;
          capture->capturing_player_id = -1;
        }
      }
    }
  }
}

auto CaptureSystem::access() const -> Engine::Core::SystemAccess {
  using namespace Engine::Core;
  return SystemAccess::declare(Reads<TransformComponent, BuildingComponent>{},
                               Writes<AIControlledComponent,
                                      CaptureComponent,
                                      ProductionComponent,
                                      RenderableComponent,
                                      UnitComponent>{});
}

} // namespace Game::Systems
