#pragma once

#include <cstdint>

namespace Game::Accessibility::CommanderChatter {

// How often commanders speak up on their own. Introductions, outcome lines, replies to
// the player and anything a mission authored are never affected: this only paces the
// unprompted reactions the generic voice banks make to the course of a match.
enum class Level : std::uint8_t {
  Off,
  Fewer,
  Normal,
};

void set_level(Level level);
[[nodiscard]] auto level() -> Level;

} // namespace Game::Accessibility::CommanderChatter
