#include "render/entity/production_completion_renderer.h"

#include <QtGlobal>

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/core/component_economy.h"
#include "game/core/component_presentation.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/map/render_visibility_rules.h"
#include "game/map/visibility_service.h"
#include "render/entity/upgrade_effect.h"
#include "render/frame/camera_visibility.h"
#include "render/frame/draw_commands.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/local_lighting.h"
#include "render/frame/world_view.h"
#include "scene/camera.h"

namespace Render::GL {

namespace {

constexpr float k_fade_in_seconds = 0.12F;
constexpr float k_flare_seconds = 0.45F;
constexpr float k_ring_seconds = 0.85F;
constexpr float k_ring_delay_seconds = 0.26F;
constexpr int k_ring_count = 2;

constexpr float k_spark_cycle_seconds = 0.28F;
constexpr int k_glint_count = 12;
constexpr QVector3D k_gold{1.0F, 0.78F, 0.30F};
constexpr QVector3D k_pale_gold{1.0F, 0.94F, 0.72F};

constexpr float k_ripe_pulse_seconds = 2.4F;
constexpr float k_ripe_field_radius = 5.7F;
constexpr int k_ripe_glint_count = 8;

constexpr QVector3D k_grave_light{0.30F, 0.86F, 0.52F};
constexpr QVector3D k_pale_grave{0.76F, 1.0F, 0.84F};

struct FlarePalette {
  QVector3D core;
  QVector3D pale;
};

auto palette_for(Engine::Core::SpawnFlareStyle style) -> FlarePalette {
  if (style == Engine::Core::SpawnFlareStyle::Awakening) {
    return {k_grave_light, k_pale_grave};
  }
  return {k_gold, k_pale_gold};
}

void submit_ground_disc(FrameSubmitter* renderer,
                        const QVector3D& ground,
                        float radius,
                        float alpha,
                        const FlarePalette& palette) {
  if (alpha <= 0.01F) {
    return;
  }
  GroundMarkerCmd disc;
  disc.center = QVector3D(ground.x(), ground.y() + 0.05F, ground.z());
  disc.outer_radius = radius * 0.95F;
  disc.thickness = disc.outer_radius;
  disc.color = palette.pale;
  disc.alpha = alpha;
  renderer->ground_marker(disc);
}

void submit_ground_ring(FrameSubmitter* renderer,
                        const QVector3D& ground,
                        float radius,
                        float ring_age,
                        float alpha_scale,
                        const FlarePalette& palette) {
  if (ring_age < 0.0F || ring_age >= k_ring_seconds || alpha_scale <= 0.01F) {
    return;
  }
  const float travel = ring_age / k_ring_seconds;
  const float fade = (1.0F - travel) * (1.0F - travel);
  GroundMarkerCmd ring;
  ring.center = QVector3D(ground.x(), ground.y() + 0.07F, ground.z());
  ring.outer_radius = radius * (0.55F + 1.10F * travel);
  ring.thickness = std::max(0.08F, radius * 0.16F * (1.0F - 0.5F * travel));
  ring.color = palette.core;
  ring.alpha = alpha_scale * fade;
  renderer->ground_marker(ring);
}

void submit_glow_light(FrameSubmitter* renderer,
                       const QVector3D& position,
                       float radius,
                       float intensity,
                       float flare,
                       const FlarePalette& palette) {
  Render::LocalLight glow;
  glow.position = position + QVector3D(0.0F, radius * 0.75F, 0.0F);
  glow.color = palette.core;
  glow.radius = std::clamp(radius * 2.6F, 4.0F, 9.0F);
  glow.intensity = std::min(1.05F, 0.5F * intensity + 0.7F * flare);
  renderer->local_light(glow);
}

} // namespace

void render_production_completions(FrameSubmitter* renderer,
                                   Engine::Core::World* world,
                                   int local_owner_id,
                                   bool reduced_motion) {
  if (renderer == nullptr || world == nullptr) {
    return;
  }

  const auto& world_view = renderer->world_view();
  const auto visibility = world_view.has_visibility()
                              ? world_view.visibility()->snapshot_ptr()
                              : Game::Map::VisibilityService::SnapshotPtr{};
  const bool fog_applies = visibility != nullptr && visibility->initialized &&
                           !Game::Core::is_neutral_owner(local_owner_id);

  for (auto [entity_id, effect, transform, unit] :
       world->view<Engine::Core::ProductionCompletionComponent,
                   Engine::Core::TransformComponent,
                   Engine::Core::UnitComponent>()) {
    if (unit.health <= 0 ||
        world->has<Engine::Core::PendingRemovalComponent>(entity_id) ||
        effect.remaining <= 0.0F) {
      continue;
    }
    if (fog_applies && unit.owner_id != local_owner_id &&
        Game::Map::classify_world_visibility(
            *visibility, transform.position.x, transform.position.z) !=
            Game::Map::RenderVisibilityState::Visible) {
      continue;
    }

    const float duration = std::max(effect.duration, 0.01F);
    const float age = duration - effect.remaining;
    const float progress = std::clamp(age / duration, 0.0F, 1.0F);
    if (effect.style == Engine::Core::SpawnFlareStyle::Upgrade) {
      const auto* camera = renderer->camera();
      const QVector3D base(
          transform.position.x, transform.position.y, transform.position.z);
      if (CameraVisibility(camera).is_position_visible(base, effect.radius + 5.0F)) {
        submit_upgrade_effect(*renderer,
                              camera ? camera->get_view_matrix() : QMatrix4x4{},
                              base,
                              unit.spawn_type,
                              effect.radius,
                              progress,
                              reduced_motion);
      }
      continue;
    }
    const FlarePalette palette = palette_for(effect.style);
    const float fade_in = std::clamp(age / k_fade_in_seconds, 0.0F, 1.0F);
    const float fade_out = 1.0F - progress * progress * (3.0F - 2.0F * progress);
    const float intensity = fade_in * fade_out;
    const float flare = fade_in * std::clamp(1.0F - age / k_flare_seconds, 0.0F, 1.0F);
    const QVector3D ground(
        transform.position.x, transform.position.y, transform.position.z);
    const QVector3D position(ground.x(), ground.y() + 0.08F, ground.z());
    const float time = reduced_motion ? 0.0F : age;
    const float radius =
        effect.radius * (reduced_motion ? 1.0F : 1.0F + 0.18F * progress);

    submit_ground_disc(renderer,
                       ground,
                       effect.radius,
                       0.16F * intensity * intensity + 0.22F * flare,
                       palette);
    submit_glow_light(renderer, ground, effect.radius, intensity, flare, palette);

    renderer->healer_aura(position, palette.core, radius, intensity, time);
    renderer->healer_aura(
        position, palette.pale, radius * 0.78F, intensity * 0.9F, time);
    renderer->healer_aura(
        position, palette.pale, radius * 0.52F, intensity * 0.8F, time);
    if (reduced_motion) {
      submit_ground_ring(renderer,
                         ground,
                         effect.radius,
                         k_ring_seconds * 0.35F,
                         0.55F * intensity,
                         palette);
      continue;
    }

    for (int ring = 0; ring < k_ring_count; ++ring) {
      submit_ground_ring(renderer,
                         ground,
                         effect.radius,
                         age - static_cast<float>(ring) * k_ring_delay_seconds,
                         0.60F - 0.18F * static_cast<float>(ring),
                         palette);
    }

    for (int i = 0; i < k_glint_count; ++i) {
      const float phase = static_cast<float>(i) / k_glint_count;
      const float angle = phase * 2.0F * std::numbers::pi_v<float> + age * 0.65F;
      const float orbit = radius * (0.70F + 0.18F * std::sin(phase * 19.0F));
      const float height = effect.radius * (0.12F + progress * 0.85F + phase * 0.30F);
      const QVector3D outward(std::cos(angle), 0.0F, std::sin(angle));
      const QVector3D glint =
          position + outward * orbit + QVector3D(0.0F, height, 0.0F);

      const float spark_age =
          std::fmod(age + phase * k_spark_cycle_seconds, k_spark_cycle_seconds);
      const float shimmer = 0.75F + 0.25F * std::sin(age * 7.0F + phase * 23.0F);
      renderer->metal_spark(
          glint,
          i % 3 == 0 ? palette.pale : palette.core,
          0.09F + 0.035F * effect.radius,
          (intensity + flare) * shimmer * 1.3F,
          spark_age,
          (outward * 0.5F + QVector3D(0.0F, 1.0F, 0.0F)).normalized());
    }
  }
}

void render_ripe_fields(FrameSubmitter* renderer,
                        Engine::Core::World* world,
                        int local_owner_id,
                        bool reduced_motion) {
  if (renderer == nullptr || world == nullptr) {
    return;
  }
  const FlarePalette palette = palette_for(Engine::Core::SpawnFlareStyle::Recruit);
  const float clock = renderer->get_animation_time();
  for (auto [entity_id, farm, transform, unit] :
       world->view<Engine::Core::FarmComponent,
                   Engine::Core::TransformComponent,
                   Engine::Core::UnitComponent>()) {
    if (!farm.ripe() || unit.owner_id != local_owner_id || unit.health <= 0 ||
        world->has<Engine::Core::PendingRemovalComponent>(entity_id) ||
        world->has<Engine::Core::ProductionCompletionComponent>(entity_id)) {
      continue;
    }
    const float offset = static_cast<float>(entity_id % 97U) * 0.137F;
    const float cycle =
        reduced_motion ? 0.25F : std::fmod(clock / k_ripe_pulse_seconds + offset, 1.0F);
    const float pulse =
        0.5F - 0.5F * std::cos(cycle * 2.0F * std::numbers::pi_v<float>);
    const float intensity = 0.34F + 0.26F * pulse;
    const QVector3D ground(
        transform.position.x, transform.position.y, transform.position.z);
    const QVector3D position(ground.x(), ground.y() + 0.08F, ground.z());
    const float radius = k_ripe_field_radius;
    const float time = reduced_motion ? 0.0F : clock;

    submit_ground_disc(renderer, ground, radius, 0.07F + 0.07F * pulse, palette);
    renderer->healer_aura(position, palette.core, radius, intensity, time);
    renderer->healer_aura(
        position, palette.pale, radius * 0.7F, intensity * 0.7F, time);
    submit_ground_ring(renderer,
                       ground,
                       radius * 0.8F,
                       cycle * k_ring_seconds,
                       0.30F + 0.15F * pulse,
                       palette);
    if (reduced_motion) {
      continue;
    }
    for (int i = 0; i < k_ripe_glint_count; ++i) {
      const float phase = static_cast<float>(i) / k_ripe_glint_count;
      const float rise = std::fmod(clock * 0.35F + phase * 1.7F + offset, 1.0F);
      const float angle = phase * 2.0F * std::numbers::pi_v<float> + clock * 0.2F;
      const float orbit = radius * (0.35F + 0.5F * std::fmod(phase * 7.3F, 1.0F));
      const QVector3D outward(std::cos(angle), 0.0F, std::sin(angle));
      const QVector3D glint =
          position + outward * orbit + QVector3D(0.0F, 0.3F + 1.6F * rise, 0.0F);
      const float fade = std::sin(rise * std::numbers::pi_v<float>);
      renderer->metal_spark(glint,
                            i % 2 == 0 ? palette.pale : palette.core,
                            0.14F,
                            0.8F * fade * intensity,
                            std::fmod(clock + phase, k_spark_cycle_seconds),
                            QVector3D(0.0F, 1.0F, 0.0F));
    }
  }
}

} // namespace Render::GL
