#include "production_system_training.h"

#include <QCoreApplication>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <utility>
#include <vector>

#include "core/ambient_session.h"
#include "core/component_economy.h"
#include "core/component_gameplay.h"
#include "core/death_sequence.h"
#include "core/event_manager.h"
#include "core/ownership_constants.h"
#include "core/world.h"
#include "game_config.h"
#include "map/map_transformer.h"
#include "nation_recruitment.h"
#include "production_service.h"
#include "recruitment_gate.h"
#include "systems/movement/body_profile.h"
#include "systems/movement/command_service.h"
#include "systems/movement/dark_portal_system.h"
#include "systems/nation_registry.h"
#include "systems/navigation/walkability.h"
#include "systems/owner_queries.h"
#include "systems/spawn_flare.h"
#include "systems/troop_profile_service.h"
#include "units/factory.h"
#include "units/spawn_type.h"
#include "units/unit.h"

namespace Game::Systems::ProductionTasks {

namespace {

void apply_production_profile(Engine::Core::ProductionComponent* prod,
                              Game::Systems::NationID nation_id,
                              Game::Units::TroopType troop_type) {
  if (prod == nullptr) {
    return;
  }
  const auto& profile =
      TroopProfileService::instance().get_profile_ref(nation_id, troop_type);
  prod->build_time = profile.production.build_time;
  prod->villager_cost = profile.production.cost;
}

auto resolve_nation_id(const Engine::Core::World& world,
                       int owner_id) -> Game::Systems::NationID {
  auto& registry = *Game::Session::services_for(world).nations;
  if (const auto* nation = registry.get_nation_for_player(owner_id)) {
    return nation->id;
  }
  return registry.default_nation_id();
}

auto production_count_increment(const Engine::Core::UnitComponent* unit_comp,
                                int production_cost) -> int {
  if (unit_comp != nullptr && unit_comp->spawn_type == Game::Units::SpawnType::Home) {
    return 1;
  }
  return production_cost;
}

auto spawn_recruit(Engine::Core::World& world,
                   Engine::Core::Entity& building,
                   Engine::Core::ProductionComponent& prod,
                   const Engine::Core::TransformComponent& transform,
                   const Engine::Core::UnitComponent& owner,
                   Game::Systems::NationID nation_id) -> Engine::Core::EntityID {
  auto reg = Game::Map::MapTransformer::get_factory_registry();
  if (!reg) {
    return 0;
  }

  float const exit_offset = 2.5F + 0.2F * float(prod.produced_count % 5);
  float const exit_angle = 0.5F * float(prod.produced_count % 8);
  QVector3D const raw_exit_pos =
      QVector3D(transform.position.x + exit_offset * std::cos(exit_angle),
                0.0F,
                transform.position.z + exit_offset * std::sin(exit_angle));

  Game::Units::SpawnParams sp;
  sp.player_id = owner.owner_id;
  sp.spawn_type = Game::Units::spawn_typeFromTroopType(prod.product_type);
  sp.ai_controlled = world.has<Engine::Core::AIControlledComponent>(building.get_id());
  sp.nation_id = nation_id;
  sp.is_initial_spawn = false;

  constexpr float k_recruit_exit_search = 50.0F;
  constexpr float k_gate_search = 4.0F;
  const bool through_gate = owner.spawn_type == Game::Units::SpawnType::Barracks;
  const RecruitmentGate gate = barracks_gate(transform);
  if (through_gate) {
    auto standable =
        Walkability::nearest_standable(gate.position, BodyProfile{}, k_gate_search);
    if (!standable.has_value()) {
      standable = Walkability::nearest_standable(
          gate.position, BodyProfile{}, k_recruit_exit_search);
    }
    sp.position = standable.value_or(gate.position);
  } else {
    sp.position = Walkability::nearest_standable(
                      raw_exit_pos, BodyProfile{}, k_recruit_exit_search)
                      .value_or(raw_exit_pos);
  }

  auto unit = reg->create(sp.spawn_type, world, sp);
  if (!unit) {
    return 0;
  }
  CommandService::MoveOptions muster;
  muster.kind = MoveOrderKind::ScriptedMove;
  const bool chosen_rally = prod.rally_set && !(through_gate && prod.rally_default);
  if (chosen_rally) {
    CommandService::move_unit(
        world, unit->id(), QVector3D(prod.rally_x, 0.0F, prod.rally_z), muster);
  } else if (through_gate) {
    const QVector3D assembly = barracks_assembly_point(transform, prod);
    CommandService::move_unit(
        world,
        unit->id(),
        barracks_assembly_slot(assembly, gate, prod.produced_count),
        muster);
  }
  if (nation_id == NationID::IronSepulcher) {
    const QVector3D shrine(transform.position.x, 0.0F, transform.position.z);
    march_in_through_portals(
        world,
        {.position = sp.position, .towards = sp.position * 2.0F - shrine},
        std::array{unit->id()});
  } else {
    attach_spawn_flare(
        world, unit->id(), sp.spawn_type, Engine::Core::SpawnFlareStyle::Recruit);
  }
  Engine::Core::EventManager::instance().publish(
      Engine::Core::UnitRecruitedEvent(unit->id(), owner.owner_id, sp.spawn_type));
  Engine::Core::EventManager::instance().publish(
      Engine::Core::AudioCueEvent::for_owner(owner.owner_id, "build.unit_ready"));
  return unit->id();
}

void sign_contract(Engine::Core::World& world,
                   Engine::Core::EntityID recruit,
                   const Engine::Core::UnitComponent& camp,
                   Game::Units::TroopType troop,
                   Game::Systems::NationID band_nation) {
  if (recruit == 0 || camp.spawn_type != Game::Units::SpawnType::MercenaryCamp) {
    return;
  }
  const auto* nation = owner_nation(world, camp.owner_id);
  const auto* band =
      nation != nullptr ? resolve_band(*nation, troop, band_nation) : nullptr;
  if (band == nullptr) {
    return;
  }
  auto* contract = world.emplace<Engine::Core::MercenaryContractComponent>(recruit);
  if (contract != nullptr) {
    contract->upkeep_per_minute = band->upkeep_per_minute;
  }
}

void start_next_queued_job(Engine::Core::ProductionComponent& prod,
                           Game::Systems::NationID nation_id) {
  if (prod.production_queue.empty()) {
    return;
  }
  prod.product_type = prod.production_queue.front();
  prod.production_queue.erase(prod.production_queue.begin());
  prod.has_product_nation = false;
  apply_production_profile(&prod, nation_id, prod.product_type);
  prod.time_remaining = prod.build_time;
  prod.in_progress = true;
}

void clear_current_job(Engine::Core::ProductionComponent& prod) {
  prod.in_progress = false;
  prod.time_remaining = 0.0F;
  prod.has_product_nation = false;
}

void finish_training_job(Engine::Core::World& world,
                         Engine::Core::Entity& building,
                         Engine::Core::ProductionComponent& prod,
                         const Game::Systems::TroopProfile& profile,
                         Game::Systems::NationID nation_id,
                         int capacity_increment) {
  auto* t = world.try_get<Engine::Core::TransformComponent>(building.get_id());
  auto* u = world.try_get<Engine::Core::UnitComponent>(building.get_id());
  if ((t != nullptr) && (u != nullptr)) {
    const bool reserved = is_temple_recruit(prod.product_type);
    int const current_troops =
        Game::Systems::authoritative_troop_count_for(world, u->owner_id);
    int const max_troops = Game::GameConfig::instance().get_max_troops_per_player();
    if (current_troops + std::max(1, profile.individuals_per_unit) > max_troops) {
      prod.in_progress = false;
      prod.time_remaining = 0.0F;
      if (reserved) {
        prod.has_product_nation = false;
        start_next_queued_job(prod, nation_id);
      }
      return;
    }
    const auto troop_nation = prod.has_product_nation ? prod.product_nation : nation_id;
    if (reserved) {
      // The factory counts other reservations. This job is exchanging its
      // reservation for a fielded unit.
      prod.in_progress = false;
    }
    const bool household = u->spawn_type == Game::Units::SpawnType::Home;
    const int recruiting_owner = u->owner_id;
    const auto recruit = spawn_recruit(world, building, prod, *t, *u, troop_nation);
    sign_contract(world, recruit, *u, prod.product_type, troop_nation);
    if (!reserved || recruit != 0) {
      prod.produced_count += capacity_increment;
      if (household && prod.produced_count >= prod.max_units) {
        Engine::Core::EventManager::instance().publish(
            Engine::Core::MissionAnnouncementEvent::for_owner(
                recruiting_owner,
                QCoreApplication::translate(
                    "Production",
                    "A Home has raised its last civilian. Build another Home or "
                    "research Housing.")));
      }
    }
    prod.has_product_nation = false;
  }

  prod.in_progress = false;
  prod.time_remaining = 0.0F;
  start_next_queued_job(prod, nation_id);
}

void advance_training_job(Engine::Core::World& world,
                          Engine::Core::Entity& building,
                          Engine::Core::ProductionComponent& prod,
                          const Engine::Core::UnitComponent* unit_comp,
                          float delta_time) {
  const int owner_id = (unit_comp != nullptr) ? unit_comp->owner_id : -1;
  const auto nation_id = resolve_nation_id(world, owner_id);
  const auto& current_profile = TroopProfileService::instance().get_profile_ref(
      prod.has_product_nation ? prod.product_nation : nation_id, prod.product_type);
  int const capacity_increment =
      production_count_increment(unit_comp, current_profile.production.cost);

  if ((unit_comp != nullptr) &&
      (unit_comp->spawn_type == Game::Units::SpawnType::Home) &&
      (prod.produced_count + capacity_increment > prod.max_units)) {
    prod.in_progress = false;
    return;
  }
  prod.time_remaining -= delta_time;
  if (prod.time_remaining <= 0.0F) {
    finish_training_job(
        world, building, prod, current_profile, nation_id, capacity_increment);
  }
}

} // namespace

auto cancel_temple_training(Engine::Core::World& world,
                            Engine::Core::EntityID building_id,
                            Game::Units::TroopType product) -> bool {
  const auto* building = world.get_entity(building_id);
  auto* prod = world.try_get<Engine::Core::ProductionComponent>(building_id);
  if (!is_temple_recruit(product) || building == nullptr || prod == nullptr ||
      !Engine::Core::is_live_entity(*building)) {
    return false;
  }
  auto queued = std::find(
      prod->production_queue.rbegin(), prod->production_queue.rend(), product);
  if (queued != prod->production_queue.rend()) {
    prod->production_queue.erase(std::prev(queued.base()));
  } else if (prod->in_progress && prod->product_type == product) {
    clear_current_job(*prod);
    const auto& unit = *world.try_get<Engine::Core::UnitComponent>(building_id);
    start_next_queued_job(*prod, resolve_nation_id(world, unit.owner_id));
  } else {
    return false;
  }
  if (prod->repeat_product == product) {
    prod->repeat_active = false;
  }
  return true;
}

void reconcile_temple_limits(Engine::Core::World& world) {
  using namespace Engine::Core;
  std::vector<std::pair<EntityID, Game::Units::TroopType>> fielded;
  std::vector<std::pair<EntityID, bool>> buildings;
  for (auto [entity, unit] : world.entity_view<UnitComponent>()) {
    if (Game::Core::is_neutral_owner(unit.owner_id) || !is_live_entity(entity)) {
      continue;
    }
    const auto id = entity.get_id();
    if (const auto type = Game::Units::spawn_typeToTroopType(unit.spawn_type);
        type && is_temple_recruit(*type)) {
      fielded.emplace_back(id, *type);
    } else if (Game::Units::is_building_spawn(unit.spawn_type) &&
               world.has<ProductionComponent>(id)) {
      buildings.emplace_back(id, false);
    }
  }
  std::sort(fielded.begin(), fielded.end());
  std::sort(buildings.begin(), buildings.end());
  std::map<std::pair<int, Game::Units::TroopType>, int> committed;
  auto reserve_slot = [&committed](int owner_id, Game::Units::TroopType product) {
    auto& count = committed[{owner_id, product}];
    if (count >= recruit_squad_limit(product)) {
      return false;
    }
    ++count;
    return true;
  };

  // Keep fielded units first, then active jobs, then queued
  // jobs. Entity ID and queue order break ties.
  for (const auto& [id, product] : fielded) {
    if (!reserve_slot(world.try_get<UnitComponent>(id)->owner_id, product)) {
      world.destroy_entity(id);
    }
  }
  for (auto& [id, interrupted] : buildings) {
    auto& prod = *world.try_get<ProductionComponent>(id);
    if (prod.in_progress && is_temple_recruit(prod.product_type) &&
        !reserve_slot(world.try_get<UnitComponent>(id)->owner_id, prod.product_type)) {
      clear_current_job(prod);
      interrupted = true;
    }
  }
  for (const auto& [id, interrupted] : buildings) {
    auto& prod = *world.try_get<ProductionComponent>(id);
    const int owner_id = world.try_get<UnitComponent>(id)->owner_id;
    std::erase_if(prod.production_queue, [&](Game::Units::TroopType product) {
      return is_temple_recruit(product) && !reserve_slot(owner_id, product);
    });
    if (interrupted) {
      start_next_queued_job(prod, resolve_nation_id(world, owner_id));
    }
  }
}

void tick_completion_effects(Engine::Core::World& world, float delta_time) {
  for (auto* entity :
       world.collect_entities_with<Engine::Core::ProductionCompletionComponent>()) {
    auto* effect = entity->get_component<Engine::Core::ProductionCompletionComponent>();
    effect->remaining -= std::max(delta_time, 0.0F);
    if (effect->remaining <= 0.0F) {
      entity->remove_component<Engine::Core::ProductionCompletionComponent>();
    }
  }
}

void advance_unit_training(Engine::Core::World& world, float delta_time) {
  for (auto [entity_ref, prod_ref] :
       world.entity_view<Engine::Core::ProductionComponent>()) {
    Engine::Core::Entity* e = &entity_ref;
    auto* prod = &prod_ref;

    if (world.has<Engine::Core::DismantleSiteComponent>(e->get_id())) {
      continue;
    }

    auto* unit_comp = world.try_get<Engine::Core::UnitComponent>(e->get_id());
    if ((unit_comp != nullptr) && Game::Core::is_neutral_owner(unit_comp->owner_id)) {
      continue;
    }
    if (unit_comp != nullptr && !Engine::Core::is_live_entity(*e)) {
      continue;
    }

    prod->reserve_short =
        unit_comp != nullptr &&
        ProductionService::reserve_is_short(
            *prod, unit_comp->spawn_type, owner_nation(world, unit_comp->owner_id));

    if (prod->rally_default && !prod->assembly_cached && unit_comp != nullptr &&
        unit_comp->spawn_type == Game::Units::SpawnType::Barracks) {
      if (const auto* transform =
              world.try_get<Engine::Core::TransformComponent>(e->get_id())) {
        const QVector3D assembly = barracks_assembly_point(*transform, *prod);
        prod->rally_x = assembly.x();
        prod->rally_z = assembly.z();
      }
    }

    if (!prod->in_progress) {
      continue;
    }
    advance_training_job(world, *e, *prod, unit_comp, delta_time);
  }
}

} // namespace Game::Systems::ProductionTasks
