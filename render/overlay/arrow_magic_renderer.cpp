#include "render/overlay/arrow_magic_renderer.h"

#include <algorithm>
#include <cmath>

#include "game/systems/render_effects_frame.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/local_lighting.h"

namespace Render::GL {

namespace {
constexpr std::uint8_t k_fire = 1;
constexpr std::uint8_t k_ice = 2;
constexpr std::uint8_t k_poison = 3;
constexpr int k_motes = 4;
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
                      const Game::Systems::ProjectileView& projectile,
                      const QVector3D& head,
                      const QVector3D& color) {
  if (renderer == nullptr) {
    return;
  }
  const QVector3D delta = projectile.end - projectile.start;
  const QVector3D heading =
      delta.lengthSquared() > 1.0e-6F ? delta.normalized() : QVector3D(0, 0, 1);
  const float settle = std::clamp(projectile.progress * 8.0F, 0.0F, 1.0F);
  for (int mote = 1; mote <= k_motes; ++mote) {
    const float t = projectile.progress - 0.035F * static_cast<float>(mote);
    if (t <= 0.0F) {
      continue;
    }
    QVector3D at = projectile.start + delta * t;
    at.setY(at.y() + projectile.arc_height * 4.0F * t * (1.0F - t));
    renderer->metal_spark(
        at,
        color,
        (0.07F - 0.01F * static_cast<float>(mote)) * projectile.scale,
        1.3F * settle,
        std::fmod(projectile.progress * 0.6F + static_cast<float>(mote) * 0.06F, 0.26F),
        heading);
  }
  if (projectile.magic == k_fire) {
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
