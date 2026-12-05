#include "lobby.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QVariantMap>

#include <algorithm>
#include <ranges>
#include <set>
#include <utility>

namespace Game::Net {

auto Lobby::seat(int owner_id) -> Seat* {
  const auto found = std::ranges::find(seats, owner_id, &Seat::owner_id);
  return found != seats.end() ? &*found : nullptr;
}

auto Lobby::seat(int owner_id) const -> const Seat* {
  const auto found = std::ranges::find(seats, owner_id, &Seat::owner_id);
  return found != seats.end() ? &*found : nullptr;
}

auto Lobby::start_blocker() const -> StartBlocker {
  if (map.isEmpty()) {
    return StartBlocker::NoMap;
  }
  int players = 0;
  std::set<int> teams;
  bool waiting = false;
  for (const auto& entry : seats) {
    if (entry.kind == SeatKind::Closed) {
      continue;
    }
    if (entry.kind == SeatKind::Human) {
      if (!entry.taken()) {
        return StartBlocker::OpenSeat;
      }
      waiting = waiting || (entry.owner_id != host_owner && !entry.ready);
    }
    ++players;
    teams.insert(entry.team_id);
  }
  if (players < 2) {
    return StartBlocker::TooFewPlayers;
  }
  if (teams.size() < 2) {
    return StartBlocker::OneTeam;
  }
  return waiting ? StartBlocker::NotReady : StartBlocker::None;
}

auto Lobby::player_configs() const -> QVariantList {
  QVariantList configs;
  for (const auto& entry : seats) {
    if (entry.kind == SeatKind::Closed) {
      continue;
    }
    const bool human = entry.kind == SeatKind::Human;
    configs.append(QVariantMap{
        {QStringLiteral("player_id"), entry.owner_id},
        {QStringLiteral("team_id"), entry.team_id},
        {QStringLiteral("nationId"), entry.nation_id},
        {QStringLiteral("isHuman"), human},
        {QStringLiteral("difficulty"), human ? QString{} : entry.difficulty}});
  }
  return configs;
}

void Lobby::clear_ready() {
  for (auto& entry : seats) {
    entry.ready = false;
  }
}

auto Lobby::to_json() const -> QJsonObject {
  QJsonArray rows;
  for (const auto& entry : seats) {
    rows.append(QJsonObject{{"owner", entry.owner_id},
                            {"kind", static_cast<int>(entry.kind)},
                            {"name", entry.player_name},
                            {"nation", entry.nation_id},
                            {"team", entry.team_id},
                            {"difficulty", entry.difficulty},
                            {"ready", entry.ready}});
  }
  return {{"map", map},
          {"map_hash", QString::fromLatin1(map_hash.toHex())},
          {"host", host_owner},
          {"gold", starting_gold},
          {"seats", rows}};
}

auto Lobby::from_json(const QJsonObject& object) -> std::optional<Lobby> {
  const auto rows = object.value(QLatin1String("seats")).toArray();
  if (rows.size() > k_max_seats) {
    return std::nullopt;
  }
  Lobby lobby;
  lobby.map = object.value(QLatin1String("map")).toString();
  lobby.map_hash = QByteArray::fromHex(
      object.value(QLatin1String("map_hash")).toString().toLatin1());
  lobby.host_owner = object.value(QLatin1String("host")).toInt();
  lobby.starting_gold = object.value(QLatin1String("gold")).toInt(-1);
  for (const auto& value : rows) {
    const auto row = value.toObject();
    const int kind = row.value(QLatin1String("kind")).toInt(-1);
    Seat entry;
    entry.owner_id = row.value(QLatin1String("owner")).toInt();
    if (kind < 0 || kind > static_cast<int>(SeatKind::Closed) || entry.owner_id <= 0 ||
        lobby.seat(entry.owner_id) != nullptr) {
      return std::nullopt;
    }
    entry.kind = static_cast<SeatKind>(kind);
    entry.player_name = clean_player_name(row.value(QLatin1String("name")).toString());
    entry.nation_id = row.value(QLatin1String("nation")).toString();
    entry.team_id = row.value(QLatin1String("team")).toInt(1);
    entry.difficulty = row.value(QLatin1String("difficulty")).toString();
    entry.ready = row.value(QLatin1String("ready")).toBool();
    lobby.seats.push_back(std::move(entry));
  }
  return lobby;
}

auto clean_player_name(const QString& name) -> QString {
  QString clean;
  for (const QChar character : name.simplified()) {
    // Names reach rich-text widgets; markup characters are dropped.
    if (character.isPrint() && character != QLatin1Char('<') &&
        character != QLatin1Char('>') && character != QLatin1Char('&')) {
      clean.append(character);
    }
  }
  return clean.left(k_max_name_length).trimmed();
}

auto hash_map_file(const QString& resolved_path) -> QByteArray {
  QFile file(resolved_path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  QCryptographicHash hash(QCryptographicHash::Sha256);
  hash.addData(&file);
  return hash.result();
}

} // namespace Game::Net
