#include "match.h"

#include <QJsonArray>

#include <type_traits>
#include <variant>

#include "../command/replay.h"

namespace Game::Net {

auto Identity::current() -> Identity {
  return {.build_id = Game::Command::simulation_build_id(),
          .content_digest = Game::Command::simulation_content_digest()};
}

auto MatchStatus::to_json() const -> QJsonObject {
  QJsonArray rows;
  for (const auto& player : players) {
    rows.append(QJsonObject{{"owner", player.owner_id},
                            {"name", player.name},
                            {"connected", player.connected},
                            {"loaded", player.loaded},
                            {"wants_pause", player.wants_pause}});
  }
  return {{"players", rows}, {"paused", paused}, {"waiting", waiting_for_players}};
}

auto MatchStatus::from_json(const QJsonObject& object) -> MatchStatus {
  MatchStatus status;
  status.paused = object.value(QLatin1String("paused")).toBool();
  status.waiting_for_players = object.value(QLatin1String("waiting")).toBool();
  const auto rows = object.value(QLatin1String("players")).toArray();
  for (const auto& value : rows) {
    if (status.players.size() >= static_cast<std::size_t>(k_max_seats)) {
      break;
    }
    const auto row = value.toObject();
    status.players.push_back(
        {.owner_id = row.value(QLatin1String("owner")).toInt(),
         .name = clean_player_name(row.value(QLatin1String("name")).toString()),
         .connected = row.value(QLatin1String("connected")).toBool(),
         .loaded = row.value(QLatin1String("loaded")).toBool(),
         .wants_pause = row.value(QLatin1String("wants_pause")).toBool()});
  }
  return status;
}

auto is_player_order(const Game::Command::Payload& order) -> bool {
  return std::visit(
      [](const auto& payload) {
        using T = std::decay_t<decltype(payload)>;
        return !(std::is_same_v<T, Game::Systems::AllyTributeAnswer> ||
                 std::is_same_v<T, Game::Command::AIAllyCall> ||
                 std::is_same_v<T, Game::Systems::AllyCallAnswer> ||
                 std::is_same_v<T, Game::Systems::AllyAppeal> ||
                 std::is_same_v<T, Game::Command::AIAllyAppealReply> ||
                 std::is_same_v<T, Game::Command::SetGarrisonLeash>);
      },
      order);
}

} // namespace Game::Net
