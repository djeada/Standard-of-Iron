#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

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

// 100 ms at 60 Hz between issuing an order and the tick that applies it.
inline constexpr std::uint32_t k_default_input_delay_ticks = 6;
inline constexpr std::uint32_t k_digest_interval_ticks = 30;

// True for the orders a player may send; computer-opponent orders never cross
// the network.
[[nodiscard]] auto is_player_order(const Game::Command::Payload& order) -> bool;

} // namespace Game::Net
