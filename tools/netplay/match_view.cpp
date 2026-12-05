#include "match_view.h"

#include <QJsonArray>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "game/command/command_queue.h"
#include "game/core/component_core.h"
#include "game/core/component_structures.h"
#include "game/core/world.h"
#include "game/game_config.h"
#include "game/map/visibility_service.h"
#include "game/session/session_context.h"
#include "game/systems/builder_product_types.h"
#include "game/systems/combat_system/target_rules.h"
#include "game/systems/economy/build_site.h"
#include "game/systems/economy/construction_cost_catalog.h"
#include "game/systems/economy/nation_recruitment.h"
#include "game/systems/economy/production_service.h"
#include "game/systems/nation_registry.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/troop_count_registry.h"
#include "game/systems/unit_activity.h"
#include "game/units/spawn_type.h"
#include "game/units/troop_type.h"

namespace Netplay {
namespace {

using Engine::Core::EntityID;

auto error(const QString& why) -> QJsonObject {
  return {{"ok", false}, {"error", why}};
}

auto rounded(float value) -> double {
  return std::round(static_cast<double>(value));
}

auto type_name(Game::Units::SpawnType type) -> QString {
  return Game::Units::spawn_typeToQString(type);
}

auto parse_number(const QString& word, float& out) -> bool {
  bool ok = false;
  out = word.toFloat(&ok);
  return ok && std::isfinite(out);
}

auto parse_id(const QString& word, EntityID& out) -> bool {
  bool ok = false;
  out = static_cast<EntityID>(word.toULongLong(&ok));
  return ok;
}

struct Seen {
  EntityID id = 0;
  const Engine::Core::UnitComponent* unit = nullptr;
  const Engine::Core::TransformComponent* transform = nullptr;
  bool mine = false;
  bool ally = false;
};

// Every living unit and building this seat may know about right now.
auto visible_to(Game::Session::SessionContext& session,
                int owner) -> std::vector<Seen> {
  std::vector<Seen> seen;
  auto& world = session.world();
  const auto& owners = session.owners();
  const auto* grid = std::as_const(session.simulation_visibility()).grid_for(owner);
  for (auto [id, unit, transform] :
       world.view<const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent>()) {
    if (unit.health <= 0) {
      continue;
    }
    const bool mine = unit.owner_id == owner;
    const bool ally = !mine && owners.are_allies(unit.owner_id, owner);
    if (!mine && !ally) {
      if (grid == nullptr ||
          !grid->is_visible_world(transform.position.x, transform.position.z) ||
          Game::Systems::Combat::concealed_from(world.get_entity(id), owner)) {
        continue;
      }
    }
    seen.push_back({id, &unit, &transform, mine, ally});
  }
  return seen;
}

auto wanted_side(const Seen& entry, const QString& side) -> bool {
  if (side.isEmpty() || side == QLatin1String("all")) {
    return true;
  }
  if (side == QLatin1String("mine")) {
    return entry.mine;
  }
  return side == QLatin1String("enemy") && !entry.mine && !entry.ally &&
         entry.unit->owner_id > 0;
}

auto describe(Game::Session::SessionContext& session,
              const Seen& entry) -> QJsonObject {
  QJsonObject row{{"id", static_cast<qint64>(entry.id)},
                  {"type", type_name(entry.unit->spawn_type)},
                  {"owner", entry.unit->owner_id},
                  {"side",
                   entry.mine                 ? "mine"
                   : entry.ally               ? "ally"
                   : entry.unit->owner_id > 0 ? "enemy"
                                              : "neutral"},
                  {"x", rounded(entry.transform->position.x)},
                  {"z", rounded(entry.transform->position.z)},
                  {"hp", entry.unit->health},
                  {"max_hp", entry.unit->max_health}};
  if (entry.mine) {
    const auto activity =
        Game::Systems::classify_unit_activity(session.world(), entry.id);
    row["doing"] = QString::fromUtf8(
        Game::Systems::activity_kind_id(activity.kind).data(),
        static_cast<qsizetype>(Game::Systems::activity_kind_id(activity.kind).size()));
  }
  return row;
}

// The simulation also accepts types outside a nation's roster, which no player
// can pick on screen.
auto offered_at(Game::Session::SessionContext& session,
                const Engine::Core::UnitComponent& building,
                Game::Units::TroopType type) -> bool {
  if (building.spawn_type == Game::Units::SpawnType::MercenaryCamp) {
    return true;
  }
  const auto* nation = session.nations().get_nation_for_player(building.owner_id);
  return nation != nullptr && nation->get_troop(type) != nullptr;
}

} // namespace

MatchView::MatchView(Game::Session::SessionContext& session, int owner)
    : m_session(session)
    , m_owner(owner) {
}

auto MatchView::resources() const -> QJsonObject {
  QJsonObject stock;
  for (const auto type : Game::Systems::k_all_resource_types) {
    stock[QLatin1String(Game::Systems::resource_type_key(type))] =
        m_session.economy().get(m_owner, type);
  }
  return {{"ok", true},
          {"resources", stock},
          {"troops", m_session.troop_counts().get_troop_count(m_owner)},
          {"troop_limit", Game::GameConfig::instance().get_max_troops_per_player()}};
}

auto MatchView::units(const QString& side) const -> QJsonObject {
  QJsonArray rows;
  for (const auto& entry : visible_to(m_session, m_owner)) {
    if (!Game::Units::is_building_spawn(entry.unit->spawn_type) &&
        !Game::Units::is_wildlife_spawn(entry.unit->spawn_type) &&
        wanted_side(entry, side)) {
      rows.append(describe(m_session, entry));
    }
  }
  return {{"ok", true}, {"units", rows}};
}

auto MatchView::buildings(const QString& side) const -> QJsonObject {
  QJsonArray rows;
  for (const auto& entry : visible_to(m_session, m_owner)) {
    if (!Game::Units::is_building_spawn(entry.unit->spawn_type) ||
        !wanted_side(entry, side)) {
      continue;
    }
    QJsonObject row = describe(m_session, entry);
    row.remove("doing");
    if (entry.mine) {
      if (const auto* production =
              m_session.world().try_get<Engine::Core::ProductionComponent>(entry.id)) {
        QJsonObject recruiting{
            {"manpower", production->manpower_available},
            {"queued", static_cast<int>(production->production_queue.size())}};
        if (production->in_progress) {
          recruiting["training"] =
              Game::Units::troop_typeToQString(production->product_type);
          recruiting["seconds_left"] = rounded(production->time_remaining);
        }
        row["recruiting"] = recruiting;
      }
    }
    rows.append(row);
  }
  return {{"ok", true}, {"buildings", rows}};
}

auto MatchView::roster(const QString& building) const -> QJsonObject {
  EntityID id = 0;
  if (!parse_id(building, id)) {
    return error(QStringLiteral("give a building id"));
  }
  const auto* unit = m_session.world().try_get<Engine::Core::UnitComponent>(id);
  if (unit == nullptr || unit->owner_id != m_owner) {
    return error(QStringLiteral("that is not your building"));
  }
  QJsonObject rows;
  for (int value = 0; value <= static_cast<int>(Game::Units::TroopType::Velites);
       ++value) {
    const auto type = static_cast<Game::Units::TroopType>(value);
    if (!offered_at(m_session, *unit, type)) {
      continue;
    }
    using Result = Game::Systems::ProductionResult;
    const auto result = Game::Systems::ProductionService::can_start_production(
        m_session.world(), id, type);
    QString state;
    switch (result) {
    case Result::Success:
      state = QStringLiteral("ready");
      break;
    case Result::InsufficientResources:
      state = QStringLiteral("needs resources");
      break;
    case Result::InsufficientManpower:
      state = QStringLiteral("needs manpower");
      break;
    case Result::NeedsBuilding:
      state = QStringLiteral("needs another building");
      break;
    case Result::GlobalTroopLimitReached:
    case Result::PerBarracksLimitReached:
    case Result::TypeLimitReached:
      state = QStringLiteral("at its limit");
      break;
    case Result::AlreadyInProgress:
    case Result::QueueFull:
      state = QStringLiteral("queue full");
      break;
    default:
      continue;
    }
    const auto quote = Game::Systems::quote_recruit(m_session.world(), m_owner, type);
    QJsonObject row{{"state", state}, {"manpower", quote.manpower}};
    for (const auto resource : Game::Systems::k_all_resource_types) {
      if (quote.resources.get(resource) > 0) {
        row[QLatin1String(Game::Systems::resource_type_key(resource))] =
            quote.resources.get(resource);
      }
    }
    if (result == Result::NeedsBuilding && quote.requires_building.has_value()) {
      row["needs"] = type_name(*quote.requires_building);
    }
    rows[Game::Units::troop_typeToQString(type)] = row;
  }
  return {{"ok", true}, {"recruits", rows}};
}

auto MatchView::holdings() const -> Holdings {
  Holdings result;
  for (auto [id, unit] : m_session.world().view<const Engine::Core::UnitComponent>()) {
    if (unit.owner_id == m_owner && unit.health > 0 &&
        unit.spawn_type != Game::Units::SpawnType::Civilian) {
      result[static_cast<std::uint64_t>(id)] = {type_name(unit.spawn_type),
                                                unit.health};
    }
  }
  return result;
}

auto MatchView::order(const QStringList& words) -> QJsonObject {
  using namespace Game::Command;
  const QString verb = words.value(0);
  auto& world = m_session.world();

  // "3,7,9", a troop type name, "army" (everything that fights) or "all".
  const auto select = [&](const QString& spec) {
    std::vector<EntityID> ids;
    const auto listed = spec.split(',', Qt::SkipEmptyParts);
    for (auto [id, unit] : world.view<const Engine::Core::UnitComponent>()) {
      if (unit.owner_id != m_owner || unit.health <= 0 ||
          Game::Units::is_building_spawn(unit.spawn_type)) {
        continue;
      }
      const bool builder = unit.spawn_type == Game::Units::SpawnType::Builder;
      const bool civilian = unit.spawn_type == Game::Units::SpawnType::Civilian;
      if (spec == QLatin1String("all") ||
          (spec == QLatin1String("army") && !builder && !civilian) ||
          spec == type_name(unit.spawn_type) ||
          listed.contains(QString::number(static_cast<qint64>(id)))) {
        ids.push_back(id);
      }
    }
    return ids;
  };
  const auto send = [&](Payload payload, int subjects) -> QJsonObject {
    m_session.commands().submit(Source::LocalPlayer, m_owner, std::move(payload));
    return {{"ok", true}, {"sent", verb}, {"subjects", subjects}};
  };
  const auto point = [&](int at, QVector3D& out) {
    float x = 0.0F;
    float z = 0.0F;
    if (!parse_number(words.value(at), x) || !parse_number(words.value(at + 1), z)) {
      return false;
    }
    out = QVector3D(x, 0.0F, z);
    return true;
  };

  if (verb == QLatin1String("produce")) {
    EntityID building = 0;
    Game::Units::TroopType product{};
    if (!parse_id(words.value(1), building) ||
        !Game::Units::try_parse_troop_type(words.value(2), product)) {
      return error(QStringLiteral("produce <building id> <troop> [count]"));
    }
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(building);
    if (unit == nullptr || unit->owner_id != m_owner) {
      return error(QStringLiteral("that is not your building"));
    }
    if (!offered_at(m_session, *unit, product) ||
        Game::Systems::ProductionService::can_start_production(
            world, building, product) != Game::Systems::ProductionResult::Success) {
      return error(
          QStringLiteral("cannot recruit that now; see roster %1").arg(words.value(1)));
    }
    return send(Produce{.building = building,
                        .product = product,
                        .count = std::clamp(words.value(3, "1").toInt(), 1, 10)},
                1);
  }
  if (verb == QLatin1String("rally")) {
    EntityID building = 0;
    QVector3D at;
    if (!parse_id(words.value(1), building) || !point(2, at)) {
      return error(QStringLiteral("rally <building id> <x> <z>"));
    }
    return send(SetRallyPoint{.building = building, .position = at}, 1);
  }

  const auto units = select(words.value(1));
  if (units.empty()) {
    return error(QStringLiteral("no units of yours match '%1'").arg(words.value(1)));
  }
  const int count = static_cast<int>(units.size());

  if (verb == QLatin1String("move") || verb == QLatin1String("attackmove")) {
    QVector3D at;
    if (!point(2, at)) {
      return error(QStringLiteral("%1 <ids> <x> <z>").arg(verb));
    }
    // Troops fan out in a block around the point, as a group order does.
    std::vector<QVector3D> targets;
    const int columns = std::max(1, static_cast<int>(std::ceil(std::sqrt(count))));
    for (int i = 0; i < count; ++i) {
      constexpr float k_spacing = 2.5F;
      const int row = i / columns;
      targets.emplace_back(at.x() + (static_cast<float>(i % columns) -
                                     static_cast<float>(columns - 1) * 0.5F) *
                                        k_spacing,
                           0.0F,
                           at.z() + static_cast<float>(row) * k_spacing);
    }
    return send(Move{.units = units,
                     .targets = std::move(targets),
                     .kind = verb == QLatin1String("move")
                                 ? Game::Systems::MoveOrderKind::PlayerMove
                                 : Game::Systems::MoveOrderKind::AttackMove},
                count);
  }
  if (verb == QLatin1String("attack")) {
    EntityID target = 0;
    if (!parse_id(words.value(2), target)) {
      return error(QStringLiteral("attack <ids> <target id>"));
    }
    const auto seen = visible_to(m_session, m_owner);
    if (std::ranges::none_of(
            seen, [target](const Seen& entry) { return entry.id == target; })) {
      return error(QStringLiteral("you cannot see that target"));
    }
    return send(AttackTarget{.units = units, .target = target}, count);
  }
  if (verb == QLatin1String("stop")) {
    return send(Stop{.units = units}, count);
  }
  if (verb == QLatin1String("hold")) {
    return send(SetHold{.units = units, .active = words.value(2) != "off"}, count);
  }
  if (verb == QLatin1String("gather")) {
    const QString what = words.value(2, "any");
    std::string priority;
    if (what == QLatin1String("wood")) {
      priority = Game::Systems::k_builder_product_cut_tree;
    } else if (what == QLatin1String("stone")) {
      priority = Game::Systems::k_builder_product_collect_stone;
    } else if (what == QLatin1String("iron")) {
      priority = Game::Systems::k_builder_product_collect_iron_ore;
    } else if (what == QLatin1String("food")) {
      priority = Game::Systems::k_builder_product_harvest_grain;
    } else if (what != QLatin1String("any") && what != QLatin1String("off")) {
      return error(QStringLiteral("gather <ids> wood|stone|iron|food|any|off"));
    }
    return send(SetAutoGather{.units = units,
                              .active = what != QLatin1String("off"),
                              .priority_product_type = priority},
                count);
  }
  if (verb == QLatin1String("build")) {
    const std::string type = words.value(2).toStdString();
    QVector3D wanted;
    if (type.empty() || !point(3, wanted)) {
      return error(QStringLiteral("build <builder ids> <type> <x> <z>"));
    }
    constexpr float k_search_radius = 12.0F;
    const auto site = Game::Systems::find_clear_site(
        world, type, wanted, k_search_radius, 0.0F, units, {}, true);
    if (!site.has_value()) {
      return error(QStringLiteral("no clear ground for that near the point"));
    }
    auto reply = send(
        StartConstruction{.units = units, .construction_type = type, .site = *site},
        count);
    reply["x"] = rounded(site->x());
    reply["z"] = rounded(site->z());
    if ((*site - wanted).length() > 1.0F) {
      reply["note"] = "placed on the nearest clear ground";
    }
    QJsonObject cost;
    const auto info = Game::Systems::construction_cost_info(type);
    for (const auto resource : Game::Systems::k_all_resource_types) {
      if (info.resource_costs.get(resource) > 0) {
        cost[QLatin1String(Game::Systems::resource_type_key(resource))] =
            info.resource_costs.get(resource);
      }
    }
    reply["cost"] = cost;
    return reply;
  }
  if (verb == QLatin1String("repair")) {
    EntityID structure = 0;
    if (!parse_id(words.value(2), structure)) {
      return error(QStringLiteral("repair <builder ids> <building id>"));
    }
    return send(RepairStructure{.units = units, .structure = structure}, count);
  }
  return error(QStringLiteral("unknown command '%1'; try help").arg(verb));
}

} // namespace Netplay
