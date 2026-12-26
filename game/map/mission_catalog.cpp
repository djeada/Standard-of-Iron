#include "mission_catalog.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>

#include "campaign_loader.h"
#include "game/map/campaign_definition.h"
#include "game/map/mission_definition.h"
#include "game/map/mod_force.h"
#include "game/mods/mod_registry.h"
#include "game/systems/resource_json.h"
#include "game/systems/resource_types.h"
#include "game/units/commander_catalog.h"
#include "game/units/troop_type.h"
#include "game/util/asset_text.h"
#include "json_file.h"
#include "json_keys.h"
#include "mission_loader.h"
#include "utils/resource_utils.h"

namespace Game::Map {

using namespace JsonKeys;

namespace {

constexpr const char* k_menu_order = "menu_order";

auto missions_dir() -> QDir {
  return QDir(
      Utils::Resources::resolve_resource_path(QStringLiteral(":/assets/missions")));
}

auto mission_files() -> QStringList {
  const QDir dir = missions_dir();
  QStringList paths;
  for (const QString& entry :
       dir.entryList(QStringList() << "*.json", QDir::Files, QDir::Name)) {
    paths.append(Utils::Resources::resolve_resource_path(dir.filePath(entry)));
  }
  paths.append(Game::Mods::registry().mission_paths());
  return paths;
}

auto load_mission(const QString& path,
                  Game::Mission::MissionDefinition& out_mission) -> bool {
  QString error;
  if (Game::Mission::MissionLoader::load_from_json_file(path, out_mission, &error)) {
    return true;
  }
  qWarning() << "Mission catalog: cannot read" << path << error;
  return false;
}

auto build_objective_list(const std::vector<Game::Mission::Condition>& conditions)
    -> QVariantList {
  QVariantList list;
  list.reserve(static_cast<int>(conditions.size()));
  for (const auto& condition : conditions) {
    QVariantMap entry;
    entry[QStringLiteral("type")] = condition.type;
    entry[QStringLiteral("description")] =
        Util::tr_asset(Util::k_missions_context, condition.description);
    list.append(entry);
  }
  return list;
}

constexpr int k_local_player_id = 1;

void add_to_force(QVariantList& force,
                  const QString& type,
                  int count,
                  bool is_structure,
                  const QString& mod_troop_id) {
  if (type.isEmpty() || count <= 0) {
    return;
  }
  for (auto& value : force) {
    QVariantMap entry = value.toMap();
    if (entry.value(QStringLiteral("type")).toString() == type &&
        entry.value(QStringLiteral("mod_troop_id")).toString() == mod_troop_id &&
        entry.value(QStringLiteral("is_structure")).toBool() == is_structure) {
      entry[QStringLiteral("count")] =
          entry.value(QStringLiteral("count")).toInt() + count;
      value = entry;
      return;
    }
  }
  QVariantMap entry;
  entry[QStringLiteral("type")] = type;
  entry[QStringLiteral("count")] = count;
  entry[QStringLiteral("is_structure")] = is_structure;
  Game::Units::TroopType troop{};
  if (!mod_troop_id.isEmpty()) {
    entry[QStringLiteral("mod_troop_id")] = mod_troop_id;
    entry[QStringLiteral("display_name")] = Util::tr_asset(
        Util::k_units_context,
        Game::Mods::registry().troop(mod_troop_id).value(NAME).toString());
  } else if (!is_structure && Game::Units::try_parse_troop_type(type, troop)) {
    if (const auto* commander = Game::Units::commander_definition(troop)) {
      entry["commander"] = Game::Util::tr_asset(Game::Util::k_commanders_context,
                                                commander->display_name);
    }
  }
  force.append(entry);
}

void add_authored_map_force(const QJsonObject& map_object, QVariantList& force) {
  for (const char* key : {SPAWNS, STRUCTURES}) {
    const bool is_structure = (QLatin1String(key) == QLatin1String(STRUCTURES));
    for (const auto value : map_object.value(QLatin1String(key)).toArray()) {
      const QJsonObject entry = value.toObject();
      if (entry.value(QLatin1String(PLAYER_ID)).toInt(k_local_player_id) !=
          k_local_player_id) {
        continue;
      }
      QString type = entry.value(QLatin1String(TYPE)).toString();
      if (is_structure && type == QStringLiteral("wall")) {
        continue;
      }
      QString variant;
      QString nation = entry.value(QLatin1String(NATION)).toString();
      if (!is_structure &&
          !ModForce::resolve_troop(type, nation, {}, variant, nullptr)) {
        continue;
      }
      add_to_force(force, type, 1, is_structure, variant);
    }
  }
}

auto build_starting_force(const QJsonObject& map_object,
                          const std::vector<Game::Mission::UnitSetup>& units)
    -> QVariantList {
  QVariantList force;
  add_authored_map_force(map_object, force);
  for (const auto& unit : units) {
    add_to_force(force, unit.type, std::max(1, unit.count), false, unit.mod_troop_id);
  }
  return force;
}

auto build_starting_resources(const QJsonObject& map_object,
                              const Game::Systems::ResourceOverlay& mission_overlay)
    -> QVariantList {

  Game::Systems::ResourceAmounts stock;
  Game::Systems::read_resource_overlay(
      map_object.value(QLatin1String(STARTING_RESOURCES)).toObject())
      .apply_to(stock);
  mission_overlay.apply_to(stock);

  QVariantList out;
  for (const Game::Systems::ResourceType type : Game::Systems::k_all_resource_types) {
    const int amount = stock.get(type);
    if (amount <= 0) {
      continue;
    }
    QVariantMap row;
    row[QStringLiteral("type")] =
        QString::fromLatin1(Game::Systems::resource_type_key(type));
    row[QStringLiteral("amount")] = amount;
    out.append(row);
  }
  return out;
}

auto build_map_summary(const QString& map_path,
                       QJsonObject& out_map_object) -> QVariantMap {
  QVariantMap summary;
  const QString resolved = Utils::Resources::resolve_resource_path(map_path);
  summary[QStringLiteral("map_path")] = resolved;

  const QJsonObject map_object = read_json_object(resolved);
  out_map_object = map_object;
  if (map_object.isEmpty()) {
    return summary;
  }

  summary[QStringLiteral("map_name")] =
      Util::tr_asset(Util::k_maps_context, map_object.value(NAME).toString());
  const QJsonObject grid = map_object.value(GRID).toObject();
  summary[QStringLiteral("map_width")] = grid.value(WIDTH).toInt();
  summary[QStringLiteral("map_height")] = grid.value(HEIGHT).toInt();

  summary[QStringLiteral("thumbnail")] = map_object.value(THUMBNAIL).toString();
  return summary;
}

auto campaign_files() -> QStringList {
  const QStringList search_paths = {QStringLiteral("assets/campaigns"),
                                    QStringLiteral("../assets/campaigns"),
                                    QStringLiteral("../../assets/campaigns"),
                                    QStringLiteral(":/assets/campaigns"),
                                    QStringLiteral("/assets/campaigns"),
                                    QStringLiteral("/../assets/campaigns")};

  QStringList files;
  QSet<QString> seen;
  for (const QString& path : search_paths) {
    const QDir dir(Utils::Resources::resolve_resource_path(path));
    if (!dir.exists()) {
      continue;
    }
    for (const QString& entry :
         dir.entryList(QStringList() << "*.json", QDir::Files, QDir::Name)) {
      const QString campaign_path = dir.filePath(entry);
      if (!seen.contains(campaign_path)) {
        seen.insert(campaign_path);
        files.append(campaign_path);
      }
    }
  }
  return files;
}

} // namespace

auto MissionCatalog::resolve_mission_file(const QString& mission_id) -> QString {
  if (mission_id.isEmpty()) {
    return {};
  }
  const QStringList patterns = {QStringLiteral("assets/missions/%1.json"),
                                QStringLiteral("../assets/missions/%1.json"),
                                QStringLiteral("../../assets/missions/%1.json"),
                                QStringLiteral(":/assets/missions/%1.json"),
                                QStringLiteral("/assets/missions/%1.json"),
                                QStringLiteral("/../assets/missions/%1.json")};

  for (const QString& pattern : patterns) {
    const QString candidate =
        Utils::Resources::resolve_resource_path(pattern.arg(mission_id));
    if (QFileInfo::exists(candidate)) {
      return candidate;
    }
  }
  // Mods declare IDs in the file. The filename need not match the ID.
  for (const QString& path : Game::Mods::registry().mission_paths()) {
    if (read_json_object(path).value(QLatin1String(ID)).toString() == mission_id) {
      return path;
    }
  }
  return {};
}

auto MissionCatalog::campaign_mission_ids() -> QSet<QString> {
  QSet<QString> ids;
  for (const QString& campaign_path : campaign_files()) {
    Game::Campaign::CampaignDefinition campaign;
    QString error;
    if (!Game::Campaign::CampaignLoader::load_from_json_file(
            campaign_path, campaign, &error)) {
      qWarning() << "Mission catalog: cannot read campaign" << campaign_path << error;
      continue;
    }
    for (const auto& mission : campaign.missions) {
      ids.insert(mission.mission_id);
    }
  }
  return ids;
}

auto MissionCatalog::standalone_missions() -> QVariantList {
  const QSet<QString> owned = campaign_mission_ids();

  QVariantList entries;
  for (const QString& path : mission_files()) {
    Game::Mission::MissionDefinition mission;
    if (!load_mission(path, mission)) {
      continue;
    }
    if (mission.tutorial || owned.contains(mission.id)) {
      continue;
    }

    QJsonObject map_object;
    QVariantMap entry = build_map_summary(mission.map_path, map_object);
    if (!Game::Mods::registry().mission_map(path).isEmpty()) {
      // Do not pass an image URL from an external battlefield to QML.
      entry.remove(QStringLiteral("thumbnail"));
    }
    entry[QStringLiteral("mission_id")] = mission.id;
    if (mission.teaching_goal) {
      entry[QStringLiteral("teaching_goal")] =
          Util::tr_asset(Util::k_missions_context, *mission.teaching_goal);
    }
    if (mission.convoy) {
      QStringList cargo;
      for (const auto& wagon : mission.convoy->wagons) {
        cargo << Util::tr_asset(Util::k_missions_context, wagon.name);
      }
      entry[QStringLiteral("cargo")] = cargo;
    }
    entry[QStringLiteral("file_path")] = path;
    entry[QStringLiteral("title")] =
        Util::tr_asset(Util::k_missions_context, mission.title);
    entry[QStringLiteral("summary")] =
        Util::tr_asset(Util::k_missions_context, mission.summary);
    entry[QStringLiteral("victory_mode")] = mission.victory_mode;
    entry[QStringLiteral("player_nation")] = mission.player_setup.nation;
    if (!mission.player_setup.mod_nation_name.isEmpty()) {
      entry[QStringLiteral("player_nation_name")] =
          Util::tr_asset(Util::k_nations_context, mission.player_setup.mod_nation_name);
    }
    entry[QStringLiteral("player_faction")] = mission.player_setup.faction;
    entry[QStringLiteral("starting_force")] =
        build_starting_force(map_object, mission.player_setup.starting_units);
    entry[QStringLiteral("starting_resources")] =
        build_starting_resources(map_object, mission.player_setup.starting_resources);
    entry[QStringLiteral("objectives")] =
        build_objective_list(mission.victory_conditions);
    entry[QStringLiteral("optional_objectives")] =
        build_objective_list(mission.optional_objectives);
    entry[QStringLiteral("defeat_conditions")] =
        build_objective_list(mission.defeat_conditions);
    entry[QStringLiteral("menu_order")] =
        read_json_object(path).value(QLatin1String(k_menu_order)).toInt(1000);
    entries.append(entry);
  }

  std::stable_sort(
      entries.begin(), entries.end(), [](const QVariant& a, const QVariant& b) {
        const QVariantMap lhs = a.toMap();
        const QVariantMap rhs = b.toMap();
        const int lhs_order = lhs.value(QStringLiteral("menu_order")).toInt();
        const int rhs_order = rhs.value(QStringLiteral("menu_order")).toInt();
        if (lhs_order != rhs_order) {
          return lhs_order < rhs_order;
        }
        return lhs.value(QStringLiteral("title"))
                   .toString()
                   .localeAwareCompare(rhs.value(QStringLiteral("title")).toString()) <
               0;
      });

  return entries;
}

} // namespace Game::Map
