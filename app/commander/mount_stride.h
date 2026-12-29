#pragma once

namespace Engine::Core {
struct Mount;
} // namespace Engine::Core

namespace App::Core {

// The footfalls of the animal he rides, in the rhythm of its gait, or the oars of his
// boat.
class MountStride {
public:
  // True when a foot comes down.
  auto advance(const Engine::Core::Mount& mount, float speed, float dt) -> bool;

  // The same for the oars of a boat, which count their strokes themselves: true when
  // the blades go in.
  auto pull(float stroke) -> bool;

  void halt() { m_phase = 0.0F; }

private:
  float m_phase{0.0F};
};

// How long it takes over one stride at that speed, as it is drawn.
[[nodiscard]] auto stride_seconds(const Engine::Core::Mount& mount,
                                  float speed) -> float;

} // namespace App::Core
