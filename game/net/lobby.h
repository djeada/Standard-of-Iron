#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QVariantList>

#include <cstdint>
#include <optional>
#include <vector>

namespace Game::Net {

enum class SeatKind : std::uint8_t {
  Human,
  Computer,
  Closed
};

struct Seat {
  int owner_id = 0;
  SeatKind kind = SeatKind::Closed;
  // Empty while a human seat waits for someone to take it.
  QString player_name;
  QString nation_id;
  int team_id = 1;
  QString difficulty;
  bool ready = false;

  [[nodiscard]] auto taken() const -> bool {
    return kind == SeatKind::Human && !player_name.isEmpty();
  }
};

// Why the host cannot start the match yet.
enum class StartBlocker : std::uint8_t {
  None,
  NoMap,
  OpenSeat,
  TooFewPlayers,
  OneTeam,
  NotReady
};

struct Lobby {
  // Path of the battlefield as every installation spells it (":/assets/maps/..").
  QString map;
  QByteArray map_hash;
  int host_owner = 0;
  int starting_gold = -1;
  std::vector<Seat> seats;

  [[nodiscard]] auto seat(int owner_id) -> Seat*;
  [[nodiscard]] auto seat(int owner_id) const -> const Seat*;
  [[nodiscard]] auto start_blocker() const -> StartBlocker;
  // The roster in the form skirmish setup takes.
  [[nodiscard]] auto player_configs() const -> QVariantList;
  void clear_ready();

  [[nodiscard]] auto to_json() const -> QJsonObject;
  [[nodiscard]] static auto
  from_json(const QJsonObject& object) -> std::optional<Lobby>;
};

inline constexpr int k_max_seats = 8;
inline constexpr int k_max_name_length = 32;

// A player name safe to show: printable, trimmed and short.
[[nodiscard]] auto clean_player_name(const QString& name) -> QString;

[[nodiscard]] auto hash_map_file(const QString& resolved_path) -> QByteArray;

} // namespace Game::Net
