#include "lobby_builder.h"

#include <QFileInfo>

#include <algorithm>
#include <array>
#include <map>
#include <set>

#include "../map/authored_city.h"
#include "../map/base_options.h"
#include "../map/map_context.h"
#include "../systems/nation_id.h"
#include "../units/spawn_type.h"
#include "utils/resource_utils.h"

namespace Game::Net {
namespace {

// The colours a nation's sides wear first, as the skirmish screen hands them out.
auto opening_color(const QString& nation_id, const std::set<int>& used) -> int {
  const auto preferred = nation_id == QStringLiteral("carthage") ? std::array{1, 7}
                                                                 : std::array{0, 5};
  for (const int color : preferred) {
    if (!used.contains(color)) {
      return color;
    }
  }
  int color = 0;
  while (used.contains(color)) {
    ++color;
  }
  return color;
}

} // namespace

auto portable_map_path(const QString& path) -> QString {
  const QString name = QFileInfo(path).fileName();
  if (!name.endsWith(QStringLiteral(".json")) || path.contains(QStringLiteral(".."))) {
    return {};
  }
  const QString portable = QStringLiteral(":/assets/maps/") + name;
  if (path == portable) {
    return portable;
  }
  // The source tree and the build each hold a copy, so contents decide.
  const QString given = Utils::Resources::resolve_resource_path(path);
  const QString shipped = Utils::Resources::resolve_resource_path(portable);
  return QFileInfo::exists(given) && QFileInfo::exists(shipped) &&
                 hash_map_file(given) == hash_map_file(shipped)
             ? portable
             : QString{};
}

auto lobby_for_map(const QString& map_path,
                   const QString& host_name,
                   QString* error) -> std::optional<Lobby> {
  const auto fail = [error](const QString& why) -> std::optional<Lobby> {
    if (error != nullptr) {
      *error = why;
    }
    return std::nullopt;
  };
  Lobby lobby;
  lobby.map = portable_map_path(map_path);
  if (lobby.map.isEmpty()) {
    return fail(QStringLiteral("only the game's own maps can be shared"));
  }
  const QString resolved = Utils::Resources::resolve_resource_path(lobby.map);
  QString why;
  const auto context = Game::Map::MapContextStore::acquire(resolved, &why);
  if (!context.valid()) {
    return fail(why);
  }
  std::set<int> owners;
  for (const auto& spawn : context.definition()->spawns) {
    if (spawn.player_id > 0) {
      owners.insert(spawn.player_id);
    }
  }
  Game::Map::AuthoredCityTally cities;
  for (const auto& structure : context.definition()->structures) {
    if (structure.player_id > 0) {
      owners.insert(structure.player_id);
    }
    cities.add(structure.player_id,
               Game::Units::spawn_typeToQString(structure.type),
               structure.nation);
  }
  if (owners.size() < 2) {
    return fail(QStringLiteral("the map has fewer than two seats"));
  }
  lobby.map_hash = hash_map_file(resolved);
  for (const auto& option :
       Game::Map::collect_base_options(*context.definition())) {
    if (lobby.bases.size() < static_cast<std::size_t>(k_max_bases)) {
      lobby.bases.push_back(option.key);
    }
  }
  const auto home_bases =
      Game::Map::default_base_assignments(*context.definition());
  const auto city_nations = cities.city_nations();
  std::set<int> colors;
  int index = 0;
  for (const int owner : owners) {
    if (index >= k_max_seats) {
      break;
    }
    Seat seat;
    seat.owner_id = owner;
    seat.team_id = index + 1;
    seat.nation_id =
        index % 2 == 0 ? QStringLiteral("roman_republic") : QStringLiteral("carthage");
    if (const auto city = city_nations.find(owner); city != city_nations.end()) {
      if (const auto nation = Game::Systems::nation_id_from_string(
              city->second.toStdString())) {
        seat.nation_id = QString::fromStdString(
            Game::Systems::nation_id_to_string(*nation));
        seat.nation_locked = true;
      }
    }
    seat.color = opening_color(seat.nation_id, colors);
    colors.insert(seat.color);
    if (const auto home = home_bases.find(owner); home != home_bases.end()) {
      seat.base_key = home->second;
    }
    if (index == 0) {
      lobby.host_owner = owner;
      seat.kind = SeatKind::Human;
      seat.player_name = clean_player_name(host_name);
    } else if (index == 1) {
      seat.kind = SeatKind::Human;
    }
    lobby.seats.push_back(std::move(seat));
    ++index;
  }
  lobby.settle_bases();
  return lobby;
}

} // namespace Game::Net
