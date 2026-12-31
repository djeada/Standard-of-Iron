#include "app/viewmodels/match_setup_view_model.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QJsonObject>
#include <QPointF>
#include <QProcess>
#include <QSet>
#include <QVector>

#include <algorithm>
#include <map>
#include <optional>
#include <utility>

#include "app/core/client_context.h"
#include "app/core/user_settings.h"
#include "game/core/world.h"
#include "game/game_config.h"
#include "game/map/map_catalog.h"
#include "game/map/mission_catalog.h"
#include "game/map/player_maps.h"
#include "game/map/skirmish_options.h"
#include "game/mission/campaign_manager.h"
#include "game/mission/difficulty_profile.h"
#include "game/mission/mission_commander_setup.h"
#include "game/mission/mission_definition_view.h"
#include "game/render_bridge/minimap/map_preview_generator.h"
#include "game/session/session_context.h"
#include "game/session/simulation_clock.h"
#include "game/systems/economy/nation_economy_system.h"
#include "game/systems/nation_id.h"
#include "game/systems/nation_registry.h"
#include "game/systems/persistence/save_campaign_catalog.h"
#include "game/systems/persistence/save_load_service.h"
#include "game/units/commander_catalog.h"
#include "game/units/troop_type.h"
#include "game/util/asset_text.h"
#include "utils/resource_utils.h"

