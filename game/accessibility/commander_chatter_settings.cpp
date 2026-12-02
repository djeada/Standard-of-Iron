#include "commander_chatter_settings.h"

#include <atomic>

namespace Game::Accessibility::CommanderChatter {

namespace {
std::atomic<Level> g_level{Level::Normal};
} // namespace

void set_level(Level level) {
  g_level.store(level, std::memory_order_relaxed);
}

auto level() -> Level {
  return g_level.load(std::memory_order_relaxed);
}

} // namespace Game::Accessibility::CommanderChatter
