#include "app/economy/production_readouts.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

#include "app/economy/resource_text.h"
#include "app/economy/unit_profile.h"
#include "game/core/component_core.h"
#include "game/core/component_economy.h"
#include "game/core/world.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/builder_product_types.h"
#include "game/systems/economy/construction_cost_catalog.h"
#include "game/systems/economy/food_targets.h"
#include "game/systems/economy/marketplace_system.h"
#include "game/systems/economy/nation_economy_system.h"
#include "game/systems/economy/nation_recruitment.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/economy/production_system_shared_site.h"
#include "game/systems/economy/recruitment_gate.h"
#include "game/systems/harvest_yields.h"
#include "game/systems/nation_id.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_queries.h"
#include "game/systems/recruitment_rules.h"
#include "game/systems/troop_profile_service.h"
#include "game/units/commander_catalog.h"
#include "game/units/troop_config.h"
#include "game/units/troop_type.h"
#include "game/util/asset_text.h"

namespace App::Economy {

namespace {

void reserve_forecast(Engine::Core::World& world,
                      int owner,
                      Engine::Core::EntityID id,
                      QVariantMap& state) {
  using namespace Engine::Core;
  const auto* camp = world.try_get<TransformComponent>(id);
  if (!camp || !world.has<ProductionComponent>(id)) {
    return;
  }
  const int grant = Game::Systems::civilian_reserve_grant(world, owner);
  const auto* nation = Game::Systems::owner_nation(world, owner);
  const auto gate = Game::Systems::barracks_gate(*camp).position;
  std::map<EntityID, int> incoming;
  float eta = std::numeric_limits<float>::max();
  int next = 0;
  for (auto [carrier, delivery] : world.view<CivilianDeliveryComponent>()) {
    const auto* unit = world.try_get<UnitComponent>(carrier);
    const auto* pos = world.try_get<TransformComponent>(carrier);
    if (!unit || !pos || unit->owner_id != owner || unit->health <= 0) {
      continue;
    }
    const int amount = delivery.reserve_cargo > 0 ? delivery.reserve_cargo : grant;
    incoming[delivery.target_barracks_id] += amount;
    if (delivery.target_barracks_id == id && unit->speed > 0) {
      const float seconds =
          std::hypot(pos->position.x - gate.x(), pos->position.z - gate.z()) /
          unit->speed;
      if (seconds < eta) {
        eta = seconds;
        next = amount;
      }
    }
  }
  int levy = 0;
  int homes = 0;
  int exhausted = 0;
  float rate = 0.0F;
  QVariantList destinations;
  constexpr int cargo = Game::Systems::k_civilian_delivery_reserve_grant;
  for (auto [other, prod, unit, pos] :
       world.view<ProductionComponent, UnitComponent, TransformComponent>()) {
    if (unit.owner_id != owner || unit.health <= 0 || other == id) {
      continue;
    }
    const float dx = pos.position.x - camp->position.x;
    const float dz = pos.position.z - camp->position.z;
    if (unit.spawn_type == Game::Units::SpawnType::Home) {
      ++homes;
      if (nation && std::hypot(dx, dz) <= nation->economy.levy_radius) {
        levy += nation->economy.levy_men_per_home;
      }
      const auto* home = world.try_get<HomeComponent>(other);
      if (prod.max_units > 0 && prod.produced_count >= prod.max_units) {
        ++exhausted;
      } else if (home && home->reports_to_barracks && prod.in_progress &&
                 prod.build_time > 0.0F) {
        rate += 60.0F * grant / prod.build_time;
      }
    } else if (unit.spawn_type == Game::Units::SpawnType::Barracks) {
      destinations.append(QVariantMap{
          {"id", static_cast<qulonglong>(other)},
          {"reserve", prod.manpower_available},
          {"room", prod.manpower_limit() - prod.manpower_available - incoming[other]},
          {"dx", qRound(dx)},
          {"dz", qRound(dz)}});
    }
  }
  if (nation && nation->economy.levy_interval_seconds > 0.0F) {
    state["levy_amount"] = levy;
    state["levy_rate"] = qRound(60.0F * levy / nation->economy.levy_interval_seconds);
  }
  state["source_id"] = static_cast<qulonglong>(id);
  state["caravan_size"] = cargo;
  state["destinations"] = destinations;
  state["delivery_grant"] = grant;
  state["active_home_rate"] = qRound(rate);
  state["homes_exhausted"] = homes > 0 && homes == exhausted;
  state["incoming"] = incoming[id];
  state["next_amount"] = next;
  state["delivery_eta"] = next > 0 ? static_cast<int>(std::ceil(eta)) : -1;
}

} // namespace

auto selected_barracks_state(Engine::Core::World* world,
                             int local_owner_id) -> QVariantMap {
  QVariantMap m;
  m["has_barracks"] = false;
  m["in_progress"] = false;
  m["time_remaining"] = 0.0;
  m["build_time"] = 0.0;
  m["produced_count"] = 0;
  m["max_units"] = 0;
  m["villager_cost"] = 1;
  m["manpower_available"] = 0;
  m["reserve_short"] = false;
  m["cheapest_recruit_cost"] = 0;

  if (world == nullptr) {
    return m;
  }

  auto* selection_system = &Game::Session::session_for(*world).selection();
  if (selection_system == nullptr) {
    return m;
  }

  Game::Systems::ProductionState st;
  Game::Systems::ProductionService::get_selected_barracks_state(
      *world, selection_system->get_selected_units(), local_owner_id, st);

  m["has_barracks"] = st.has_barracks;
  if (st.has_barracks) {
    reserve_forecast(
        *world,
        local_owner_id,
        Game::Systems::ProductionService::find_selected_barracks(
            *world, selection_system->get_selected_units(), local_owner_id),
        m);
  }
  m["in_progress"] = st.in_progress;

  m["levy_seconds"] = -1.0;
  if (auto* levy = world->get_system<Game::Systems::NationEconomySystem>()) {
    m["levy_seconds"] =
        static_cast<double>(levy->seconds_to_next_levy(*world, local_owner_id));
  }
  m["product_type"] =
      QString::fromStdString(Game::Units::troop_typeToString(st.product_type));
  m["time_remaining"] = st.time_remaining;
  m["build_time"] = st.build_time;
  m["produced_count"] = st.produced_count;
  m["max_units"] = st.max_units;
  m["villager_cost"] = st.villager_cost;
  m["manpower_available"] = st.manpower_available;
  m["queue_size"] = st.queue_size;
  m["nation_id"] =
      QString::fromStdString(Game::Systems::nation_id_to_string(st.nation_id));
  m["reserve_short"] = st.reserve_short;
  m["cheapest_recruit_cost"] = st.cheapest_recruit_cost;

  QVariantList queue_list;
  for (const auto& unit_type : st.production_queue) {
    queue_list.append(
        QString::fromStdString(Game::Units::troop_typeToString(unit_type)));
  }
  m["production_queue"] = queue_list;
  m["repeat_product"] =
      st.repeat_active
          ? QString::fromStdString(Game::Units::troop_typeToString(st.repeat_product))
          : QString();

  return m;
}

auto selected_builder_state(Engine::Core::World* world) -> QVariantMap {
  QVariantMap m;
  m["in_progress"] = false;
  m["time_remaining"] = 0.0;
  m["build_time"] = 10.0;
  m["product_type"] = "";
  m["nation_id"] = "";
  m["available_builders"] = 0;

  if (world == nullptr) {
    return m;
  }

  auto* selection_system = &Game::Session::session_for(*world).selection();
  if (selection_system == nullptr) {
    return m;
  }

  const auto& selected = selection_system->get_selected_units();
  for (auto id : selected) {
    auto* e = world->get_entity(id);
    if (e == nullptr) {
      continue;
    }

    auto* builder_prod = e->get_component<Engine::Core::BuilderProductionComponent>();
    if (builder_prod != nullptr) {
      m["in_progress"] =
          builder_prod->in_progress || builder_prod->has_construction_site;

      m["gathering"] =
          Game::Systems::is_gather_builder_product(builder_prod->product_type);
      m["time_remaining"] = builder_prod->time_remaining;
      m["build_time"] = builder_prod->build_time;
      m["product_type"] = QString::fromStdString(builder_prod->product_type);
      m["queued_sites"] = static_cast<int>(builder_prod->queued_structure_sites.size());

      QStringList buildable_items;
      if (const auto* unit = world->try_get<Engine::Core::UnitComponent>(id)) {
        m["nation_id"] =
            QString::fromStdString(Game::Systems::nation_id_to_string(unit->nation_id));
        m["available_builders"] =
            Game::Systems::ProductionTasks::available_siege_builders(
                *world, selected, unit->owner_id);
        const auto rules = Game::Session::session_for(*world).rules();
        const auto* nation = Game::Systems::owner_nation(*world, unit->owner_id);
        for (const auto type : Game::Systems::k_buildable_items) {
          if (Game::Systems::nation_may_build(nation, rules, type, world)) {
            buildable_items.append(Game::Units::spawn_typeToQString(type));
          }
        }
      }
      m["buildable_items"] = buildable_items;
      return m;
    }
  }

  return m;
}

auto selected_farm_state(Engine::Core::World* world,
                         int local_owner_id) -> QVariantMap {
  QVariantMap m;
  m["has_farm"] = false;
  m["nation_id"] = "";
  m["growth"] = 0.0;
  m["ripe"] = false;
  m["seconds_to_ripe"] = 0.0;
  m["cycle_seconds"] = static_cast<double>(Game::Systems::k_farm_growth_cycle_seconds);
  m["yield"] = Game::Systems::k_harvest_grain_food_reward;
  m["harvests"] = 0;
  m["claimed"] = false;

  if (world == nullptr) {
    return m;
  }

  auto* selection_system = &Game::Session::session_for(*world).selection();
  if (selection_system == nullptr) {
    return m;
  }

  for (auto id : selection_system->get_selected_units()) {
    auto* e = world->get_entity(id);
    if (e == nullptr) {
      continue;
    }
    auto* unit = e->get_component<Engine::Core::UnitComponent>();
    auto* farm = e->get_component<Engine::Core::FarmComponent>();
    if (unit == nullptr || farm == nullptr ||
        unit->spawn_type != Game::Units::SpawnType::Farm ||
        unit->owner_id != local_owner_id) {
      continue;
    }

    m["has_farm"] = true;
    m["nation_id"] =
        QString::fromStdString(Game::Systems::nation_id_to_string(unit->nation_id));
    m["growth"] = static_cast<double>(std::clamp(farm->growth, 0.0F, 1.0F));
    m["ripe"] = farm->ripe();
    m["seconds_to_ripe"] = static_cast<double>(
        std::max(0.0F, (1.0F - farm->growth) * farm->cycle_seconds));
    m["cycle_seconds"] = static_cast<double>(farm->cycle_seconds);
    m["harvests"] = farm->harvests;
    m["claimed"] = Game::Systems::food_target_claimed(*world, id);
    return m;
  }
  return m;
}

auto selected_marketplace_state(Engine::Core::World* world,
                                int local_owner_id) -> QVariantMap {
  QVariantMap m;
  m["has_marketplace"] = false;
  m["nation_id"] = "";
  m["trade_quantity"] = 0;
  m["buy_prices"] = QVariantMap{};
  m["sell_prices"] = QVariantMap{};

  if (world == nullptr) {
    return m;
  }

  auto* selection_system = &Game::Session::session_for(*world).selection();
  if (selection_system == nullptr) {
    return m;
  }

  auto const& selected = selection_system->get_selected_units();
  for (auto id : selected) {
    auto* e = world->get_entity(id);
    if (e == nullptr) {
      continue;
    }

    auto* unit = e->get_component<Engine::Core::UnitComponent>();
    if (unit == nullptr || unit->spawn_type != Game::Units::SpawnType::Marketplace ||
        unit->owner_id != local_owner_id) {
      continue;
    }

    auto const& rates = Game::Session::session_for(*world).marketplace().get_rates();
    QVariantMap buy_prices;
    buy_prices["food"] = rates.buy_price_food;
    buy_prices["wood"] = rates.buy_price_wood;
    buy_prices["stone"] = rates.buy_price_stone;
    buy_prices["iron"] = rates.buy_price_iron;

    QVariantMap sell_prices;
    sell_prices["food"] = rates.sell_price_food;
    sell_prices["wood"] = rates.sell_price_wood;
    sell_prices["stone"] = rates.sell_price_stone;
    sell_prices["iron"] = rates.sell_price_iron;

    m["has_marketplace"] = true;
    m["nation_id"] =
        QString::fromStdString(Game::Systems::nation_id_to_string(unit->nation_id));
    m["trade_quantity"] = rates.trade_quantity;
    m["buy_prices"] = buy_prices;
    m["sell_prices"] = sell_prices;
    return m;
  }

  return m;
}

auto selected_home_state(Engine::Core::World* world,
                         int local_owner_id) -> QVariantMap {
  QVariantMap m;
  m["has_home"] = false;
  m["in_progress"] = false;
  m["time_remaining"] = 0.0;
  m["build_time"] = 0.0;
  m["produced_count"] = 0;
  m["max_units"] = 0;
  m["villager_cost"] = 1;
  m["manpower_available"] = 0;
  m["queue_size"] = 0;
  m["product_type"] = "";
  m["production_queue"] = QVariantList{};
  m["nation_id"] = "";
  m["reports_to_barracks"] = true;

  if (world == nullptr) {
    return m;
  }

  auto* selection_system = &Game::Session::session_for(*world).selection();
  if (selection_system == nullptr) {
    return m;
  }

  for (const auto id : selection_system->get_selected_units()) {
    const auto* unit = world->try_get<Engine::Core::UnitComponent>(id);
    const auto* home = world->try_get<Engine::Core::HomeComponent>(id);
    if (unit != nullptr && home != nullptr && unit->owner_id == local_owner_id) {
      m["reports_to_barracks"] = home->reports_to_barracks;
      m["upgraded"] = unit->building_upgraded;
      m["upgraded_capacity"] =
          Game::Systems::BuildingResearch::k_upgraded_home_civilians;
      break;
    }
  }

  Game::Systems::ProductionState st;
  Game::Systems::ProductionService::get_selected_home_state(
      *world, selection_system->get_selected_units(), local_owner_id, st);

  m["has_home"] = st.has_home;
  m["in_progress"] = st.in_progress;
  m["product_type"] =
      QString::fromStdString(Game::Units::troop_typeToString(st.product_type));
  m["time_remaining"] = st.time_remaining;
  m["build_time"] = st.build_time;
  m["produced_count"] = st.produced_count;
  m["max_units"] = st.max_units;
  m["villager_cost"] = st.villager_cost;
  m["manpower_available"] = st.manpower_available;
  m["queue_size"] = st.queue_size;
  m["nation_id"] =
      QString::fromStdString(Game::Systems::nation_id_to_string(st.nation_id));
  m["reserve_short"] = st.reserve_short;
  m["cheapest_recruit_cost"] = st.cheapest_recruit_cost;

  QVariantList queue_list;
  for (const auto& unit_type : st.production_queue) {
    queue_list.append(
        QString::fromStdString(Game::Units::troop_typeToString(unit_type)));
  }
  m["production_queue"] = queue_list;

  return m;
}

auto selected_temple_state(Engine::Core::World* world,
                           int local_owner_id) -> QVariantMap {
  QVariantMap m;
  m["has_temple"] = false;
  m["healer_count"] = 0;
  m["healer_limit"] = Game::Systems::k_healer_limit;
  m["philosopher_count"] = 0;
  m["philosopher_limit"] = Game::Systems::k_philosopher_limit;
  m["in_progress"] = false;
  m["time_remaining"] = 0.0;
  m["build_time"] = 0.0;
  m["produced_count"] = 0;
  m["max_units"] = 0;
  m["villager_cost"] = 1;
  m["manpower_available"] = 0;
  m["queue_size"] = 0;
  m["product_type"] = "";
  m["production_queue"] = QVariantList{};
  m["nation_id"] = "";

  if (world == nullptr) {
    return m;
  }

  auto* selection_system = &Game::Session::session_for(*world).selection();
  if (selection_system == nullptr) {
    return m;
  }

  Game::Systems::ProductionState st;
  Game::Systems::ProductionService::get_selected_temple_state(
      *world, selection_system->get_selected_units(), local_owner_id, st);

  m["has_temple"] = st.has_temple;
  if (st.has_temple) {
    m["healer_count"] = Game::Systems::squads_fielded_or_training(
        *world, local_owner_id, Game::Units::TroopType::Healer);
    m["philosopher_count"] = Game::Systems::squads_fielded_or_training(
        *world, local_owner_id, Game::Units::TroopType::Philosopher);
  }
  m["in_progress"] = st.in_progress;
  m["product_type"] =
      QString::fromStdString(Game::Units::troop_typeToString(st.product_type));
  m["time_remaining"] = st.time_remaining;
  m["build_time"] = st.build_time;
  m["produced_count"] = st.produced_count;
  m["max_units"] = st.max_units;
  m["villager_cost"] = st.villager_cost;
  m["manpower_available"] = st.manpower_available;
  m["queue_size"] = st.queue_size;
  m["nation_id"] =
      QString::fromStdString(Game::Systems::nation_id_to_string(st.nation_id));
  m["reserve_short"] = st.reserve_short;
  m["cheapest_recruit_cost"] = st.cheapest_recruit_cost;
  m["repeat_product"] =
      st.repeat_active
          ? QString::fromStdString(Game::Units::troop_typeToString(st.repeat_product))
          : QString();

  QVariantList queue_list;
  for (const auto& unit_type : st.production_queue) {
    queue_list.append(
        QString::fromStdString(Game::Units::troop_typeToString(unit_type)));
  }
  m["production_queue"] = queue_list;

  return m;
}

auto unit_production_info(const Game::Systems::NationRegistry& nations,
                          const QString& unit_type,
                          const QString& nation_id) -> QVariantMap {
  QVariantMap info = unit_profile(nations, unit_type, nation_id);
  if (info.value("valid").toBool()) {
    return info;
  }

  const auto& config = Game::Units::TroopConfig::instance();
  const std::string type_str = unit_type.toStdString();
  info["cost"] = config.get_production_cost(type_str);
  info["resource_costs"] = QVariantMap{};
  info["build_time"] = static_cast<double>(config.get_build_time(type_str));
  info["individuals_per_unit"] = config.get_individuals_per_unit(type_str);
  return info;
}

auto construction_info(const QString& item_type) -> QVariantMap {
  QVariantMap info;
  std::string const item_str = item_type.toStdString();
  info["build_time"] =
      static_cast<double>(Game::Systems::construction_build_time(item_str));
  info["resource_costs"] = to_variant_map(construction_costs(item_type));
  info["crew_required"] = Game::Systems::ProductionTasks::siege_crew_required(item_str);
  info["display_name"] = item_type;
  return info;
}

} // namespace App::Economy
