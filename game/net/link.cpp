#include "link.h"

#include <array>
#include <mutex>

namespace Game::Net {
namespace {

struct Wire {
  std::mutex mutex;
  std::array<Decoder, 2> inbox;
  bool open = true;
};

class LoopbackLink final : public Link {
public:
  LoopbackLink(std::shared_ptr<Wire> wire, std::size_t side)
      : m_wire(std::move(wire))
      , m_side(side) {}

  ~LoopbackLink() override { close(); }

  void send(const Message& message) override {
    const std::lock_guard lock(m_wire->mutex);
    if (m_wire->open) {
      m_wire->inbox[1 - m_side].feed(encode(message));
    }
  }

  auto receive() -> std::optional<Message> override {
    const std::lock_guard lock(m_wire->mutex);
    return m_wire->inbox[m_side].next();
  }

  auto open() const -> bool override {
    const std::lock_guard lock(m_wire->mutex);
    return m_wire->open;
  }

  void close() override {
    const std::lock_guard lock(m_wire->mutex);
    m_wire->open = false;
  }

private:
  std::shared_ptr<Wire> m_wire;
  std::size_t m_side;
};

} // namespace

auto make_loopback_pair() -> std::pair<std::unique_ptr<Link>, std::unique_ptr<Link>> {
  auto wire = std::make_shared<Wire>();
  return {std::make_unique<LoopbackLink>(wire, 0),
          std::make_unique<LoopbackLink>(wire, 1)};
}

} // namespace Game::Net
