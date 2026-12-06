#include "render/entity/weapon_magic_status_renderer.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "game/core/component.h"
#include "game/core/world.h"
#include "game/map/render_visibility_rules.h"
#include "render/frame/camera_visibility.h"
#include "render/frame/draw_commands.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/local_lighting.h"

namespace Render::GL {
namespace {

constexpr float k_visibility_radius = 3.0F;
constexpr float k_min_body_scale = 1.0F;
constexpr float k_degrees_to_radians = 3.14159265F / 180.0F;
const QVector3D k_venom(0.45F, 0.95F, 0.25F);
const QVector3D k_frost(0.62F, 0.88F, 1.0F);

// A point beside a unit, turned with it.
[[nodiscard]] auto beside(const Engine::Core::TransformComponent& transform,
                          float local_x,
                          float local_y,
                          float local_z,
                          float scale) -> QVector3D {
  const float yaw = transform.rotation.y * k_degrees_to_radians;
  const float sin_yaw = std::sin(yaw);
  const float cos_yaw = std::cos(yaw);
  const float x = local_x * scale;
  const float z = local_z * scale;
  return {transform.position.x + x * cos_yaw + z * sin_yaw,
          transform.position.y + local_y * scale,
          transform.position.z - x * sin_yaw + z * cos_yaw};
}

// Sparks live 0.28 s; staggering their age keeps a few in the air at once.
[[nodiscard]] auto spark_age(float time, float phase) -> float {
  return 0.02F + std::fmod(time + phase * 0.28F, 0.25F);
}

} // namespace

void render_weapon_magic_statuses(FrameSubmitter* renderer,
                                  Engine::Core::World* world) {
  if (renderer == nullptr || world == nullptr) {
    return;
  }
  const float time = renderer->get_animation_time();
  const CameraVisibility visibility{renderer->camera()};
  const auto& world_view = renderer->world_view();
  const auto fog =
      world_view.has_visibility() ? world_view.visibility()->snapshot_ptr() : nullptr;
  auto shown = [&](Engine::Core::EntityID id,
                   const Engine::Core::TransformComponent& transform) -> bool {
    if (world->has<Engine::Core::PendingRemovalComponent>(id) ||
        world->has<Engine::Core::BuildingComponent>(id)) {
      return false;
    }
    const auto* unit = world->try_get<Engine::Core::UnitComponent>(id);
    if (unit == nullptr || unit->health <= 0) {
      return false;
    }
    const float x = transform.position.x;
    const float z = transform.position.z;
    return (fog == nullptr || Game::Map::should_render_combat_effect(*fog, x, z)) &&
           visibility.is_entity_visible(x, z, k_visibility_radius);
  };
  auto fade_of = [](float remaining, float duration) {
    const float life = std::clamp(remaining / std::max(0.05F, duration), 0.0F, 1.0F);
    return std::clamp(life / 0.2F, 0.0F, 1.0F);
  };

  for (auto [id, poisoned, transform] :
       world->view<const Engine::Core::PoisonedStatusComponent,
                   const Engine::Core::TransformComponent>()) {
    if (poisoned.remaining_duration <= 0.0F || !shown(id, transform)) {
      continue;
    }
    const float fade = fade_of(poisoned.remaining_duration, poisoned.duration);
    const float size =
        std::max(k_min_body_scale, std::max(transform.scale.x, transform.scale.z));
    for (int mote = 0; mote < 3; ++mote) {
      const float phase =
          static_cast<float>(mote) * 2.1F + static_cast<float>(id) * 0.37F;
      renderer->metal_spark(beside(transform,
                                   0.22F * std::sin(phase),
                                   0.38F + 0.25F * static_cast<float>(mote),
                                   0.18F * std::cos(phase),
                                   size),
                            k_venom,
                            0.12F * size,
                            0.8F * fade,
                            spark_age(time, phase),
                            QVector3D(0.0F, 1.0F, 0.0F));
    }
    Render::LocalLight light;
    light.position = QVector3D(
        transform.position.x, transform.position.y + 0.6F, transform.position.z);
    light.color = k_venom;
    light.radius = 1.6F + 0.4F * size;
    light.intensity = 0.32F * fade;
    renderer->local_light(light);
  }

  for (auto [id, chilled, transform] :
       world->view<const Engine::Core::ChilledStatusComponent,
                   const Engine::Core::TransformComponent>()) {
    if (chilled.remaining_duration <= 0.0F || !shown(id, transform)) {
      continue;
    }
    const float fade = fade_of(chilled.remaining_duration, chilled.duration);
    const float size =
        std::max(k_min_body_scale, std::max(transform.scale.x, transform.scale.z));
    GroundMarkerCmd rime;
    rime.center = QVector3D(
        transform.position.x, transform.position.y + 0.05F, transform.position.z);
    rime.outer_radius = 0.55F * size;
    rime.thickness = rime.outer_radius;
    rime.color = k_frost;
    rime.alpha = 0.22F * fade;
    renderer->ground_marker(rime);
    for (int glint = 0; glint < 4; ++glint) {
      const float phase =
          static_cast<float>(glint) * 1.57F + static_cast<float>(id) * 0.53F;
      renderer->metal_spark(beside(transform,
                                   0.3F * std::sin(phase),
                                   0.12F + 0.12F * static_cast<float>(glint % 2),
                                   0.3F * std::cos(phase),
                                   size),
                            k_frost,
                            0.10F * size,
                            0.9F * fade,
                            spark_age(time, phase),
                            QVector3D(0.0F, 0.4F, 0.0F));
    }
    Render::LocalLight light;
    light.position = QVector3D(
        transform.position.x, transform.position.y + 0.5F, transform.position.z);
    light.color = k_frost;
    light.radius = 1.5F + 0.4F * size;
    light.intensity = 0.28F * fade;
    renderer->local_light(light);
  }
}

} // namespace Render::GL
