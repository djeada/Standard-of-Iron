#include "lobby_builder.h"

#include <QFileInfo>

#include <set>

#include "../map/map_context.h"
#include "utils/resource_utils.h"

namespace Game::Net {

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
  for (const auto& structure : context.definition()->structures) {
    if (structure.player_id > 0) {
      owners.insert(structure.player_id);
    }
  }
  if (owners.size() < 2) {
    return fail(QStringLiteral("the map has fewer than two seats"));
  }
  lobby.map_hash = hash_map_file(resolved);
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
    if (index == 0) {
      lobby.host_owner = owner;
      seat.kind = SeatKind::Human;
      seat.player_name = clean_player_name(host_name);
      seat.ready = true;
    } else if (index == 1) {
      seat.kind = SeatKind::Human;
    }
    lobby.seats.push_back(std::move(seat));
    ++index;
  }
  return lobby;
}

} // namespace Game::Net
