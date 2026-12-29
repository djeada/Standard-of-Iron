#include "app/viewmodels/production_view_model.h"

#include <QColor>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QStringView>

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

#include "app/core/client_context.h"
#include "app/economy/hiring_readout.h"
#include "app/economy/production_manager.h"
#include "app/economy/production_readouts.h"
#include "app/orders/command_controller.h"
#include "app/world/focus_target.h"
#include "game/command/command.h"
#include "game/command/command_queue.h"
#include "game/core/component_core.h"
#include "game/core/presentation_coverage.h"
#include "game/core/world.h"
#include "game/render_bridge/selection_controller.h"
#include "game/session/session_context.h"
#include "game/systems/alliance_board.h"
#include "game/systems/economy/marketplace_system.h"
#include "game/systems/economy/nation_economy_system.h"
#include "game/systems/owner_registry.h"
#include "game/systems/player_resource_registry.h"
#include "game/systems/recruitment_rules.h"
#include "game/systems/resource_types.h"
#include "game/units/spawn_type.h"

namespace App::ViewModels {
namespace {

auto research_readout(const Engine::Core::World& world,
                      int owner,
                      const std::vector<Engine::Core::EntityID>& selected)
    -> QVariantMap {
  using namespace Game::Systems;
  const auto* economy = world.get_system<NationEconomySystem>();
  if (economy == nullptr) {
    return {};
  }
  const auto& research = economy->research();
  int available = 0;
  QString nation;
  for (const auto id : selected) {
    const auto* unit = world.try_get<Engine::Core::UnitComponent>(id);
    if (unit == nullptr || unit->owner_id != owner || unit->health <= 0 ||
        unit->spawn_type != Game::Units::SpawnType::Philosopher) {
      continue;
    }
    nation = nation_id_to_qstring(unit->nation_id);
    if (!research.busy(id)) {
      ++available;
    }
  }
  if (nation.isEmpty()) {
    return {};
  }
  const auto status = [&](ResearchTopic topic) {
    const auto study = research.project(owner, topic);
    return QVariantMap{
        {"active", study.active()},
        {"complete", study.completed()},
        {"elapsed", study.elapsed},
        {"selected",
         study.active() &&
             std::ranges::find(selected, study.philosopher) != selected.end()}};
  };
  return {{"nation_id", nation},
          {"available", available},
          {"duration", BuildingResearch::k_study_seconds},
          {"basic_capacity", k_home_lifetime_civilians},
          {"upgraded_capacity", BuildingResearch::k_upgraded_home_civilians},
          {"health_bonus", BuildingResearch::k_masonry_health_percent},
          {"housing", status(ResearchTopic::Housing)},
          {"masonry", status(ResearchTopic::Masonry)}};
}

auto trade_resource_from_key(QStringView key)
    -> std::optional<Game::Systems::ResourceType> {
  if (key == QLatin1String("food")) {
    return Game::Systems::ResourceType::Food;
  }
  if (key == QLatin1String("wood")) {
    return Game::Systems::ResourceType::Wood;
  }
  if (key == QLatin1String("stone")) {
    return Game::Systems::ResourceType::Stone;
  }
  if (key == QLatin1String("iron")) {
    return Game::Systems::ResourceType::Iron;
  }
  return std::nullopt;
}

auto trade_resource_label(QStringView key) -> QString {
  if (key == QLatin1String("food")) {
    return QCoreApplication::translate("ProductionViewModel", "food");
  }
  if (key == QLatin1String("wood")) {
    return QCoreApplication::translate("ProductionViewModel", "wood");
  }
  if (key == QLatin1String("stone")) {
    return QCoreApplication::translate("ProductionViewModel", "stone");
  }
  if (key == QLatin1String("iron")) {
    return QCoreApplication::translate("ProductionViewModel", "iron");
  }
  if (key == QLatin1String("gold")) {
    return QCoreApplication::translate("ProductionViewModel", "gold");
  }
  return key.toString();
}

} // namespace

ProductionViewModel::ProductionViewModel(const App::Core::ClientContext& context,
                                         App::Core::ClientHost& host,
                                         QObject* parent)
    : QObject(parent)
    , m_context(context)
    , m_host(host) {
}

void ProductionViewModel::publish_frame() {
  App::Core::SelectionReadout readout;

  if (m_context.selection != nullptr && m_context.world != nullptr) {
    std::vector<Engine::Core::EntityID> selected;
    m_context.selection->get_selected_unit_ids(selected);
    for (const auto id : selected) {
      const auto* unit = m_context.world->try_get<Engine::Core::UnitComponent>(id);
      if (unit == nullptr) {
        continue;
      }
      const QString type =
          QString::fromStdString(Game::Units::spawn_typeToString(unit->spawn_type));
      readout.selected_types.insert(type);
      if (unit->spawn_type == Game::Units::SpawnType::Philosopher &&
          readout.research.isEmpty()) {
        readout.research =
            research_readout(*m_context.world, m_context.local_owner_id, selected);
      }
      if (!Game::Units::is_building_spawn(unit->spawn_type)) {
        continue;
      }
      if (readout.selected_building_id == 0) {
        readout.selected_building_id = id;
      }
      if (readout.structure.isEmpty() && unit->health > 0 &&
          unit->owner_id == m_context.local_owner_id) {
        readout.structure = {{"building_type", type},
                             {"nation_id",
                              QString::fromStdString(
                                  Game::Systems::nation_id_to_string(unit->nation_id))},
                             {"display_name", App::Core::building_display_name(*unit)},
                             {"health", unit->health},
                             {"max_health", unit->max_health}};
      }
    }
  }

  const int owner = m_context.local_owner_id;
  readout.barracks = App::Economy::selected_barracks_state(m_context.world, owner);
  readout.home = App::Economy::selected_home_state(m_context.world, owner);
  readout.temple = App::Economy::selected_temple_state(m_context.world, owner);
  readout.builder = App::Economy::selected_builder_state(m_context.world);
  readout.marketplace =
      App::Economy::selected_marketplace_state(m_context.world, owner);
  readout.farm = App::Economy::selected_farm_state(m_context.world, owner);
  if (readout.selected_types.contains(QStringLiteral("mercenary_camp")) ||
      readout.selected_types.contains(QStringLiteral("elephant_stables"))) {
    readout.hiring = App::Economy::selected_hiring_state(m_context.world, owner);
  }

  m_readout.publish(std::move(readout));
}

auto ProductionViewModel::has_selected_type(const QString& type) const -> bool {
  const auto readout = m_readout.read();
  return readout && readout->selected_types.contains(type);
}

void ProductionViewModel::recruit_near_selected(const QString& unit_type) {
  Engine::Core::note_coverage(Engine::Core::CoverageEvent::ProductionOrder);
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.commands != nullptr) {

    const auto modifiers = QGuiApplication::keyboardModifiers();
    const auto click =
        (modifiers & Qt::ControlModifier) != 0 ? App::Controllers::RecruitClick::Repeat
        : (modifiers & Qt::ShiftModifier) != 0 ? App::Controllers::RecruitClick::Batch
                                               : App::Controllers::RecruitClick::Single;
    m_context.commands->recruit_near_selected(
        unit_type, m_context.local_owner_id, click);
  }
}

