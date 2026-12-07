#include "render/overlay/lantern_renderer.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <vector>

#include "game/core/component_commander.h"
#include "game/core/component_core.h"
#include "game/core/world.h"
#include "game/map/render_visibility_rules.h"
#include "game/map/visibility_service.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/local_lighting.h"

namespace Render::GL {

namespace {

const QVector3D k_lantern_color(1.00F, 0.66F, 0.34F);
const QVector3D k_priest_soul_light(0.32F, 0.94F, 0.72F);
const QVector3D k_priest_soul_flame(0.30F, 1.00F, 0.72F);
constexpr float k_lantern_height = 2.3F;
constexpr float k_commander_radius = 13.5F;
constexpr float k_commander_intensity = 0.55F;
constexpr float k_squad_radius = 6.8F;
constexpr float k_squad_intensity = 0.36F;
constexpr float k_priest_radius = 6.2F;
constexpr float k_priest_intensity = 0.40F;
constexpr float k_priest_flame_height = 1.85F;
constexpr float k_shared_priest_distance = 8.0F;
// Squads this close to a light that is already burning add none of their own,
// so a company marching together is lit once and not seven times over.
constexpr float k_shared_light_distance = 12.0F;
constexpr float k_gloom_threshold = 0.01F;

} // namespace

void render_lanterns(FrameSubmitter* renderer,
                     Engine::Core::World& world,
                     int local_owner_id) {
  if (renderer == nullptr ||
      renderer->environment_lighting().gloom <= k_gloom_threshold) {
    return;
  }
  const float time = renderer->get_animation_time();
  std::vector<QVector3D> burning;
  const auto carry = [&](Engine::Core::EntityID id,
                         const QVector3D& at,
                         float radius,
                         float intensity) {
    const float phase = static_cast<float>(id % 97U) * 0.61F;
    const float flicker = 0.93F + 0.05F * std::sin(time * 6.3F + phase) +
                          0.02F * std::sin(time * 13.7F + phase * 1.9F);
    Render::LocalLight light;
    light.position = at + QVector3D(0.0F, k_lantern_height, 0.0F);
    light.color = k_lantern_color;
    light.radius = radius;
    light.intensity = intensity * flicker;
    renderer->local_light(light);
    burning.push_back(at);
  };

  for (auto [id, commander, unit, transform] :
       world.view<const Engine::Core::CommanderComponent,
                  const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent>()) {
    (void)commander;
    if (unit.owner_id == local_owner_id && unit.health > 0) {
      carry(id,
            {transform.position.x, transform.position.y, transform.position.z},
            k_commander_radius,
            k_commander_intensity);
    }
  }
  for (auto [id, unit, transform] :
       world.view<const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent>()) {
    if (unit.owner_id != local_owner_id || unit.health <= 0 ||
        Game::Units::is_building_spawn(unit.spawn_type)) {
      continue;
    }
    const QVector3D at(
        transform.position.x, transform.position.y, transform.position.z);
    const bool already_lit =
        std::any_of(burning.begin(), burning.end(), [&at](const QVector3D& other) {
          return (other - at).lengthSquared() <
                 k_shared_light_distance * k_shared_light_distance;
        });
    if (!already_lit) {
      carry(id, at, k_squad_radius, k_squad_intensity);
    }
  }

  const auto& world_view = renderer->world_view();
  const auto fog =
      world_view.has_visibility() ? world_view.visibility()->snapshot_ptr() : nullptr;
  std::vector<QVector3D> priest_lights;
  for (auto [id, unit, transform] :
       world.view<const Engine::Core::UnitComponent,
                  const Engine::Core::TransformComponent>()) {
    if (unit.health <= 0 || unit.spawn_type != Game::Units::SpawnType::GravePriest) {
      continue;
    }
    if (fog != nullptr && !Game::Map::should_render_combat_effect(
                              *fog, transform.position.x, transform.position.z)) {
      continue;
    }
    const QVector3D at(
        transform.position.x, transform.position.y, transform.position.z);
    const float phase = static_cast<float>(id % 89U) * 0.73F;
    const float flicker = 0.88F + 0.08F * std::sin(time * 5.1F + phase) +
                          0.04F * std::sin(time * 11.3F + phase * 1.6F);
    renderer->burning_flame(at + QVector3D(0.0F, k_priest_flame_height, 0.0F),
                            k_priest_soul_flame,
                            0.11F,
                            0.80F * flicker,
                            time + phase);
    const bool already_lit = std::any_of(
        priest_lights.begin(), priest_lights.end(), [&at](const QVector3D& other) {
          return (other - at).lengthSquared() <
                 k_shared_priest_distance * k_shared_priest_distance;
        });
    if (!already_lit) {
      Render::LocalLight soul;
      soul.position = at + QVector3D(0.0F, k_lantern_height, 0.0F);
      soul.color = k_priest_soul_light;
      soul.radius = k_priest_radius;
      soul.intensity = k_priest_intensity * flicker;
      renderer->local_light(soul);
      priest_lights.push_back(at);
    }
  }
}

} // namespace Render::GL