namespace App::ViewModels {
namespace {

// Exchange only the camps. In team games use the first opposing seat in
// deployment order, leaving every other player and the alliances intact.
auto opposite_bases(const std::optional<App::Core::MatchLaunch>& launch)
    -> std::optional<std::pair<int, int>> {
  if (!launch || launch->kind != "skirmish" || launch->economy_only) {
    return std::nullopt;
  }
  const auto& seats = launch->player_configs;
  for (int i = 0; i < seats.size(); ++i) {
    const auto local = seats[i].toMap();
    if (!local.value("isHuman").toBool() ||
        local.value("baseKey").toString().isEmpty()) {
      continue;
    }
    const int team = local.value("team_id").toInt();
    for (int j = 0; j < seats.size(); ++j) {
      const auto other = seats[j].toMap();
      if (other.value("isHuman").toBool() ||
          other.value("baseKey").toString().isEmpty() ||
          other.value("baseKey") == local.value("baseKey") ||
          (team > 0 && team == other.value("team_id").toInt())) {
        continue;
      }
      return std::pair{i, j};
    }
  }
  return std::nullopt;
}

auto commander_entry(const Game::Units::CommanderDefinition& definition,
                     bool is_default) -> QVariantMap {
  QVariantMap entry;
  entry["id"] = QString::fromStdString(definition.id);
  entry["troop"] =
      QString::fromStdString(Game::Units::troop_typeToString(definition.troop_type));
  entry["display_name"] =
      Game::Util::tr_asset(Game::Util::k_commanders_context, definition.display_name);
  entry["battlefield_role"] = Game::Util::tr_asset(Game::Util::k_commanders_context,
                                                   definition.battlefield_role);
  entry["bonus_summary"] =
      Game::Util::tr_asset(Game::Util::k_commanders_context, definition.bonus_summary);
  entry["passive_aura"] =
      Game::Util::tr_asset(Game::Util::k_commanders_context, definition.passive_aura);
  entry["rally_ability"] =
      Game::Util::tr_asset(Game::Util::k_commanders_context, definition.rally_ability);
  entry["is_default"] = is_default;
  return entry;
}

} // namespace

MatchSetupViewModel::MatchSetupViewModel(const App::Core::ClientContext& context,
                                         App::Core::ClientHost& host,
                                         QObject* parent)
    : QObject(parent)
    , m_context(context)
    , m_host(host) {
  connect(&m_player_catalog,
          &Game::Map::MapCatalog::loading_changed,
          this,
          &MatchSetupViewModel::player_maps_changed);
}

void MatchSetupViewModel::refresh_player_maps() {
  m_player_catalog.load_player_maps_async(Game::Map::PlayerMaps::directory());
}

auto MatchSetupViewModel::save_generated_map(const QVariantMap& map) -> QVariantMap {
  if (map.isEmpty()) {
    return {{QStringLiteral("error"), tr("Invalid map settings.")}};
  }
  const auto entry = Game::Map::MapCatalog::save_generated_map(
      QJsonObject::fromVariantMap(map), Game::Map::PlayerMaps::directory());
  if (entry.isEmpty()) {
    const QString message = tr("Could not save this battlefield in My Maps.");
    return {{QStringLiteral("error"), message}};
  }
  return entry;
}

auto MatchSetupViewModel::open_map_editor() -> bool {
  const QDir bin(QCoreApplication::applicationDirPath());
#ifdef Q_OS_WIN
  const auto editor = bin.filePath(QStringLiteral("map_editor.exe"));
#else
  const auto editor = bin.filePath(QStringLiteral("map_editor"));
#endif
  return QProcess::startDetached(editor, {}, bin.absolutePath());
}

void MatchSetupViewModel::refresh_maps() {
  m_maps = Game::Map::MapCatalog::available_maps();
  emit maps_changed();
  load_campaigns();
}

auto MatchSetupViewModel::nations() const -> QVariantList {
  const auto frame_lock = m_host.lock_frame();

  if (m_context.session == nullptr) {
    return {};
  }
  QList<QVariantMap> ordered;
  const auto& all = m_context.session->nations().get_all_nations();
  ordered.reserve(static_cast<int>(all.size()));
  for (const auto& nation : all) {
    if (!nation.playable || !nation.selectable_in_skirmish) {
      continue;
    }
    QVariantMap entry;
    entry.insert(QStringLiteral("id"),
                 QString::fromStdString(Game::Systems::nation_id_to_string(nation.id)));
    entry.insert(
        QStringLiteral("name"),
        Game::Util::tr_asset(Game::Util::k_nations_context, nation.display_name));
    ordered.append(entry);
  }
  std::sort(
      ordered.begin(), ordered.end(), [](const QVariantMap& a, const QVariantMap& b) {
        return a.value(QStringLiteral("name"))
                   .toString()
                   .localeAwareCompare(b.value(QStringLiteral("name")).toString()) < 0;
      });

  QVariantList nations;
  nations.reserve(ordered.size());
  for (const auto& entry : ordered) {
    nations.append(entry);
  }
  return nations;
}

auto MatchSetupViewModel::commanders_for_nation(const QString& nation_id) const
    -> QVariantList {
  const auto frame_lock = m_host.lock_frame();

  if (m_context.session == nullptr) {
    return {};
  }
  const auto parsed = Game::Systems::nation_id_from_string(nation_id.toStdString());
  const auto nation = parsed.value_or(m_context.session->nations().default_nation_id());
  const QString default_troop =
      Game::Mission::resolve_commander_troop(nation_id, std::nullopt);

  auto definitions = Game::Units::commander_definitions_for_nation(nation);
  std::stable_sort(
      definitions.begin(),
      definitions.end(),
      [&default_troop](const Game::Units::CommanderDefinition* lhs,
                       const Game::Units::CommanderDefinition* rhs) {
        const auto is_default =
            [&default_troop](const Game::Units::CommanderDefinition* entry) {
              return entry != nullptr &&
                     QString::fromStdString(Game::Units::troop_typeToString(
                         entry->troop_type)) == default_troop;
            };
        return is_default(lhs) && !is_default(rhs);
      });

  QVariantList commanders;
  commanders.reserve(static_cast<int>(definitions.size()));
  for (const auto* definition : definitions) {
    if (definition == nullptr) {
      continue;
    }
    const QString troop =
        QString::fromStdString(Game::Units::troop_typeToString(definition->troop_type));
    commanders.append(commander_entry(
        *definition, troop.compare(default_troop, Qt::CaseInsensitive) == 0));
  }
  return commanders;
}

auto MatchSetupViewModel::map_preview(
    const QString& map_path, const QVariantList& player_configs) const -> QImage {
  Game::Map::Minimap::MapPreviewGenerator generator;
  return generator.generate_preview(map_path, player_configs);
}

auto MatchSetupViewModel::map_bases(const QString& map_path) const -> QVariantList {
  return Game::Map::Minimap::MapPreviewGenerator::base_markers(
      Utils::Resources::resolve_resource_path(map_path));
}

void MatchSetupViewModel::load_campaigns() {
  auto* saves = m_context.saves;
  auto* campaign = m_context.campaign;
  if (campaign == nullptr) {
    return;
  }

  QVariantList campaigns;
  if (saves != nullptr) {
    QString error;
    campaigns = saves->list_campaigns(&error);
    if (!error.isEmpty()) {
      qWarning() << "Failed to load campaigns from save storage, falling back to "
                    "campaign catalog:"
                 << error;
      campaigns.clear();
    }
  }
  if (campaigns.isEmpty()) {
    for (const auto& def :
         Game::Systems::SaveCampaignCatalog::load_campaign_definitions()) {
      campaigns.append(
          Game::Systems::SaveCampaignCatalog::build_campaign_entry(def, {}));
    }
  }
  campaign->set_available_campaigns(campaigns);
}

void MatchSetupViewModel::load_missions() {
  QVariantList missions = Game::Map::MissionCatalog::standalone_missions();

  if (auto* saves = m_context.saves) {
    for (QVariant& entry : missions) {
      QVariantMap mission = entry.toMap();
      QString error;
      const QVariantMap progress = saves->get_mission_progress(
          mission.value(QStringLiteral("mission_id")).toString(), &error);
      if (!error.isEmpty()) {
        qWarning() << "Failed to read mission progress:" << error;
        continue;
      }
      mission[QStringLiteral("completed")] =
          progress.value(QStringLiteral("completed")).toBool();
      mission[QStringLiteral("completed_at")] =
          progress.value(QStringLiteral("completed_at")).toString();
      mission[QStringLiteral("completed_difficulty")] =
          Game::Mission::difficulty_id_for_rank(
              progress.value(QStringLiteral("best_difficulty_rank"), -1).toInt());
      entry = mission;
    }
  }

  if (m_missions == missions) {
    return;
  }
  m_missions = missions;
  emit missions_changed();
}

auto MatchSetupViewModel::missions() const -> QVariantList {
  return m_missions;
}

auto MatchSetupViewModel::campaigns() const -> QVariantList {
  return m_context.campaign != nullptr ? m_context.campaign->available_campaigns()
                                       : QVariantList{};
}

auto MatchSetupViewModel::campaign_completed() const -> bool {
  auto* campaign = m_context.campaign;
  if (campaign == nullptr) {
    return false;
  }
  const QString campaign_id = campaign->current_campaign_id();
  if (campaign_id.isEmpty()) {
    return false;
  }
  if (campaign->campaign_completed()) {
    return true;
  }
  for (const QVariant& entry : campaign->available_campaigns()) {
    const QVariantMap row = entry.toMap();
    if (row.value(QStringLiteral("campaign_id")).toString() == campaign_id ||
        row.value(QStringLiteral("id")).toString() == campaign_id) {
      return row.value(QStringLiteral("completed")).toBool();
    }
  }
  return false;
}

auto MatchSetupViewModel::elapsed_match_seconds() const -> double {
  const auto frame_lock = m_host.try_lock_frame();
  if (!frame_lock.owns_lock()) {
    return -1.0;
  }
  return m_context.session ? m_context.session->clock().now_seconds() : 0.0;
}

auto MatchSetupViewModel::is_mission_match() const -> bool {
  return m_context.campaign != nullptr &&
         m_context.campaign->current_mission_context().has_mission();
}

void MatchSetupViewModel::mark_current_mission_completed() {
  auto* campaign = m_context.campaign;
  if (campaign == nullptr) {
    return;
  }
  if (!campaign->current_mission_context().has_mission()) {
    qWarning() << "No active mission to mark as completed";
    return;
  }
  if (m_context.saves == nullptr) {
    qWarning() << "Save/Load service not initialized";
    return;
  }
  campaign->mark_current_mission_completed();
  load_campaigns();
}

auto MatchSetupViewModel::current_mission_objectives() const -> QVariantMap {
  auto* campaign = m_context.campaign;
  if (campaign == nullptr) {
    return {};
  }
  const auto& definition = campaign->current_mission_definition();
  if (!definition.has_value()) {
    return {};
  }
  return build_mission_objectives_map(*definition);
}

auto MatchSetupViewModel::mission_definition(const QString& mission_id) const
    -> QVariantMap {
  return load_mission_definition_map(mission_id);
}

auto MatchSetupViewModel::starting_gold() const -> int {
  return Game::GameConfig::instance().get_starting_gold();
}

void MatchSetupViewModel::set_starting_gold(int gold) {

  const int treasury = std::clamp(gold, 0, 10000);
  if (treasury == Game::GameConfig::instance().get_starting_gold()) {
    return;
  }
  Game::GameConfig::instance().set_starting_gold(treasury);
  emit starting_gold_changed();
}

auto MatchSetupViewModel::difficulty_presets() const -> QVariantList {
  QVariantList presets;
  for (const auto preset : Game::Mission::difficulty_presets()) {
    const auto profile = Game::Mission::difficulty_profile_for(preset);
    QVariantMap entry;
    entry.insert(QStringLiteral("id"), profile.id());
    entry.insert(QStringLiteral("resource_multiplier"), profile.resource_multiplier);
    entry.insert(QStringLiteral("unit_multiplier"), profile.starting_unit_multiplier);
    entry.insert(QStringLiteral("wave_multiplier"), profile.wave_multiplier);
    entry.insert(QStringLiteral("is_baseline"), profile.is_baseline());
    presets.append(entry);
  }
  return presets;
}

auto MatchSetupViewModel::difficulty_preset(const QString& difficulty) const
    -> QVariantMap {
  const QString wanted = Game::Mission::normalize_difficulty_id(difficulty);
  for (const QVariant& entry : difficulty_presets()) {
    const QVariantMap preset = entry.toMap();
    if (preset.value(QStringLiteral("id")).toString() == wanted) {
      return preset;
    }
  }
  return {};
}

auto MatchSetupViewModel::normalize_difficulty(const QString& difficulty) const
    -> QString {
  return Game::Mission::normalize_difficulty_id(difficulty);
}

auto MatchSetupViewModel::preferred_difficulty() const -> QString {
  const auto saved = App::Core::UserSettings::load_match_difficulty();
  return Game::Mission::normalize_difficulty_id(saved.value_or(QString()));
}

void MatchSetupViewModel::set_preferred_difficulty(const QString& difficulty) {
  const QString normalized = Game::Mission::normalize_difficulty_id(difficulty);
  if (normalized == preferred_difficulty()) {
    return;
  }
  App::Core::UserSettings::save_match_difficulty(normalized);
  emit preferred_difficulty_changed();
}

auto MatchSetupViewModel::active_difficulty() const -> QString {
  if (m_context.campaign == nullptr) {
    return Game::Mission::default_difficulty_id();
  }
  return Game::Mission::normalize_difficulty_id(
      m_context.campaign->current_mission_context().difficulty);
}

void MatchSetupViewModel::start_skirmish(const QString& map_path,
                                         const QVariantList& player_configs,
                                         const QVariantMap& options) {
  const QString battlefield = Utils::Resources::portable_resource_path(map_path);
  const auto& config = Game::GameConfig::instance();
  QVariantList seats = player_configs;
  const auto rules = options.value("skirmishRules").toMap();
  if (!rules.isEmpty()) {
    for (auto& entry : seats) {
      auto seat = entry.toMap();
      if (seat.value("isHuman").toBool()) {
        seat["skirmishRules"] = rules;
        entry = seat;
        break;
      }
    }
  }
  const App::Core::MatchLaunch launch{
      .kind = QStringLiteral("skirmish"),
      .reference = battlefield,
      .map_path = battlefield,
      .player_configs = seats,
      .economy_only = options.value("economy_only").toBool(),
      .starting_gold =
          config.has_chosen_starting_gold() ? config.get_starting_gold() : -1,
      .record_replay = options.value("record_replay").toBool(),
      .record_replay_view = options.value("record_view").toBool()};
  set_current_launch(launch);
  emit launch_requested(launch);
}

auto MatchSetupViewModel::build_observer_player_configs(
    const QString& map_path, bool seat_human) const -> QVariantList {
  QVariantList configs;
  const auto map = Game::Map::MapCatalog::load_single_map(map_path);
  const QVariantList seats = map.value(QStringLiteral("player_ids")).toList();
  const bool prefer_homes = map.value(QStringLiteral("preferHomeBases")).toBool();
  if (seats.size() < 2) {
    return configs;
  }

  QStringList nation_ids;
  if (m_context.session != nullptr) {
    for (const auto& nation : m_context.session->nations().get_all_nations()) {
      if (nation.playable && nation.selectable_in_skirmish) {
        nation_ids.append(
            QString::fromStdString(Game::Systems::nation_id_to_string(nation.id)));
      }
    }
  }
  if (nation_ids.isEmpty()) {
    nation_ids.append(QStringLiteral("roman_republic"));
    nation_ids.append(QStringLiteral("carthaginian_empire"));
  }
  if (nation_ids.size() == 1) {
    nation_ids.append(nation_ids.first());
  }

  const QVariantList markers = map_bases(map_path);
  QSet<QString> used_bases;
  QVector<QPointF> team1_pts;
  QVector<QPointF> team2_pts;

  int index = 0;
  std::map<QString, int> seats_by_nation;
  for (const QVariant& seat : seats) {
    const int player_id = seat.toInt();
    const int side = index % 2;
    const QString nation_id = nation_ids.at(side % nation_ids.size());
    QVariantMap config;
    config["player_id"] = player_id;
    const bool human = seat_human && index == 0;
    config["playerName"] = human ? tr("Player") : tr("CPU %1").arg(player_id);
    config["colorIndex"] = index;
    config["team_id"] = side + 1;
    config["nationId"] = nation_id;
    config["commanderTroop"] = Game::Mission::commander_troop_for_seat(
        nation_id, seats_by_nation[nation_id]++);
    config["isHuman"] = human;

    if (!markers.isEmpty()) {
      QString chosen_key;
      QPointF chosen_pt(0.5, 0.5);
      const QVector<QPointF>& enemy_pts = (side == 0) ? team2_pts : team1_pts;
      if (enemy_pts.isEmpty() || prefer_homes) {
        for (const QVariant& mv : markers) {
          const QVariantMap m = mv.toMap();
          const QString key = m.value(QStringLiteral("key")).toString();
          if (!used_bases.contains(key) &&
              m.value(QStringLiteral("defaultPlayerId")).toInt() == player_id) {
            chosen_key = key;
            chosen_pt = QPointF(m.value(QStringLiteral("previewX"), 0.5).toReal(),
                                m.value(QStringLiteral("previewY"), 0.5).toReal());
            break;
          }
        }
      } else {
        qreal best_d2 = -1.0;
        for (const QVariant& mv : markers) {
          const QVariantMap m = mv.toMap();
          const QString key = m.value(QStringLiteral("key")).toString();
          if (used_bases.contains(key)) {
            continue;
          }
          const QPointF pt(m.value(QStringLiteral("previewX"), 0.5).toReal(),
                           m.value(QStringLiteral("previewY"), 0.5).toReal());
          qreal min_enemy_d2 = 1e9;
          for (const QPointF& ep : enemy_pts) {
            const qreal dx = pt.x() - ep.x();
            const qreal dy = pt.y() - ep.y();
            min_enemy_d2 = std::min(min_enemy_d2, dx * dx + dy * dy);
          }
          if (min_enemy_d2 > best_d2) {
            best_d2 = min_enemy_d2;
            chosen_key = key;
            chosen_pt = pt;
          }
        }
      }
      if (chosen_key.isEmpty()) {
        for (const QVariant& mv : markers) {
          const QVariantMap m = mv.toMap();
          const QString key = m.value(QStringLiteral("key")).toString();
          if (!used_bases.contains(key)) {
            chosen_key = key;
            chosen_pt = QPointF(m.value(QStringLiteral("previewX"), 0.5).toReal(),
                                m.value(QStringLiteral("previewY"), 0.5).toReal());
            break;
          }
        }
      }
      if (!chosen_key.isEmpty()) {
        used_bases.insert(chosen_key);
        config["baseKey"] = chosen_key;
        if (side == 0) {
          team1_pts.push_back(chosen_pt);
        } else {
          team2_pts.push_back(chosen_pt);
        }
      }
    }

    configs.append(config);
    ++index;
  }

  return configs;
}

auto MatchSetupViewModel::start_observed_skirmish(const QString& map_path,
                                                  bool record_replay,
                                                  bool record_view) -> bool {
  const QVariantList configs = build_observer_player_configs(map_path);
  if (configs.size() < 2) {
    emit failed(tr("This battlefield has fewer than two slots to observe"));
    return false;
  }
  start_skirmish(map_path,
                 configs,
                 {{"record_replay", record_replay}, {"record_view", record_view}});
  return true;
}

auto MatchSetupViewModel::start_quick_skirmish(const QString& map_path) -> bool {
  const QVariantList configs = build_observer_player_configs(map_path, true);
  if (configs.size() < 2) {
    emit failed(tr("This battlefield has fewer than two slots to play"));
    return false;
  }
  start_skirmish(map_path, configs);
  return true;
}

void MatchSetupViewModel::start_campaign_mission(const QString& mission_path,
                                                 const QString& difficulty,
                                                 bool remember_preference,
                                                 bool record_replay,
                                                 bool record_view) {
  auto* campaign = m_context.campaign;
  if (campaign == nullptr) {
    emit failed(tr("Campaign manager not initialized"));
    return;
  }

  const QString chosen =
      difficulty.isEmpty() ? preferred_difficulty() : normalize_difficulty(difficulty);
  int selected_player_id = 1;
  campaign->start_campaign_mission(mission_path, selected_player_id, chosen);
  if (!campaign->current_mission_definition().has_value()) {
    emit failed(tr("Failed to load mission"));
    return;
  }
  if (remember_preference) {
    set_preferred_difficulty(chosen);
  }
  launch_current_mission(
      QStringLiteral("campaign-mission"), mission_path, record_replay, record_view);
}

void MatchSetupViewModel::start_mission_file(const QString& file_path,
                                             const QString& difficulty,
                                             bool remember_preference,
                                             bool record_replay,
                                             bool record_view) {
  auto* campaign = m_context.campaign;
  if (campaign == nullptr) {
    emit failed(tr("Campaign manager not initialized"));
    return;
  }

  const QString chosen =
      difficulty.isEmpty() ? preferred_difficulty() : normalize_difficulty(difficulty);
  int selected_player_id = m_context.local_owner_id;
  QString error;
  if (!campaign->start_mission_file(Utils::Resources::resolve_resource_path(file_path),
                                    selected_player_id,
                                    &error,
                                    chosen)) {
    emit failed(tr("Failed to load mission preview: %1").arg(error));
    return;
  }
  if (remember_preference) {
    set_preferred_difficulty(chosen);
  }
  launch_current_mission(QStringLiteral("mission-file"),
                         Utils::Resources::portable_resource_path(file_path),
                         record_replay,
                         record_view);
}

void MatchSetupViewModel::start_tutorial() {

  start_mission_file(QStringLiteral(":/assets/missions/tutorial.json"),
                     Game::Mission::default_difficulty_id(),
                     false);
}

void MatchSetupViewModel::launch_current_mission(const QString& kind,
                                                 const QString& reference,
                                                 bool record_replay,
                                                 bool record_view) {
  const auto& mission = *m_context.campaign->current_mission_definition();
  const App::Core::MatchLaunch launch{.kind = kind,
                                      .reference = reference,
                                      .map_path = mission.map_path,
                                      .player_configs =
                                          build_campaign_player_configs(mission),
                                      .difficulty = active_difficulty(),
                                      .record_replay = record_replay,
                                      .record_replay_view = record_view};
  set_current_launch(launch);
  emit launch_requested(launch);
  emit current_mission_changed();
}

void MatchSetupViewModel::set_current_launch(
    std::optional<App::Core::MatchLaunch> launch) {
  const bool could_restart = can_restart();
  {
    // A save reads the launch while it holds the frame.
    const auto frame_lock = m_host.lock_frame();
    m_current_launch = std::move(launch);
    if (m_current_launch.has_value()) {
      // Recording is opt-in for each run, including a restart.
      m_current_launch->record_replay = false;
      m_current_launch->record_replay_view = false;
    }
  }
  emit skirmish_rules_changed();
  if (can_restart() != could_restart) {
    emit can_restart_changed();
  }
}

auto MatchSetupViewModel::skirmish_mode() const -> QString {
  return m_current_launch && m_current_launch->kind == "skirmish" &&
                 !m_current_launch->economy_only
             ? Game::Map::SkirmishOptions::read(m_current_launch->player_configs).mode
             : QStringLiteral("elimination");
}

auto MatchSetupViewModel::checkpoint_income() const -> bool {
  return m_current_launch && m_current_launch->kind == "skirmish" &&
         !m_current_launch->economy_only &&
         Game::Map::SkirmishOptions::read(m_current_launch->player_configs)
             .checkpoint_income;
}

auto MatchSetupViewModel::checkpoint_status() const -> QVariantMap {
  using Game::Systems::NationEconomySystem;
  const auto frame_lock = m_host.try_lock_frame();
  if (!frame_lock.owns_lock()) {
    return {{QStringLiteral("busy"), true}};
  }
  NationEconomySystem::CheckpointStatus status;
  if (m_context.world != nullptr) {
    if (const auto* economy = m_context.world->get_system<NationEconomySystem>()) {
      status = economy->checkpoint_status(*m_context.world, m_context.local_owner_id);
    }
  }
  return {{"held", status.held},
          {"total", status.total},
          {"enemyControlsAll", status.enemy_controls_all},
          {"secondsHeld", status.seconds_held}};
}

auto MatchSetupViewModel::can_swap_bases() const -> bool {
  return opposite_bases(m_current_launch).has_value();
}

auto MatchSetupViewModel::prepare_swapped_rematch() -> bool {
  const auto pair = opposite_bases(m_current_launch);
  if (!pair) {
    return false;
  }
  auto next = *m_current_launch;
  auto local = next.player_configs.at(pair->first).toMap();
  auto rival = next.player_configs.at(pair->second).toMap();
  std::swap(local["baseKey"], rival["baseKey"]);
  next.player_configs[pair->first] = local;
  next.player_configs[pair->second] = rival;
  set_current_launch(std::move(next));
  return true;
}

auto MatchSetupViewModel::restart_current_match() -> bool {
  if (!m_current_launch.has_value()) {
    emit failed(tr("There is no battle to fight again"));
    return false;
  }
  const auto launch = *m_current_launch;
  // The battle keeps its difficulty. That is no new choice for the next one.
  if (launch.kind == QStringLiteral("skirmish")) {
    emit launch_requested(launch);
  } else if (launch.kind == QStringLiteral("campaign-mission")) {
    start_campaign_mission(launch.reference, launch.difficulty, false);
  } else {
    start_mission_file(launch.reference, launch.difficulty, false);
  }
  return true;
}

} // namespace App::ViewModels