void ProductionViewModel::cancel_temple_training(const QString& unit_type) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.commands != nullptr) {
    m_context.commands->recruit_near_selected(
        unit_type, m_context.local_owner_id, App::Controllers::RecruitClick::Cancel);
  }
}

auto ProductionViewModel::selected_state() const -> QVariantMap {
  const auto readout = m_readout.read();
  return readout ? readout->barracks : QVariantMap{};
}

auto ProductionViewModel::selected_home_state() const -> QVariantMap {
  const auto readout = m_readout.read();
  return readout ? readout->home : QVariantMap{};
}

auto ProductionViewModel::selected_temple_state() const -> QVariantMap {
  const auto readout = m_readout.read();
  return readout ? readout->temple : QVariantMap{};
}

auto ProductionViewModel::selected_builder_state() const -> QVariantMap {
  const auto readout = m_readout.read();
  return readout ? readout->builder : QVariantMap{};
}

auto ProductionViewModel::selected_marketplace_state() const -> QVariantMap {
  const auto readout = m_readout.read();
  return readout ? readout->marketplace : QVariantMap{};
}

auto ProductionViewModel::selected_farm_state() const -> QVariantMap {
  const auto readout = m_readout.read();
  return readout ? readout->farm : QVariantMap{};
}

auto ProductionViewModel::selected_structure_state() const -> QVariantMap {
  const auto readout = m_readout.read();
  return readout ? readout->structure : QVariantMap{};
}

auto ProductionViewModel::selected_hiring_state() const -> QVariantMap {
  const auto readout = m_readout.read();
  return readout ? readout->hiring : QVariantMap{};
}

