#include "skirmish_roster.h"

#include <QCoreApplication>
#include <QDebug>
#include <QList>
#include <QSet>
#include <QVariantMap>

#include <algorithm>
#include <map>
#include <set>
#include <unordered_map>
#include <vector>

#include "../session/session_context.h"
#include "../systems/nation_registry.h"
#include "../systems/owner_registry.h"
#include "../units/spawn_type.h"
#include "authored_city.h"
#include "map_context.h"
#include "map_definition.h"

namespace Game::Map {

auto resolve_skirmish_roster(const QString& map_path,
                             const QVariantList& player_configs,
                             int selected_player_id,
                             Game::Session::SessionContext& session) -> SkirmishRoster {
  SkirmishRoster roster;
  auto& nation_registry = session.nations();
  if (session.rules().economy_only()) {
    if (player_configs.size() != 1 ||
        !player_configs.front().toMap().value("isHuman").toBool()) {
      roster.error = QCoreApplication::translate(
          "SkirmishLoader", "Economy only requires one human player.");
      return roster;
    }
    selected_player_id =
        player_configs.front().toMap().value("player_id", selected_player_id).toInt();
  }

  QSet<int> map_player_ids;
  std::map<int, QString> city_nations;
  QString map_error;
  const MapContext map_context = MapContextStore::acquire(map_path, &map_error);
  if (const auto* map_def = map_context.definition(); map_def != nullptr) {
    for (const auto& spawn : map_def->spawns) {
      if (spawn.player_id > 0) {
        map_player_ids.insert(spawn.player_id);
      }
    }
    AuthoredCityTally cities;
    for (const auto& structure : map_def->structures) {
      if (structure.player_id > 0) {
        map_player_ids.insert(structure.player_id);
      }
      cities.add(structure.player_id,
                 Game::Units::spawn_typeToQString(structure.type),
                 structure.nation);
    }
    city_nations = cities.city_nations();
  } else {
    qWarning() << "Could not load map for reading player IDs:" << map_path << map_error;
  }

  int player_owner_id = selected_player_id;

  if (!map_player_ids.contains(player_owner_id)) {
    if (!map_player_ids.isEmpty()) {
      QList<int> sorted_ids = map_player_ids.values();
      std::sort(sorted_ids.begin(), sorted_ids.end());
      player_owner_id = sorted_ids.first();
      qWarning() << "Selected player ID" << selected_player_id
                 << "not found in map spawns. Using" << player_owner_id << "instead.";
    } else {
      qWarning() << "No valid player spawns found in map. Using default "
                    "player ID"
                 << player_owner_id;
    }
  }
  roster.local_owner = player_owner_id;

  session.owners().set_local_player_id(player_owner_id);

  std::unordered_map<int, int> team_overrides;
  std::unordered_map<int, Game::Systems::NationID> nation_overrides;
  std::unordered_map<int, QString> base_assignments;
  std::set<int> processed_player_ids;
  std::vector<int> human_owners;

  for (const QVariant& config_var : player_configs) {
    const QVariantMap config = config_var.toMap();
    int player_id = config.value("player_id", -1).toInt();
    const int team_id = config.value("team_id", 0).toInt();

    const bool is_human = config.value("isHuman", false).toBool();
    const QString nation_id_str = config.value("nationId").toString();
    const QString base_key = config.value("baseKey").toString();

    if (is_human) {
      if (!map_player_ids.contains(player_id) && human_owners.empty()) {
        player_id = player_owner_id;
      }
    }

    if (processed_player_ids.contains(player_id)) {
      continue;
    }

    if (player_id >= 0) {
      processed_player_ids.insert(player_id);
      if (is_human) {
        human_owners.push_back(player_id);
      }
      team_overrides[player_id] = team_id;

      Game::Systems::NationID chosen_nation;
      if (!nation_id_str.isEmpty()) {
        auto parsed = Game::Systems::nation_id_from_string(nation_id_str.toStdString());
        chosen_nation = parsed.value_or(nation_registry.default_nation_id());
      } else {
        chosen_nation = nation_registry.default_nation_id();
      }
      if (const auto city = city_nations.find(player_id); city != city_nations.end()) {
        // A side that holds an authored city keeps the city's nation.
        chosen_nation = Game::Systems::authored_nation_or(city->second, chosen_nation);
      }
      nation_overrides[player_id] = chosen_nation;
      if (!base_key.isEmpty()) {
        base_assignments[player_id] = base_key;
      }

      QVariantMap updated_config = config;
      updated_config["player_id"] = player_id;
      roster.configs.append(updated_config);
    }
  }
  roster.spectator = human_owners.empty() && !roster.configs.isEmpty();

  std::set<int> unique_teams;
  for (const auto& [player_id, team_id] : team_overrides) {
    unique_teams.insert(team_id);
  }
  if (team_overrides.size() >= 2 && unique_teams.size() < 2) {
    roster.error =
        QCoreApplication::translate("SkirmishLoader",
                                    "Invalid team configuration: At least two teams "
                                    "must be selected to start a match.");
    return roster;
  }

  if (roster.configs.isEmpty()) {
    human_owners.push_back(player_owner_id);
  }
  roster.transform = {.player_team_overrides = team_overrides,
                      .base_assignments = base_assignments,
                      .human_owners = std::move(human_owners)};

  const auto nation_for = [&](int player_id) {
    const auto chosen = nation_overrides.find(player_id);
    return chosen != nation_overrides.end() ? chosen->second
                                            : nation_registry.default_nation_id();
  };
  for (int const player_id : map_player_ids) {
    nation_registry.set_player_nation(player_id, nation_for(player_id));
  }
  if (map_player_ids.isEmpty()) {
    nation_registry.set_player_nation(player_owner_id, nation_for(player_owner_id));
  }

  return roster;
}

} // namespace Game::Map
