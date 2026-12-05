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
  // The map hands this side an authored city, so its nation is not a choice.
  bool nation_locked = false;
  // Empty for the nation's usual commander.
  QString commander;
  // Index into the skirmish colours; no two seats share one.
  int color = 0;
  // The starting base on the map; empty only when the map has none to give.
  QString base_key;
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
  NoBase,
  NotReady
};

// What a seat can pick for itself; absent fields are left as they are.
struct SeatChoice {
  std::optional<QString> nation_id = std::nullopt;
  std::optional<QString> commander = std::nullopt;
  std::optional<int> color = std::nullopt;
  std::optional<QString> base_key = std::nullopt;

  [[nodiscard]] auto to_json() const -> QJsonObject;
  [[nodiscard]] static auto from_json(const QJsonObject& object) -> SeatChoice;
};

struct Lobby {
  // Path of the battlefield as every installation spells it (":/assets/maps/..").
  QString map;
  QByteArray map_hash;
  int host_owner = 0;
  int starting_gold = -1;
  // The starting bases this map offers.
  std::vector<QString> bases;
  std::vector<Seat> seats;

  [[nodiscard]] auto seat(int owner_id) -> Seat*;
  [[nodiscard]] auto seat(int owner_id) const -> const Seat*;
  [[nodiscard]] auto start_blocker() const -> StartBlocker;
  // The roster in the form skirmish setup takes.
  [[nodiscard]] auto player_configs() const -> QVariantList;
  void clear_ready();
  // Applies what is allowed of a choice and names the seats that changed. A
  // colour or base another seat in play holds is only taken, by swapping, when
  // `may_displace`.
  auto apply_choice(int owner_id,
                    const SeatChoice& choice,
                    bool may_displace) -> std::vector<int>;
  // Gives every seat in play that lacks a base one nobody in play holds.
  void settle_bases();

  [[nodiscard]] auto to_json() const -> QJsonObject;
  [[nodiscard]] static auto
  from_json(const QJsonObject& object) -> std::optional<Lobby>;
};

inline constexpr int k_max_seats = 8;
inline constexpr int k_max_name_length = 32;
inline constexpr int k_max_bases = 64;

[[nodiscard]] auto color_hex(int color) -> QString;

// A player name safe to show: printable, trimmed and short.
[[nodiscard]] auto clean_player_name(const QString& name) -> QString;

[[nodiscard]] auto hash_map_file(const QString& resolved_path) -> QByteArray;

} // namespace Game::Net
