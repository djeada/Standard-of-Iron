#pragma once

namespace Engine::Core {

// Present while one of the dead is busy with the public of the arena and not with a
// fighter. Nobody else leads him then.
struct RampagerComponent {
  // How many of his blows have come down among the people, and where the last one did.
  int blows{0};
  // Which of his blows the place he is on his way to is meant for.
  int on_the_way_to{-1};
  float x{0.0F};
  float y{0.0F};
  float z{0.0F};
};

} // namespace Engine::Core