auto ProductionViewModel::unit_info(const QString& unit_type,
                                    const QString& nation_id) const -> QVariantMap {
  const auto frame_lock = m_host.lock_frame();
  const auto rules = m_context.session->rules();
  if (rules.economy_only()) {
    const auto type = Game::Units::spawn_typeFromString(unit_type.toStdString());
    if (type && !rules.allows(*type)) {
      return {{"recruitable", false}};
    }
  }
  return App::Economy::unit_production_info(
      m_context.session->nations(), unit_type, nation_id);
}

auto ProductionViewModel::marketplace_buy(const QString& resource_key) -> bool {
  return trade(resource_key, Game::Command::TradeDirection::Buy);
}

auto ProductionViewModel::marketplace_sell(const QString& resource_key) -> bool {
  return trade(resource_key, Game::Command::TradeDirection::Sell);
}

auto ProductionViewModel::trade(const QString& resource_key,
                                Game::Command::TradeDirection direction) -> bool {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.world == nullptr || m_context.session == nullptr) {
    return false;
  }

  if (!selected_marketplace_state().value("has_marketplace").toBool()) {
    emit refused(tr("Select your marketplace to trade."));
    return false;
  }

  const auto resource_type = trade_resource_from_key(resource_key);
  if (!resource_type.has_value()) {
    emit refused(tr("The marketplace does not trade that."));
    return false;
  }

  const bool buying = direction == Game::Command::TradeDirection::Buy;
  auto& marketplace = m_context.session->marketplace();
  const bool allowed =
      buying ? marketplace.can_buy(
                   *m_context.world, m_context.local_owner_id, *resource_type)
             : marketplace.can_sell(
                   *m_context.world, m_context.local_owner_id, *resource_type);
  if (!allowed) {
    emit refused(
        buying
            ? tr("Not enough gold to buy %1.").arg(trade_resource_label(resource_key))
            : tr("Not enough %1 to sell.").arg(trade_resource_label(resource_key)));
    return false;
  }

  Game::Command::submit(
      *m_context.world,
      Game::Command::Source::LocalPlayer,
      m_context.local_owner_id,
      Game::Command::Trade{.resource = *resource_type, .direction = direction});

  emit player_state_stale();
  return true;
}

auto ProductionViewModel::marketplace_allies() const -> QVariantList {
  const auto frame_lock = m_host.lock_frame();
  QVariantList allies;
  if (m_context.session == nullptr) {
    return allies;
  }
  const auto& owners = m_context.session->owners();
  for (const auto& owner : owners.get_all_owners()) {
    if (owner.owner_id == m_context.local_owner_id || owner.owner_id <= 0 ||
        !owners.are_allies(m_context.local_owner_id, owner.owner_id)) {
      continue;
    }
    QVariantMap entry;
    entry["owner_id"] = owner.owner_id;
    entry["name"] = QString::fromStdString(owner.name);
    entry["is_ai"] = owner.type == Game::Systems::OwnerType::AI;
    entry["color"] = QColor::fromRgbF(owner.color[0], owner.color[1], owner.color[2]);
    allies.append(entry);
  }
  return allies;
}

auto ProductionViewModel::send_to_ally(int ally_owner,
                                       const QString& resource_key,
                                       int amount) -> bool {
  return ally_tribute(ally_owner, resource_key, amount, false);
}

auto ProductionViewModel::request_from_ally(int ally_owner,
                                            const QString& resource_key,
                                            int amount) -> bool {
  return ally_tribute(ally_owner, resource_key, amount, true);
}

auto ProductionViewModel::ally_tribute(int ally_owner,
                                       const QString& resource_key,
                                       int amount,
                                       bool request) -> bool {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.world == nullptr || m_context.session == nullptr) {
    return false;
  }
  Game::Systems::ResourceType resource{};
  if (!Game::Systems::resource_type_from_key(resource_key, resource)) {
    emit refused(tr("Allies can only exchange gold, food, wood, stone or iron."));
    return false;
  }
  if (!m_context.session->owners().are_allies(m_context.local_owner_id, ally_owner) ||
      ally_owner == m_context.local_owner_id) {
    emit refused(tr("Choose an ally to trade with."));
    return false;
  }
  if (!Game::Systems::MarketplaceSystem::owner_has_marketplace(
          *m_context.world, m_context.local_owner_id)) {
    emit refused(tr("You need a marketplace to deal with your allies."));
    return false;
  }
  const int clamped = std::clamp(amount, 1, Game::Systems::k_max_ally_tribute);
  if (!request &&
      m_context.session->economy().get(m_context.local_owner_id, resource) < clamped) {
    emit refused(tr("Not enough %1 to send.").arg(trade_resource_label(resource_key)));
    return false;
  }
  Game::Command::submit(*m_context.world,
                        Game::Command::Source::LocalPlayer,
                        m_context.local_owner_id,
                        Game::Command::AllyTribute{.ally_owner = ally_owner,
                                                   .resource = resource,
                                                   .amount = clamped,
                                                   .request = request});
  emit player_state_stale();
  return true;
}

