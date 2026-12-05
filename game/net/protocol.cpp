#include "protocol.h"

#include <QJsonDocument>
#include <QtEndian>

#include <algorithm>
#include <array>

namespace Game::Net {
namespace {

constexpr std::array<char, 4> k_magic{'S', 'O', 'I', 'N'};
constexpr qsizetype k_header_bytes = 13;

auto known(std::uint8_t type) -> bool {
  return type >= static_cast<std::uint8_t>(MessageType::Hello) &&
         type <= static_cast<std::uint8_t>(MessageType::Ping);
}

} // namespace

auto encode(const Message& message) -> QByteArray {
  const QByteArray body =
      message.body.isEmpty()
          ? QByteArray{}
          : QJsonDocument(message.body).toJson(QJsonDocument::Compact);
  QByteArray frame(k_header_bytes, '\0');
  std::copy(k_magic.begin(), k_magic.end(), frame.begin());
  frame[4] = static_cast<char>(message.type);
  qToLittleEndian(static_cast<std::uint32_t>(body.size()), frame.data() + 5);
  qToLittleEndian(static_cast<std::uint32_t>(message.blob.size()), frame.data() + 9);
  frame += body;
  frame += message.blob;
  return frame;
}

void Decoder::feed(const QByteArray& bytes) {
  if (!m_failed) {
    m_buffer += bytes;
  }
}

auto Decoder::next() -> std::optional<Message> {
  if (m_failed || m_buffer.size() < k_header_bytes) {
    return std::nullopt;
  }
  const auto type = static_cast<std::uint8_t>(m_buffer[4]);
  const auto body_size = qFromLittleEndian<std::uint32_t>(m_buffer.constData() + 5);
  const auto blob_size = qFromLittleEndian<std::uint32_t>(m_buffer.constData() + 9);
  if (!std::equal(k_magic.begin(), k_magic.end(), m_buffer.constData()) ||
      !known(type) || body_size > k_max_body_bytes || blob_size > k_max_blob_bytes) {
    m_failed = true;
    m_buffer.clear();
    return std::nullopt;
  }
  const qsizetype total = k_header_bytes + static_cast<qsizetype>(body_size) +
                          static_cast<qsizetype>(blob_size);
  if (m_buffer.size() < total) {
    return std::nullopt;
  }
  Message message;
  message.type = static_cast<MessageType>(type);
  if (body_size != 0) {
    const auto document =
        QJsonDocument::fromJson(m_buffer.mid(k_header_bytes, body_size));
    if (!document.isObject()) {
      m_failed = true;
      m_buffer.clear();
      return std::nullopt;
    }
    message.body = document.object();
  }
  message.blob = m_buffer.mid(k_header_bytes + body_size, blob_size);
  m_buffer.remove(0, total);
  return message;
}

} // namespace Game::Net
