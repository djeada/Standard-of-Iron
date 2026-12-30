#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "game/core/entity.h"
#include "game/units/building_body.h"
#include "render/entity/home_activity.h"
#include "render/frame/draw_context.h"
#include "render/frame/submitter.h"

namespace Render::GL {

// Each section throws its own handful over the parapet. Sample in local
// metres so that every throw travels inward, including around the turns.
struct ArenaPetal {
  QVector3D position;
  float yaw{};
  float tilt{};
  float size{};
};

[[nodiscard]] inline auto sample_arena_petal(std::uint32_t seed,
                                             float age) -> ArenaPetal {
  const auto draw = [seed](std::uint32_t n) {
    return static_cast<float>(ambient_hash(seed + n * 0x9e3779b9U) & 65535U) / 65536.0F;
  };
  const float time = age - 0.28F - 1.65F * draw(1);
  if (time <= 0.0F || time >= 9.0F) {
    return {};
  }
  // Reach the sand at the positive root of y = y0 + vt - gt²/2.
  constexpr float height = 3.65F;
  constexpr float gravity = 5.2F;
  const float speed = 3.0F + draw(2) * 3.5F;
  const float land =
      (speed + std::sqrt(speed * speed + 2.0F * gravity * height)) / gravity;
  const float t = std::min(time, land);
  const float flutter = 8.0F * t + 6.28F * draw(3);
  const float airborne = std::clamp((land - t) / 0.45F, 0.0F, 1.0F);
  const float x = (draw(4) - 0.5F) * (2.2F + 2.8F * t) + 0.35F * std::sin(flutter);
  const float y = height + speed * t - 0.5F * gravity * t * t;
  const float z = -6.9F - (4.8F + 4.5F * draw(5)) * t / (1.0F + 0.42F * t);
  const float fade = std::min({1.0F, time * 6.0F, 9.0F - time});
  return {{x, 0.025F + std::max(y, 0.0F), z},
          300.0F * t + draw(6) * 360.0F,
          78.0F * std::sin(flutter) * airborne,
          fade * (0.055F + 0.044F * draw(7))};
}

inline void submit_colosseum_petals(const DrawContext& ctx, ISubmitter& out) {
  if (!ctx.entity || !ctx.home_activity || ctx.template_prewarm) {
    return;
  }
  const float age = ctx.home_activity->mood.celebration_age(ctx.animation_time);
  if (age <= 0.0F || age >= 11.0F) {
    return;
  }
  const auto seed = household_seed(ctx.entity->get_id());
  auto frame = ctx.model;
  frame.scale(1.0F / Game::Units::building_spawn_scale("marketplace").horizontal);
  const int count =
      static_cast<int>(std::ceil(9.0F * ctx.home_activity->stands_filled));
  for (int i = 0; i < count; ++i) {
    const auto key = ambient_hash(seed * 747796405U + static_cast<std::uint32_t>(i));
    const auto petal = sample_arena_petal(key, age);
    if (petal.size < 0.001F) {
      continue;
    }
    auto model = frame;
    model.translate(petal.position);
    model.rotate(petal.yaw, 0.0F, 1.0F, 0.0F);
    model.rotate(petal.tilt, 1.0F, 0.0F, 0.0F);
    model.scale(petal.size, 0.12F * petal.size, 0.64F * petal.size);
    const auto colour = (key % 4U == 0U) ? QVector3D(1.0F, 0.73F, 0.18F)
                                         : QVector3D(0.90F, 0.046F, 0.085F);
    out.mesh(get_unit_sphere(3, 5), model, colour);
  }
}

} // namespace Render::GL
