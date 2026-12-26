#include "render/overlay/arrow_magic_renderer.h"

#include <algorithm>
#include <cmath>

#include "game/accessibility/motion_settings.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/local_lighting.h"

namespace Render::GL {

namespace {
constexpr std::uint8_t k_fire = 1;
constexpr std::uint8_t k_ice = 2;
constexpr std::uint8_t k_poison = 3;
constexpr int k_motes = 4;
constexpr float k_spacing = 0.035F;
} // namespace

auto arrow_magic_color(std::uint8_t magic) -> std::optional<QVector3D> {
  switch (magic) {
  case k_fire:
    return QVector3D(1.0F, 0.42F, 0.08F);
  case k_ice:
    return QVector3D(0.55F, 0.85F, 1.0F);
  case k_poison:
    return QVector3D(0.45F, 0.95F, 0.25F);
  default:
    return std::nullopt;
  }
}

void draw_arrow_magic(FrameSubmitter* renderer,
                      const ArrowFlight& projectile,
                      const QVector3D& color) {
  const QVector3D& head = projectile.head;
  if (renderer == nullptr) {
    return;
  }
  const bool reduced = Game::Accessibility::MotionSettings::reduced_motion();
  const QVector3D delta = projectile.end - projectile.start;
  const QVector3D side = QVector3D(delta.z(), 0.0F, -delta.x()).normalized();
  const float arc = 4.0F * projectile.arc_height;
  const float settle = std::clamp(projectile.progress * 8.0F, 0.0F, 1.0F);
  const int count = reduced ? 2 : k_motes;
  for (int mote = 1; mote <= count; ++mote) {
    const float t = projectile.progress - k_spacing * static_cast<float>(mote);
    if (t <= 0.0F) {
      break;
    }
    const float tail = static_cast<float>(mote) / static_cast<float>(k_motes);
    QVector3D at = projectile.start + delta * t;
    at.setY(at.y() + arc * t * (1.0F - t));
    QVector3D tangent = delta;
    tangent.setY(delta.y() + arc * (1.0F - 2.0F * t));
    if (!reduced) {
      // Ice splinters to either side. Embers rise and venom beads fall away.
      const float drift = tail * projectile.scale;
      if (projectile.magic == k_ice) {
        at += side * ((mote % 2 == 0 ? 0.08F : -0.08F) * drift);
      } else {
        const float lift = projectile.magic == k_fire ? 0.16F : -0.13F;
        at.setY(at.y() + lift * tail * drift);
        at += side * (0.065F * drift * std::sin(12.0F * t - 3.0F * tail));
      }
    }

    // Sample a cooling trail along the arc. Even the shortest spark lasts 135 ms.
    const float fade = std::min(settle, t / k_spacing);
    renderer->metal_spark(at,
                          color,
                          (0.07F - 0.04F * tail) * projectile.scale,
                          (1.3F - 0.55F * tail) * fade,
                          0.012F + 0.088F * tail,
                          tangent.lengthSquared() > 1.0e-6F ? tangent.normalized()
                                                            : QVector3D(0, 0, 1));
  }
  if (!reduced && projectile.magic == k_fire) {
    renderer->burning_flame(head,
                            color,
                            0.05F * projectile.scale,
                            0.6F * settle,
                            projectile.progress * 3.0F);
  }
  Render::LocalLight light;
  light.position = head;
  light.color = color;
  light.radius = 2.4F;
  light.intensity = 0.7F * settle;
  renderer->local_light(light);
}

} // namespace Render::GL
