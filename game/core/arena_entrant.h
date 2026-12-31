#pragma once

namespace Engine::Core {

// Present while somebody who is no champion comes in through a gate of the arena, until
// he has reached his mark on the sand. The gates open for him and nothing else moves
// him.
struct ArenaEntrantComponent {
  float mark_x{0.0F};
  float mark_z{0.0F};
};

} // namespace Engine::Core
