#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "render/frame/fire.h"
#include "render/frame/frame_submitter.h"

namespace Render::GL::Spells {

// The overarm pose is loaded at 34%. Both casts leave on the ranged
// action's projectile release event, before the caster starts recovering.
inline constexpr float k_loaded = 0.34F;
inline constexpr float k_release = 0.46F;

[[nodiscard]] constexpr auto gather(float phase) -> float {
  if (phase >= k_release) {
    return 0.0F;
  }
  float const t = std::clamp(phase / k_loaded, 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

// Keep the same hot heart and ember-coloured shell from the palm to the target.
inline void draw_fireball(FrameSubmitter& renderer,
                          const QVector3D& center,
                          float radius,
                          float heat,
                          float time,
                          const QVector3D& kind = Fire::k_light) {
  renderer.fireball(
      center, Fire::like(kind, {0.34F, 0.09F, 0.02F}), radius, 0.72F * heat, time);
  renderer.fireball(center,
                    Fire::like(kind, {1.0F, 0.42F, 0.07F}),
                    radius * 0.63F,
                    1.25F * heat,
                    time * 1.37F + 1.9F);
  renderer.fireball(center,
                    Fire::like(kind, {1.0F, 0.88F, 0.55F}),
                    radius * 0.28F,
                    2.15F * heat * heat,
                    time * 1.83F + 4.4F);
}

// Bound the spacing in world units even for steep arcs. The maximum speed
// along the parabola occurs at one of its two ends.
[[nodiscard]] inline auto trail_step(const QVector3D& delta, float arc) -> float {
  auto steepest = delta;
  steepest.setY(std::abs(delta.y()) + 4.0F * std::abs(arc));
  return 0.11F / std::max(5.5F, steepest.length());
}

// Start with a spray at contact, then shed two smaller showers as it opens.
// The shader itself gives each ray a lifetime of 0.135 to 0.24 seconds.
[[nodiscard]] constexpr auto ember_age(float seconds, int index) -> float {
  return seconds - 0.085F * static_cast<float>(index % 3);
}

} // namespace Render::GL::Spells
