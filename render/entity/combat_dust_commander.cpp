#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/accessibility/motion_settings.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/map/render_visibility_rules.h"
#include "render/entity/blade_trail.h"
#include "render/entity/combat_dust_renderer_internal.h"
#include "render/frame/camera_visibility.h"
#include "render/frame/frame_submitter.h"

namespace Render::GL::combat_dust_detail {

namespace {

using Bursts = Engine::Core::CommanderSignaturePresentationComponent;

auto strike_accent(const Engine::Core::Entity& commander) -> QVector3D {
  auto const* unit = commander.get_component<Engine::Core::UnitComponent>();
  if (unit == nullptr) {
    return {1.0F, 0.78F, 0.32F};
  }
  switch (unit->nation_id) {
  case Game::Systems::NationID::RomanRepublic:
    return {1.0F, 0.80F, 0.30F};
  case Game::Systems::NationID::Carthage:
    return {0.86F, 0.46F, 1.0F};
  default:
    return {1.0F, 0.72F, 0.24F};
  }
}

void draw_trail(FrameSubmitter& renderer,
                const Engine::Core::Entity& commander,
                const QVector3D& accent) {
  auto const trail = blade_trail_of(commander);
  if (!trail) {
    return;
  }
  for (auto const& slice : *trail) {
    renderer.blade_trail(slice, accent);
  }
  if (Game::Accessibility::MotionSettings::reduced_motion()) {
    return;
  }
  // What stands near the blade catches a little of its light.
  auto const& newest = trail->back();
  Render::LocalLight glint;
  glint.position = newest.to_tip;
  glint.color = accent * 0.25F + QVector3D(0.48F, 0.50F, 0.52F);
  glint.radius = 1.7F;
  glint.intensity = 0.36F * newest.to_light;
  renderer.local_light(glint);
}

// It is thrown out from under his feet all round and hangs there a moment.
void draw_landing(FrameSubmitter& renderer,
                  const Bursts::Entry& entry,
                  const GroundDustAppearance& dust,
                  float animation_time) {
  constexpr int k_puffs = 5;
  float const progress = std::clamp(entry.progress(), 0.0F, 1.0F);
  float const fade = (1.0F - progress) * (1.0F - progress);
  float const out = 1.0F - fade;
  for (int puff = 0; puff < k_puffs; ++puff) {
    float const angle = 2.0F * std::numbers::pi_v<float> * static_cast<float>(puff) /
                        static_cast<float>(k_puffs);
    QVector3D const way(std::cos(angle), 0.0F, std::sin(angle));
    renderer.combat_dust(QVector3D(entry.x, entry.y + 0.08F, entry.z) +
                             (way * (0.16F + (0.42F * out)) * entry.intensity),
                         dust.color,
                         (0.22F + (0.34F * out)) * entry.intensity,
                         0.55F * fade * entry.intensity * dust.intensity_scale,
                         animation_time + (0.37F * static_cast<float>(puff)));
  }
}

void draw_burst(FrameSubmitter& renderer,
                const Bursts::Entry& entry,
                const QVector3D& accent,
                const GroundDustAppearance& dust,
                float animation_time) {
  float const progress = std::clamp(entry.progress(), 0.0F, 1.0F);
  float const fade = (1.0F - progress) * (1.0F - progress) * entry.intensity;
  if (fade <= 0.01F) {
    return;
  }

  QVector3D const contact(entry.x, entry.y, entry.z);
  QVector3D const forward(entry.dir_x, 0.0F, entry.dir_z);
  QVector3D const across(-entry.dir_z, 0.0F, entry.dir_x);
  auto spark_age = [&entry](float delay) {
    return entry.age - delay;
  };
  QVector3D const spark_tint = accent * 0.35F + QVector3D(0.65F, 0.62F, 0.55F);

  switch (entry.form) {
  case Engine::Core::CommanderSignatureForm::Thrust: {

    for (int step = 0; step < 2; ++step) {
      float const along = -0.10F + 0.20F * static_cast<float>(step);
      renderer.metal_spark(
          contact + forward * (along + progress * 0.22F) +
              QVector3D(0.0F, 0.05F * static_cast<float>(step % 2) - 0.03F, 0.0F),
          QVector3D(0.86F, 0.92F, 1.0F),
          0.10F * (0.8F + 0.2F * entry.intensity),
          1.65F * entry.intensity,
          spark_age(0.025F * static_cast<float>(step)),
          forward);
    }
    renderer.metal_spark(contact + forward * 0.06F,
                         QVector3D(1.0F, 0.95F, 0.82F),
                         0.13F,
                         2.2F * entry.intensity,
                         spark_age(0.0F),
                         forward);
    break;
  }
  case Engine::Core::CommanderSignatureForm::Cut: {

    for (int step = 0; step < 3; ++step) {
      float const offset = -0.32F + 0.32F * static_cast<float>(step);
      float const arc = 0.10F - 0.30F * offset * offset;
      renderer.metal_spark(contact + across * offset * (1.0F + progress * 0.4F) +
                               forward * arc + QVector3D(0.0F, 0.20F * offset, 0.0F),
                           spark_tint,
                           0.09F * (0.8F + 0.2F * entry.intensity),
                           1.55F * entry.intensity,
                           spark_age(0.035F * static_cast<float>(step)),
                           across);
    }
    renderer.combat_dust(QVector3D(entry.x, entry.y - 0.55F, entry.z),
                         QVector3D(0.52F, 0.44F, 0.34F),
                         0.65F + 0.45F * progress,
                         0.30F * fade,
                         animation_time);
    break;
  }
  case Engine::Core::CommanderSignatureForm::Sweep: {

    for (int step = 0; step < 4; ++step) {
      float const angle =
          (-0.75F + 0.50F * static_cast<float>(step)) * (1.0F + progress * 0.35F);
      QVector3D const ray = forward * std::cos(angle) + across * std::sin(angle);
      renderer.metal_spark(contact + ray * (0.25F + 0.30F * progress) +
                               QVector3D(0.0F, -0.15F, 0.0F),
                           spark_tint,
                           0.095F,
                           1.5F * entry.intensity,
                           spark_age(0.02F * static_cast<float>(step)),
                           ray);
    }
    renderer.combat_dust(QVector3D(entry.x, entry.y - 0.55F, entry.z),
                         QVector3D(0.50F, 0.43F, 0.34F),
                         0.85F + 0.65F * progress,
                         0.36F * fade,
                         animation_time);
    break;
  }
  case Engine::Core::CommanderSignatureForm::Slam: {

    for (int step = 0; step < 4; ++step) {
      float const angle = static_cast<float>(step) * 1.571F + progress * 0.6F;
      QVector3D const ray = forward * std::cos(angle) + across * std::sin(angle);
      renderer.metal_spark(contact + ray * 0.18F + QVector3D(0.0F, -0.35F, 0.0F),
                           QVector3D(1.0F, 0.90F, 0.70F),
                           0.115F,
                           1.9F * entry.intensity,
                           spark_age(0.02F * static_cast<float>(step)),
                           ray + QVector3D(0.0F, 0.35F, 0.0F));
    }
    renderer.stone_impact(QVector3D(entry.x, entry.y - 0.58F, entry.z),
                          QVector3D(0.55F, 0.47F, 0.36F),
                          0.78F * entry.intensity,
                          0.85F * entry.intensity,
                          entry.age);
    break;
  }
  case Engine::Core::CommanderSignatureForm::Shot: {

    renderer.metal_spark(
        contact, QVector3D(1.0F, 0.90F, 0.62F), 0.150F, 3.2F, spark_age(0.0F), forward);
    for (int step = -1; step <= 1; ++step) {
      float const spread = 0.14F * static_cast<float>(step);
      renderer.metal_spark(contact - forward * 0.16F + across * spread +
                               QVector3D(0.0F, 0.06F * spread, 0.0F),
                           QVector3D(0.95F, 0.80F, 0.48F),
                           0.090F,
                           1.9F,
                           spark_age(0.045F),
                           forward);
    }
    break;
  }
  case Engine::Core::CommanderSignatureForm::Landing:
    draw_landing(renderer, entry, dust, animation_time);
    return;
  }

  Render::LocalLight strike_light;
  strike_light.position = contact;
  strike_light.color = entry.form == Engine::Core::CommanderSignatureForm::Thrust
                           ? QVector3D(0.72F, 0.84F, 1.0F)
                           : accent * 0.55F + QVector3D(0.45F, 0.35F, 0.20F);
  strike_light.radius = 1.8F + 0.5F * entry.intensity;
  strike_light.intensity = 0.55F * fade;
  renderer.local_light(strike_light);
}

} // namespace

EffectSight::EffectSight(const FrameSubmitter& renderer)
    : m_camera(renderer.camera())
    , m_fog(renderer.world_view().has_visibility()
                ? renderer.world_view().visibility()->snapshot_ptr()
                : nullptr) {
}

auto EffectSight::reaches(float world_x, float world_z, float radius) const -> bool {
  return (m_fog == nullptr ||
          Game::Map::should_render_combat_effect(*m_fog, world_x, world_z)) &&
         m_camera.is_entity_visible(world_x, world_z, radius);
}

void render_commander_strikes(FrameSubmitter& renderer,
                              Engine::Core::World& world,
                              const EffectSight& sight,
                              const GroundDustAppearance& dust,
                              float animation_time) {
  for (auto [commander, data, transform] :
       world.entity_view<const Engine::Core::CommanderComponent,
                         const Engine::Core::TransformComponent>()) {
    QVector3D const accent = strike_accent(commander);
    if (sight.reaches(transform.position.x, transform.position.z)) {
      draw_trail(renderer, commander, accent);
    }

    auto const* bursts = commander.get_component<Bursts>();
    if (bursts == nullptr) {
      continue;
    }
    for (auto const& entry : bursts->entries) {
      if (sight.reaches(entry.x, entry.z)) {
        draw_burst(renderer, entry, accent, dust, animation_time);
      }
    }
  }
}

} // namespace Render::GL::combat_dust_detail
