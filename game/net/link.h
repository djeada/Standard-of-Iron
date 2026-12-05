#pragma once

#include <memory>
#include <optional>
#include <utility>

#include "protocol.h"

namespace Game::Net {

// One connection to one other game. Direct TCP today; a Steam relay
// connection implements the same interface.
class Link {
public:
  Link() = default;
  Link(const Link&) = delete;
  auto operator=(const Link&) -> Link& = delete;
  virtual ~Link() = default;

  // Thread safe and non-blocking.
  virtual void send(const Message& message) = 0;
  [[nodiscard]] virtual auto receive() -> std::optional<Message> = 0;
  // False once either side closed; messages already received stay readable.
  [[nodiscard]] virtual auto open() const -> bool = 0;
  // Delivers what was already sent, then closes.
  virtual void close() = 0;
};

[[nodiscard]] auto
make_loopback_pair() -> std::pair<std::unique_ptr<Link>, std::unique_ptr<Link>>;

} // namespace Game::Net
