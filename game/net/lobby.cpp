#include "lobby.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QVariantMap>

#include <algorithm>
#include <ranges>
#include <set>
#include <utility>

#include "../systems/nation_id.h"
#include "../units/commander_catalog.h"
#include "../units/troop_type.h"
#include "../visuals/skirmish_colors.h"

namespace Game::Net {
namespace {

constexpr int k_longest_identifier = 64;
constexpr auto k_color_count = static_cast<int>(Game::Visuals::k_skirmish_colors.size());

auto commander_fits(const QString& nation_id, const QString& troop) -> bool {
  const auto nation = Game::Systems::nation_id_from_string(nation_id.toStdString());
  if (!nation) {
    return false;
  }
  return std::ranges::any_of(
      Game::Units::commander_definitions_for_nation(*nation),
      [&troop](const Game::Units::CommanderDefinition* definition) {
        return definition != nullptr &&
               QString::fromStdString(
                   Game::Units::troop_typeToString(definition->troop_type)) == troop;
      });
}

// Moves `seat` to a value only one seat may hold, swapping with its holder.
template <typename T>
void take(Lobby& lobby,
          Seat& seat,
          T Seat::*field,
          const T& value,
          bool may_displace,
          std::set<int>& changed) {
  if (seat.*field == value) {
    return;
  }
  const auto holder = std::ranges::find_if(lobby.seats, [&](const Seat& other) {
    return other.owner_id != seat.owner_id && other.*field == value;
  });
  if (holder != lobby.seats.end()) {
    if (holder->kind != SeatKind::Closed) {
      if (!may_displace) {
        return;
      }
      changed.insert(holder->owner_id);
    }
    (*holder).*field = seat.*field;
  }
  seat.*field = value;
  changed.insert(seat.owner_id);
}

} // namespace

auto color_hex(int color) -> QString {
  return QStringLiteral("#%1").arg(
      Game::Visuals::skirmish_color(static_cast<std::size_t>(std::max(0, color))),
      6,
      16,
      QLatin1Char('0'));
}

auto SeatChoice::to_json() const -> QJsonObject {
  QJsonObject object;
  if (nation_id) {
    object["nation"] = *nation_id;
  }
  if (commander) {
    object["commander"] = *commander;
  }
  if (color) {
    object["color"] = *color;
  }
  if (base_key) {
    object["base"] = *base_key;
  }
  return object;
}

auto SeatChoice::from_json(const QJsonObject& object) -> SeatChoice {
  const auto text = [&object](const char* key) -> std::optional<QString> {
    const auto value = object.value(QLatin1String(key));
    if (!value.isString()) {
      return std::nullopt;
    }
    return value.toString().left(k_longest_identifier);
  };
  SeatChoice choice{.nation_id = text("nation"),
                    .commander = text("commander"),
                    .color = std::nullopt,
                    .base_key = text("base")};
  if (const auto value = object.value(QLatin1String("color")); value.isDouble()) {
    choice.color = value.toInt(-1);
  }
  return choice;
}

auto Lobby::apply_choice(int owner_id,
                         const SeatChoice& choice,
                         bool may_displace) -> std::vector<int> {
  std::set<int> changed;
  auto* chosen = seat(owner_id);
  if (chosen == nullptr || chosen->kind == SeatKind::Closed) {
    return {};
  }
  if (choice.nation_id && !chosen->nation_locked &&
      *choice.nation_id != chosen->nation_id &&
      Game::Systems::nation_id_from_string(choice.nation_id->toStdString())) {
    chosen->nation_id = *choice.nation_id;
    chosen->commander.clear();
    changed.insert(owner_id);
  }
  if (choice.commander && *choice.commander != chosen->commander &&
      (choice.commander->isEmpty() ||
       commander_fits(chosen->nation_id, *choice.commander))) {
    chosen->commander = *choice.commander;
    changed.insert(owner_id);
  }
  if (choice.color && *choice.color >= 0 && *choice.color < k_color_count) {
    take(*this, *chosen, &Seat::color, *choice.color, may_displace, changed);
  }
  if (choice.base_key &&
      std::ranges::find(bases, *choice.base_key) != bases.end()) {
    take(*this, *chosen, &Seat::base_key, *choice.base_key, may_displace, changed);
  }
  return {changed.begin(), changed.end()};
}

void Lobby::settle_bases() {
  for (auto& entry : seats) {
    if (entry.kind == SeatKind::Closed || !entry.base_key.isEmpty()) {
      continue;
    }
    for (const auto& key : bases) {
      const bool held = std::ranges::any_of(seats, [&key](const Seat& other) {
        return other.kind != SeatKind::Closed && other.base_key == key;
      });
      if (held) {
        continue;
      }
      for (auto& other : seats) {
        if (other.base_key == key) {
          other.base_key.clear();
        }
      }
      entry.base_key = key;
      break;
    }
  }
}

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
  bool unplaced = false;
  for (const auto& entry : seats) {
    if (entry.kind == SeatKind::Closed) {
      continue;
    }
    if (entry.kind == SeatKind::Human) {
      if (!entry.taken()) {
        return StartBlocker::OpenSeat;
      }
      waiting = waiting || !entry.ready;
    }
    ++players;
    teams.insert(entry.team_id);
    unplaced = unplaced || (!bases.empty() && entry.base_key.isEmpty());
  }
  if (players < 2) {
    return StartBlocker::TooFewPlayers;
  }
  if (teams.size() < 2) {
    return StartBlocker::OneTeam;
  }
  if (unplaced) {
    return StartBlocker::NoBase;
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
    QVariantMap config{
        {QStringLiteral("player_id"), entry.owner_id},
        {QStringLiteral("team_id"), entry.team_id},
        {QStringLiteral("nationId"), entry.nation_id},
        {QStringLiteral("colorHex"), color_hex(entry.color)},
        {QStringLiteral("baseKey"), entry.base_key},
        {QStringLiteral("isHuman"), human},
        {QStringLiteral("difficulty"), human ? QString{} : entry.difficulty}};
    if (!entry.commander.isEmpty()) {
      config.insert(QStringLiteral("commanderTroop"), entry.commander);
    }
    configs.append(config);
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
                            {"nation_locked", entry.nation_locked},
                            {"commander", entry.commander},
                            {"color", entry.color},
                            {"base", entry.base_key},
                            {"team", entry.team_id},
                            {"difficulty", entry.difficulty},
                            {"ready", entry.ready}});
  }
  QJsonArray offered;
  for (const auto& key : bases) {
    offered.append(key);
  }
  return {{"map", map},
          {"bases", offered},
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
  const auto offered = object.value(QLatin1String("bases")).toArray();
  if (offered.size() > k_max_bases) {
    return std::nullopt;
  }
  for (const auto& value : offered) {
    lobby.bases.push_back(value.toString().left(k_longest_identifier));
  }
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
    entry.nation_locked = row.value(QLatin1String("nation_locked")).toBool();
    entry.commander =
        row.value(QLatin1String("commander")).toString().left(k_longest_identifier);
    entry.color =
        std::clamp(row.value(QLatin1String("color")).toInt(), 0, k_color_count - 1);
    entry.base_key =
        row.value(QLatin1String("base")).toString().left(k_longest_identifier);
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