namespace {

constexpr qint64 k_ally_call_cooldown_ms = 12000;

} // namespace

auto ProductionViewModel::selected_building_id() const -> qulonglong {
  const auto readout = m_readout.read();
  return readout ? static_cast<qulonglong>(readout->selected_building_id) : 0;
}

auto ProductionViewModel::ally_call_state(qulonglong entity) const -> QVariantMap {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  QVariantMap state;
  state["available"] = false;
  state["kind"] = QString();
  if (m_context.world == nullptr || m_context.session == nullptr || entity == 0) {
    return state;
  }
  const auto& owners = m_context.session->owners();
  const int local = m_context.local_owner_id;
  const auto* unit = m_context.world->try_get<Engine::Core::UnitComponent>(entity);
  if (unit == nullptr || !Game::Units::is_building_spawn(unit->spawn_type)) {
    return state;
  }
  const bool hostile = owners.are_enemies(local, unit->owner_id);
  const bool friendly =
      unit->owner_id == local || owners.are_allies(local, unit->owner_id);
  if (!hostile && !friendly) {
    return state;
  }
  const auto kind = hostile ? Game::Systems::AllyCallKind::Attack
                            : Game::Systems::AllyCallKind::Defend;
  state["kind"] = QLatin1String(Game::Systems::ally_call_kind_key(kind));
  const int allies =
      static_cast<int>(Game::Systems::ai_allies_of(owners, local).size());
  state["allies"] = allies;
  const qint64 since =
      m_last_ally_call.isValid() ? m_last_ally_call.elapsed() : k_ally_call_cooldown_ms;
  const int wait_seconds = static_cast<int>(
      std::max<qint64>(0, (k_ally_call_cooldown_ms - since + 999) / 1000));
  state["cooldown"] = wait_seconds;
  const auto problem =
      Game::Systems::check_ally_call(*m_context.world,
                                     owners,
                                     local,
                                     static_cast<Engine::Core::EntityID>(entity),
                                     kind);
  state["available"] =
      problem == Game::Systems::AllyCallProblem::None && wait_seconds == 0;
  if (problem == Game::Systems::AllyCallProblem::NoAiAllies) {
    state["reason"] = tr("No allied commander fights beside you in this battle.");
  } else if (problem != Game::Systems::AllyCallProblem::None) {
    state["reason"] = tr("Your allies cannot be called to this building.");
  } else if (wait_seconds > 0) {
    state["reason"] = tr("Your allies are still answering your last call.");
  } else if (kind == Game::Systems::AllyCallKind::Attack) {
    state["reason"] = tr("Ask your allied commanders to march on this building. Each "
                         "decides for himself: a warlike commander with men to spare "
                         "agrees, one whose own camp is threatened refuses.");
  } else {
    state["reason"] =
        tr("Ask your allied commanders to send men to hold this building. "
           "A cautious commander with men to spare agrees, one whose own "
           "camp is threatened refuses.");
  }
  return state;
}

auto ProductionViewModel::call_allies(qulonglong entity) -> bool {
  const auto state = ally_call_state(entity);
  if (!state.value("available").toBool()) {
    emit refused(state.value("reason").toString());
    return false;
  }
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  const auto kind = state.value("kind").toString() == QStringLiteral("attack")
                        ? Game::Systems::AllyCallKind::Attack
                        : Game::Systems::AllyCallKind::Defend;
  Game::Command::submit(
      *m_context.world,
      Game::Command::Source::LocalPlayer,
      m_context.local_owner_id,
      Game::Command::AllyCall{.target = static_cast<Engine::Core::EntityID>(entity),
                              .kind = kind});
  m_last_ally_call.start();
  return true;
}

