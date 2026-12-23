#pragma once

#include <vector>

namespace Render::GL {

// Shares a limited number of extras (townspeople, hearth smoke) among everything
// that wants them: the nearest are drawn, and they thin out towards the distance at
// which last frame's count ran out. Handing them out in drawing order instead makes
// people blink in and out as the camera turns.
class AmbientReach {
public:
  void begin_frame(int capacity, float seconds);

  // How visible `count` extras standing this far off are, 0 when out of reach.
  [[nodiscard]] auto share(float distance_sq, int count = 1) -> float;

private:
  struct Request {
    float distance;
    int count;
  };

  static constexpr float k_unlimited = 200.0F;

  std::vector<Request> m_requests;
  int m_capacity{0};
  float m_reach{k_unlimited};
};

} // namespace Render::GL
