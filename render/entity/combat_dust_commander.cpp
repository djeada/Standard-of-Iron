#include <algorithm>
#include <cmath>
#include <numbers>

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

// Steel going by too fast to be seen, with a breath of his side's colour in it so that
// he is told apart from high above.
auto streak_color(const Engine::Core::Entity& commander) -> QVector3D {
  constexpr QVector3D k_steel{0.86F, 0.89F, 0.93F};
  auto const* unit = commander.get_component<Engine::Core::UnitComponent>();
  bool const punic =
      unit != nullptr && unit->nation_id == Game::Systems::NationID::Carthage;
  QVector3D const side =
      punic ? QVector3D(0.86F, 0.46F, 1.0F) : QVector3D(1.0F, 0.78F, 0.30F);
  return (k_steel * 0.8F) + (side * 0.2F);
}

void draw_trail(FrameSubmitter& renderer, const Engine::Core::Entity& commander) {
  auto const trail = blade_trail_of(commander);
  if (!trail) {
    return;
  }
  auto const color = streak_color(commander);
  for (auto const& slice : *trail) {
    renderer.blade_trail(slice, color);
  }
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

// What a blow does to the man it strikes is drawn on him. This is the ground under him.
void draw_burst(FrameSubmitter& renderer,
                const Bursts::Entry& entry,
                const GroundDustAppearance& dust,
                float animation_time) {
  using Form = Engine::Core::CommanderSignatureForm;
  float const progress = std::clamp(entry.progress(), 0.0F, 1.0F);
  float const fade = (1.0F - progress) * (1.0F - progress) * entry.intensity;
  QVector3D const ground(entry.x, entry.y + 0.08F, entry.z);
  auto const scuff = [&](float radius, float spreads, float thick) {
    renderer.combat_dust(ground,
                         dust.color,
                         radius + (spreads * progress),
                         thick * fade * dust.intensity_scale,
                         animation_time);
  };
  switch (entry.form) {
  case Form::Thrust:
  case Form::Shot:
    return;
  case Form::Cut:
    scuff(0.42F, 0.34F, 0.26F);
    return;
  case Form::Sweep:
    scuff(0.85F, 0.65F, 0.34F);
    return;
  case Form::Slam:
    scuff(0.60F, 0.55F, 0.36F);
    renderer.stone_impact(QVector3D(entry.x, entry.y + 0.02F, entry.z),
                          dust.color,
                          0.70F * entry.intensity,
                          0.75F * entry.intensity,
                          entry.age);
    return;
  case Form::Landing:
    draw_landing(renderer, entry, dust, animation_time);
    return;
  }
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
    if (sight.reaches(transform.position.x, transform.position.z)) {
      draw_trail(renderer, commander);
    }

    auto const* bursts = commander.get_component<Bursts>();
    if (bursts == nullptr) {
      continue;
    }
    for (auto const& entry : bursts->entries) {
      if (sight.reaches(entry.x, entry.z)) {
        draw_burst(renderer, entry, dust, animation_time);
      }
    }
  }
}

} // namespace Render::GL::combat_dust_detail
