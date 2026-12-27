#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/systems/render_effects_frame.h"
#include "render/entity/spell_effects.h"
#include "render/frame/fire.h"
#include "render/frame/frame_submitter.h"
#include "render/overlay/projectile_renderer_internal.h"

namespace Render::GL::projectile_renderer_detail {

// Ordinary fireballs vary slightly around unit scale. Heavy fire uses its
// splash radius in metres, including in the impact event.
inline constexpr float k_plume_scale = 2.0F;

inline void draw_fire_plume(FrameSubmitter& renderer,
                            const Game::Systems::ProjectileView& shot,
                            const QVector3D& tip,
                            bool reduced) {
  float const time = reduced ? 0.0F : renderer.get_animation_time();
  float const heat = reduced ? 0.68F : 1.0F;
  float const spread = std::min(0.17F * shot.scale, 0.75F);
  float const width = 0.20F + shot.progress * spread;
  Spells::draw_fireball(renderer, tip, width, heat, time, shot.color);
  add_night_projectile_light(
      &renderer, tip, Fire::like(shot.color, Fire::k_light), 3.2F + width * 3.0F, heat);

  // The head follows the live projectile. Feed the jet from the jaws, then
  // pinch it off as the last of the fire travels towards the mark.
  auto const delta = shot.end - shot.start;
  auto const side = std::hypot(delta.x(), delta.z()) > 0.001F
                        ? QVector3D(-delta.z(), 0.0F, delta.x()).normalized()
                        : QVector3D(1.0F, 0.0F, 0.0F);
  auto const up = QVector3D::crossProduct(side, delta).normalized();
  float const cut = std::clamp((shot.progress - 0.65F) / 0.35F, 0.0F, 1.0F);
  float const tail = shot.progress * cut * cut;
  int const segments = reduced ? 14 : 32;
  float const step = std::max(1.0F / static_cast<float>(segments),
                              2.0F * Spells::trail_step(delta, shot.arc_height));
  float const length = delta.length();
  for (int i = 0; i < segments; ++i) {
    float const t = tail + static_cast<float>(i) * step;
    if (t >= shot.progress) {
      break;
    }
    float const phase = length * t * 3.8F - time * 18.0F;
    auto const swirl = side * std::sin(phase) + up * std::cos(phase * 0.73F);
    float const radius = (0.20F + t * spread) * (1.0F + 0.12F * std::sin(phase));
    auto const center = flight_position(shot, t) + swirl * (0.38F * t * radius);
    float const glow = heat * std::min(1.0F, (shot.progress - t) / step);
    renderer.fireball(center,
                      Fire::like(shot.color, {1.0F, 0.72F - t * 0.39F, 0.12F}),
                      radius,
                      1.18F * glow,
                      time - 0.53F * t);
    if (!reduced && i % 4 == 2) {
      auto const rim = center + swirl * radius;
      renderer.fireball(rim,
                        Fire::like(shot.color, {0.72F, 0.17F, 0.03F}),
                        radius * 0.69F,
                        glow,
                        time + t);
      renderer.metal_spark(rim,
                           Fire::like(shot.color, {1.0F, 0.62F, 0.14F}),
                           0.13F,
                           glow,
                           std::fmod(time + 0.32F * t, 0.21F),
                           swirl);
    }
  }
}

inline void draw_fire_front(FrameSubmitter& renderer,
                            const Game::Systems::ProjectileImpactEvent& impact,
                            float growth,
                            float heat) {
  // Roll out from the strike, opening just inside the splash boundary.
  constexpr int lobes = 7;
  float const heading =
      std::atan2(impact.incoming_direction.z(), impact.incoming_direction.x());
  for (int i = 0; i < lobes; ++i) {
    float const angle =
        heading + 2.0F * std::numbers::pi_v<float> * static_cast<float>(i) / lobes;
    QVector3D const outward(std::cos(angle), 0.0F, std::sin(angle));
    float const roll = 0.5F + 0.5F * std::sin(angle * 3.0F + impact.age * 8.0F);
    float const reach = impact.scale * growth * (0.72F + 0.10F * roll);
    renderer.burning_flame(impact.position + outward * reach,
                           Fire::like(impact.color, {1.0F, 0.38F, 0.08F}),
                           impact.scale * (0.12F + 0.06F * roll),
                           1.35F * heat * growth,
                           impact.age + static_cast<float>(i) * 0.19F);
  }
}

} // namespace Render::GL::projectile_renderer_detail
