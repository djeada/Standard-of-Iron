#pragma once

#include <QVector3D>

#include <cmath>

#include "entity_id.h"

namespace Engine::Core {

// Present only while a led commander is attached to a face. Both endpoints
// are world-space foot positions. A parapet can rise above its landing.
struct CommanderClimbComponent {
  static constexpr float k_max_climb = 3.35F;
  static constexpr float k_max_span = 2.20F;

  QVector3D from;
  QVector3D to;
  float crest{0.0F};
  float progress{0.0F};
  EntityID wall_id{0};

  // An interrupted climb can only resume between its original handholds.
  [[nodiscard]] auto can_resume_at(float x, float z) const -> bool {
    constexpr float tolerance = 0.001F;
    float const rise = crest - from.y();
    float const drop = crest - to.y();
    return progress >= 0.0F && progress < 1.0F && rise > 0.0F &&
           rise <= k_max_climb + tolerance && drop >= 0.0F &&
           drop <= k_max_climb + tolerance &&
           std::hypot(to.x() - from.x(), to.z() - from.z()) <= k_max_span + tolerance &&
           std::hypot(from.x() - x, from.z() - z) <= k_max_span + tolerance &&
           std::hypot(to.x() - x, to.z() - z) <= k_max_span + tolerance;
  }
};

} // namespace Engine::Core
