#include "app/economy/hiring_readout.h"

#include <QCoreApplication>
#include <QVariantList>

#include <algorithm>

#include "app/economy/resource_text.h"
#include "app/orders/order_feedback.h"
#include "game/core/component_core.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/game_config.h"
#include "game/session/selection_service.h"
#include "game/session/session_context.h"
#include "game/systems/economy/nation_economy_system.h"
#include "game/systems/economy/nation_recruitment.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_queries.h"
#include "game/systems/player_resource_registry.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"
#include "game/util/asset_text.h"

namespace App::Economy {

namespace {

using Game::Systems::ProductionResult;
using Game::Systems::ProductionService;
using Game::Util::k_units_context;
using Game::Util::tr_asset;

auto blocked_reason(const Engine::Core::World& world,
                    int owner_id,
                    const Game::Systems::RecruitQuote& quote,
                    ProductionResult result) -> QString {
  switch (result) {
  case ProductionResult::Success:
    return {};
  case ProductionResult::InsufficientResources: {
    const auto available =
        Game::Session::session_for(world).economy().get_all(owner_id);
    Game::Systems::ResourceAmounts missing;
    for (const auto type : Game::Systems::k_all_resource_types) {
      missing.set(type, std::max(0, quote.resources.get(type) - available.get(type)));
    }
    return App::Core::missing_resources_reason(missing).text;
  }
  case ProductionResult::QueueFull:
    return App::Core::training_queue_full_reason().text;
  case ProductionResult::GlobalTroopLimitReached:
    return App::Core::army_cap_reason(
               Game::Systems::authoritative_troop_count_for(world, owner_id),
               Game::GameConfig::instance().get_max_troops_per_player())
        .text;
  case ProductionResult::TypeLimitReached:
    return QCoreApplication::translate(
               "RosterCommands", "You already field the most of these: %1 squads.")
        .arg(quote.max_squads);
  default:
    return App::Core::no_eligible_units_reason(App::Core::OrderKind::Recruit).text;
  }
}

auto offer(Engine::Core::World& world,
           Engine::Core::EntityID building_id,
           int owner_id,
           const QString& key,
           const QString& name,
           Game::Units::TroopType troop,
           std::optional<Game::Systems::NationID> band,
           int upkeep) -> QVariantMap {
  const auto quote = Game::Systems::quote_recruit(world, owner_id, troop, band);
  const auto ruling =
      ProductionService::can_start_production(world, building_id, troop, band);
  QVariantMap entry;
  entry["key"] = key;
  entry["unit_type"] = QString::fromStdString(Game::Units::troop_typeToString(troop));
  entry["nation_id"] =
      QString::fromStdString(Game::Systems::nation_id_to_string(quote.troop_nation));
  entry["display_name"] = name;
  entry["cost"] = quote.manpower;
  entry["resource_costs"] = to_variant_map(quote.resources);
  entry["build_time"] = static_cast<double>(quote.build_time);
  entry["men"] = quote.individuals;
  entry["upkeep_per_minute"] = upkeep;
  entry["available"] = ruling == ProductionResult::Success;
  entry["blocked_reason"] = blocked_reason(world, owner_id, quote, ruling);
  return entry;
}

} // namespace

auto selected_hiring_state(Engine::Core::World* world,
                           int local_owner_id) -> QVariantMap {
  QVariantMap m;
  m["has_hiring"] = false;
  if (world == nullptr) {
    return m;
  }
  const auto& selected =
      Game::Session::session_for(*world).selection().get_selected_units();
  const Engine::Core::UnitComponent* building = nullptr;
  Engine::Core::EntityID building_id = 0;
  for (const auto id : selected) {
    const auto* unit = world->try_get<Engine::Core::UnitComponent>(id);
    if (unit != nullptr && unit->health > 0 && unit->owner_id == local_owner_id &&
        Game::Units::is_hiring_building(unit->spawn_type)) {
      building = unit;
      building_id = id;
      break;
    }
  }
  const auto* nation = Game::Systems::owner_nation(*world, local_owner_id);
  if (building == nullptr || nation == nullptr) {
    return m;
  }
  const bool is_camp = building->spawn_type == Game::Units::SpawnType::MercenaryCamp;
  m["has_hiring"] = true;
  m["building_type"] =
      QString::fromStdString(Game::Units::spawn_typeToString(building->spawn_type));
  m["nation_id"] =
      QString::fromStdString(Game::Systems::nation_id_to_string(building->nation_id));
  m["health"] = building->health;
  m["max_health"] = building->max_health;
  m["queue_limit"] = is_camp ? ProductionService::k_mercenary_queue_limit
                             : ProductionService::k_other_queue_limit;
  m["upkeep_per_minute"] =
      Game::Systems::NationEconomySystem::upkeep_per_minute(*world, local_owner_id);
  m["income_per_minute"] = Game::Systems::NationEconomySystem::trade_income_per_minute(
      *world, local_owner_id);
  if (const auto* production =
          world->try_get<Engine::Core::ProductionComponent>(building_id)) {
    m["in_progress"] = production->in_progress;
    m["time_remaining"] = static_cast<double>(production->time_remaining);
    m["build_time"] = static_cast<double>(production->build_time);
    m["product_type"] = QString::fromStdString(
        Game::Units::troop_typeToString(production->product_type));
    m["product_nation"] = QString::fromStdString(Game::Systems::nation_id_to_string(
        production->has_product_nation ? production->product_nation : nation->id));
    QStringList queue;
    for (const auto troop : production->production_queue) {
      queue.append(QString::fromStdString(Game::Units::troop_typeToString(troop)));
    }
    m["production_queue"] = queue;
  }

  QVariantList offers;
  if (is_camp) {
    for (const auto& band : nation->mercenary_bands) {
      offers.append(offer(
          *world,
          building_id,
          local_owner_id,
          QString::fromStdString(Game::Systems::nation_id_to_string(band.nation) + "/" +
                                 Game::Units::troop_typeToString(band.unit_type)),
          tr_asset(k_units_context, band.display_name),
          band.unit_type,
          band.nation,
          band.upkeep_per_minute));
    }
  } else {
    for (const auto& troop : nation->available_troops) {
      if (!troop.recruitable ||
          nation->recruiting_building(troop.unit_type) != building->spawn_type) {
        continue;
      }
      const auto quote =
          Game::Systems::quote_recruit(*world, local_owner_id, troop.unit_type);
      if (quote.max_squads > 0) {
        m["squad_limit"] = quote.max_squads;
        m["committed_squads"] = Game::Systems::squads_fielded_or_training(
            *world, local_owner_id, troop.unit_type);
      }
      offers.append(offer(
          *world,
          building_id,
          local_owner_id,
          QString::fromStdString(Game::Units::troop_typeToString(troop.unit_type)),
          tr_asset(k_units_context, troop.display_name),
          troop.unit_type,
          std::nullopt,
          0));
    }
  }
  m["offers"] = offers;
  return m;
}

} // namespace App::Economy
