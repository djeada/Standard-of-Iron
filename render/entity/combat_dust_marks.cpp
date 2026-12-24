#include <QMatrix4x4>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/core/component.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "render/entity/building_collapse.h"
#include "render/entity/combat_dust_renderer_internal.h"
#include "render/frame/camera_visibility.h"
#include "render/frame/combat_dust_defaults.h"
#include "render/frame/frame_submitter.h"

namespace Render::GL {

using namespace combat_dust_detail;

void render_blood_stains(FrameSubmitter* renderer,
                         const DrawResources*,
                         Engine::Core::World* world) {
  if (renderer == nullptr || world == nullptr) {
    return;
  }

  EffectSight const sight{*renderer};

  auto blood_stains = world->collect_entities_with<Engine::Core::BloodStainComponent>();
  for (auto* blood_entity : blood_stains) {
    if (blood_entity == nullptr ||
        blood_entity->has_component<Engine::Core::PendingRemovalComponent>()) {
      continue;
    }

    auto* transform = blood_entity->get_component<Engine::Core::TransformComponent>();
    auto* blood_stain =
        blood_entity->get_component<Engine::Core::BloodStainComponent>();
    if (transform == nullptr || blood_stain == nullptr) {
      continue;
    }

    float const alpha_scale =
        blood_alpha_scale(blood_stain->elapsed_time, blood_stain->lifetime);
    if (alpha_scale <= 0.0F) {
      continue;
    }

    if (!sight.reaches(transform->position.x,
                       transform->position.z,
                       std::max(k_visibility_check_radius, blood_stain->radius))) {
      continue;
    }

    QVector3D const position(transform->position.x,
                             transform->position.y + k_blood_y_offset,
                             transform->position.z);
    renderer->blood_pool(position,
                         blood_stain->radius,
                         alpha_scale,
                         blood_stain->rotation,
                         blood_stain->aspect_ratio,
                         blood_stain->seed);
  }
}

} // namespace Render::GL
