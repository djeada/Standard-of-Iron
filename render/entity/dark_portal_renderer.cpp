#include "render/entity/dark_portal_renderer.h"

#include <QVector3D>

#include <cmath>
#include <numbers>

#include "game/core/component_core.h"
#include "game/core/component_gameplay.h"
#include "game/core/world.h"
#include "render/frame/fire.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/local_lighting.h"

namespace Render::GL {

void render_dark_portals(FrameSubmitter& renderer, Engine::Core::World& world) {
  float const time = renderer.get_animation_time();
  for (auto [id, portal, transform] : world.view<Engine::Core::DarkPortalComponent,
                                                 Engine::Core::TransformComponent>()) {
    float const openness = portal.openness();
    if (openness <= 0.0F) {
      continue;
    }
    float const yaw = transform.rotation.y * std::numbers::pi_v<float> / 180.0F;
    QVector3D const sill(
        transform.position.x, transform.position.y, transform.position.z);
    QVector3D const along(std::cos(yaw), 0.0F, -std::sin(yaw));
    QVector3D const ahead(std::sin(yaw), 0.0F, std::cos(yaw));
    float const seed = static_cast<float>(id % 61U) * 0.37F;
    renderer.dark_portal(sill, along, portal.half_width, openness, seed, time);

    float const flicker = 1.0F + (0.10F * std::sin((time * 11.0F) + seed)) +
                          (0.06F * std::sin((time * 23.0F) + (seed * 2.0F)));
    renderer.local_light({.position = sill + ahead * 0.8F +
                                      QVector3D(0.0F, portal.half_width * 0.8F, 0.0F),
                          .color = Render::Fire::k_soul_light,
                          .radius = portal.half_width * 4.2F,
                          .intensity = 1.5F * openness * flicker});
  }
}

} // namespace Render::GL
