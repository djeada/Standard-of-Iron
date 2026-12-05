#pragma once

#include <QByteArray>
#include <QJsonObject>

#include <cstdint>
#include <optional>

namespace Game::Net {

inline constexpr int k_protocol_version = 2;
inline constexpr std::uint32_t k_max_body_bytes = 8U * 1024U * 1024U;
inline constexpr std::uint32_t k_max_blob_bytes = 64U * 1024U * 1024U;

enum class MessageType : std::uint8_t {
  Hello = 1,
  Reject,
  Welcome,
  Lobby,
  SeatRequest,
  Start,
  Loaded,
  Records,
  Order,
  PauseVote,
  Status,
  Desync,
  Bye,
  Ping,
  Chat,
};

struct Message {
  MessageType type = MessageType::Ping;
  QJsonObject body;
  QByteArray blob;
};

// Frame: "SOIN", type, body length, blob length, compact JSON body, blob.
[[nodiscard]] auto encode(const Message& message) -> QByteArray;

class Decoder {
public:
  void feed(const QByteArray& bytes);
  [[nodiscard]] auto next() -> std::optional<Message>;
  // A malformed or oversized frame: the stream cannot be resynchronised.
  [[nodiscard]] auto failed() const -> bool { return m_failed; }

private:
  QByteArray m_buffer;
  bool m_failed = false;
};

} // namespace Game::Net