auto ProductionViewModel::answer_ally_appeal(quint32 appeal_id, bool accept) -> bool {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.world == nullptr || m_context.session == nullptr) {
    return false;
  }
  const auto* appeal = m_context.session->alliance().open_appeal(appeal_id);
  if (appeal == nullptr || appeal->to_owner != m_context.local_owner_id) {
    return true;
  }
  if (accept && appeal->kind == Game::Systems::AllyAppealKind::Resources &&
      !Game::Systems::MarketplaceSystem::owner_has_marketplace(
          *m_context.world, m_context.local_owner_id)) {
    emit refused(tr("You need a marketplace to deal with your allies."));
    return false;
  }
  if (accept && appeal->kind == Game::Systems::AllyAppealKind::Resources &&
      m_context.session->economy().get(m_context.local_owner_id, appeal->resource) <
          appeal->amount) {
    emit refused(tr("Not enough %1 to give.")
                     .arg(trade_resource_label(QString::fromLatin1(
                         Game::Systems::resource_type_key(appeal->resource)))));
    return false;
  }
  Game::Command::submit(
      *m_context.world,
      Game::Command::Source::LocalPlayer,
      m_context.local_owner_id,
      Game::Command::AllyAppealAnswer{.appeal_id = appeal_id, .accept = accept});
  emit player_state_stale();
  return true;
}

void ProductionViewModel::set_rally_at_screen(qreal sx, qreal sy) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.production != nullptr && m_context.viewport != nullptr) {
    m_context.production->set_rally_at_screen(
        sx, sy, m_context.local_owner_id, *m_context.viewport);
  }
}

auto ProductionViewModel::selected_research_state() const -> QVariantMap {
  const auto readout = m_readout.read();
  return readout ? readout->research : QVariantMap{};
}

void ProductionViewModel::start_research(const QString& key) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.world == nullptr || m_context.selection == nullptr ||
      (key != QLatin1String("housing") && key != QLatin1String("masonry"))) {
    return;
  }
  auto& world = *m_context.world;
  const auto* economy = world.get_system<Game::Systems::NationEconomySystem>();
  if (economy == nullptr) {
    return;
  }
  const auto topic = key == QLatin1String("housing")
                         ? Game::Systems::ResearchTopic::Housing
                         : Game::Systems::ResearchTopic::Masonry;
  std::vector<Engine::Core::EntityID> selected;
  m_context.selection->get_selected_unit_ids(selected);
  for (const auto id : selected) {
    if (economy->research().can_start(world, m_context.local_owner_id, id, topic)) {
      Game::Command::submit(world,
                            Game::Command::Source::LocalPlayer,
                            m_context.local_owner_id,
                            Game::Command::Research{.philosopher = id, .topic = topic});
      emit player_state_stale();
      return;
    }
  }
  emit refused(tr("Select an idle philosopher and an unfinished project."));
}

void ProductionViewModel::send_reserve(qulonglong source, qulonglong destination) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (!m_context.world || !m_context.selection || !source || !destination) {
    return;
  }
  std::vector<Engine::Core::EntityID> selected;
  m_context.selection->get_selected_unit_ids(selected);
  if (std::find(selected.begin(), selected.end(), source) == selected.end()) {
    return;
  }
  Game::Command::submit(*m_context.world, Game::Command::Source::LocalPlayer,
                        m_context.local_owner_id,
                        Game::Command::DeliverCivilians{.units = {source},
                                                        .barracks = destination});
  emit player_state_stale();
}

void ProductionViewModel::set_home_reporting(bool active) {
  m_host.ensure_initialized();
  const auto frame_lock = m_host.lock_frame();
  if (m_context.world == nullptr || m_context.selection == nullptr) {
    return;
  }
  std::vector<Engine::Core::EntityID> selected;
  m_context.selection->get_selected_unit_ids(selected);
  std::vector<Engine::Core::EntityID> homes;
  for (const auto id : selected) {
    const auto* unit = m_context.world->try_get<Engine::Core::UnitComponent>(id);
    if (unit != nullptr && unit->owner_id == m_context.local_owner_id &&
        unit->spawn_type == Game::Units::SpawnType::Home) {
      homes.push_back(id);
    }
  }
  if (homes.empty()) {
    return;
  }
  Game::Command::submit(
      *m_context.world,
      Game::Command::Source::LocalPlayer,
      m_context.local_owner_id,
      Game::Command::SetHomeReporting{.units = std::move(homes), .active = active});
  emit player_state_stale();
}

} // namespace App::ViewModels
