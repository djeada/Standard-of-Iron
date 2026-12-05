#pragma once

#include <QString>

#include <cstdint>
#include <memory>

#include "link.h"

namespace Game::Net {

inline constexpr std::uint16_t k_default_port = 47624;

// TCP connections run on their own thread, so a game that is busy loading a
// battlefield still answers heartbeats.
class TcpListener {
public:
  TcpListener();
  ~TcpListener();
  TcpListener(const TcpListener&) = delete;
  auto operator=(const TcpListener&) -> TcpListener& = delete;

  // Port 0 picks a free port.
  [[nodiscard]] auto listen(std::uint16_t port) -> bool;
  [[nodiscard]] auto port() const -> std::uint16_t;
  [[nodiscard]] auto error() const -> QString;
  [[nodiscard]] auto accept() -> std::unique_ptr<Link>;

private:
  struct State;
  std::unique_ptr<State> m_state;
};

// Returns at once; the link closes itself if the host cannot be reached.
[[nodiscard]] auto connect_tcp(const QString& host,
                               std::uint16_t port) -> std::unique_ptr<Link>;

} // namespace Game::Net
