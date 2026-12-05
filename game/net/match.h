#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "../command/command.h"
#include "lobby.h"

namespace Game::Net {

// Why a connection or match ended. The client words these for the player.
enum class Failure : std::uint8_t {
  None,
  Unreachable,
  VersionMismatch,
  ContentMismatch,
  LobbyFull,
  AlreadyStarted,
  ConnectionLost,
  ProtocolError,
  HostLeft,
  Desync
};

// Two games can play together only when these are equal.
struct Identity {
  QString build_id;
  QString content_digest;

  [[nodiscard]] static auto current() -> Identity;
};

struct MatchStart {
  Lobby lobby;
  int owner_id = 0;
  std::uint64_t seed = 0;
  std::uint32_t input_delay = 0;
  // Set when rejoining a running match: the battle as it stood at that tick.
  QByteArray checkpoint;
};

struct PlayerStatus {
  int owner_id = 0;
  QString name;
  bool connected = true;
  bool loaded = false;
  bool wants_pause = false;
};

struct MatchStatus {
  std::vector<PlayerStatus> players;
  bool paused = false;
  bool waiting_for_players = false;

  [[nodiscard]] auto to_json() const -> QJsonObject;
  [[nodiscard]] static auto from_json(const QJsonObject& object) -> MatchStatus;
};

struct DesyncReport {
  QString player_name;
  std::uint64_t tick = 0;
  QString subsystem;
};

struct ChatLine {
  // Counts up from one in the order this game heard the lines.
  std::uint64_t id = 0;
  int owner_id = 0;
  QString name;
  QString text;
};

inline constexpr int k_max_chat_length = 200;
inline constexpr std::size_t k_chat_history_lines = 100;

// A chat line safe to show: printable, on one line, trimmed and short.
[[nodiscard]] auto clean_chat_text(const QString& text) -> QString;

// The lines one game has heard, oldest first; only the newest are kept.
class ChatLog {
public:
  void add(int owner_id, QString name, QString text);
  [[nodiscard]] auto lines() const -> const std::vector<ChatLine>& { return m_lines; }
  // Changes whenever a line arrives.
  [[nodiscard]] auto revision() const -> std::uint64_t { return m_revision; }

private:
  std::vector<ChatLine> m_lines;
  std::uint64_t m_revision = 0;
};

// 100 ms at 60 Hz between issuing an order and the tick that applies it.
inline constexpr std::uint32_t k_default_input_delay_ticks = 6;
inline constexpr std::uint32_t k_digest_interval_ticks = 30;

// True for the orders a player may send; computer-opponent orders never cross
// the network.
[[nodiscard]] auto is_player_order(const Game::Command::Payload& order) -> bool;

} // namespace Game::Net
