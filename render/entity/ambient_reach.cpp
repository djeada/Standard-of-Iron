#include "render/entity/ambient_reach.h"

#include <algorithm>
#include <cmath>

#include "render/entity/ambient_visibility.h"

namespace Render::GL {

void AmbientReach::begin_frame(int capacity, float seconds) {
  // Quick enough to follow a turn of the camera, slow enough to be a fade.
  constexpr float k_metres_per_second = 45.0F;

  std::sort(
      m_requests.begin(), m_requests.end(), [](const Request& lhs, const Request& rhs) {
        return lhs.distance < rhs.distance;
      });
  float wanted = k_unlimited;
  int drawn = 0;
  for (const Request& request : m_requests) {
    drawn += request.count;
    if (drawn > capacity) {
      wanted = request.distance;
      break;
    }
  }
  const float step = k_metres_per_second * std::max(seconds, 0.0F);
  m_reach += std::clamp(wanted - m_reach, -step, step);
  m_capacity = capacity;
  m_requests.clear();
}

auto AmbientReach::share(float distance_sq, int count) -> float {
  if (m_capacity <= 0 || count <= 0) {
    return 0.0F;
  }
  m_requests.push_back({std::sqrt(std::max(distance_sq, 0.0F)), count});
  return ambient_visibility(distance_sq, m_reach);
}

} // namespace Render::GL
