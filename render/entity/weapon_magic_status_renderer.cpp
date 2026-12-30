#include "render/entity/weapon_magic_status_renderer.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

#include "game/accessibility/motion_settings.h"
#include "game/core/component.h"
#include "game/core/world.h"
#include "game/map/render_visibility_rules.h"
#include "render/entity/selection_ring_layout.h"
#include "render/frame/camera_visibility.h"
#include "render/frame/draw_commands.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/local_lighting.h"

namespace Render::GL {
namespace {

constexpr float k_visibility_radius = 3.0F;
constexpr float k_min_body_scale = 1.0F;
constexpr float k_turn = 2.0F * std::numbers::pi_v<float>;
const QVector3D k_venom(0.45F, 0.95F, 0.25F);
const QVector3D k_frost(0.62F, 0.88F, 1.0F);
const QVector3D k_hemp(0.64F, 0.52F, 0.31F);
const QVector3D k_scuffed(0.58F, 0.50F, 0.38F);

enum class Affliction {
  Venom,
  Frost
};

// A noose round the feet of every man, and the dust he kicks up in it.
void draw_cords(FrameSubmitter& renderer,
                Engine::Core::World& world,
                Engine::Core::EntityID company,
                const Engine::Core::TransformComponent& transform,
                const Engine::Core::ChilledStatusComponent& hold,
                float time) {
  float const fade = std::clamp(hold.remaining_duration / 0.5F, 0.0F, 1.0F);
  std::span<const Engine::Core::FormationSoldierPresentation> soldiers;
  if (auto const* ranks =
          world.try_get<Engine::Core::FormationPresentationComponent>(company)) {
    soldiers = ranks->soldiers;
  }
  auto const root =
      Render::Entity::resolve_formation_root(world.get_entity(company), transform);
  auto const men = build_selection_ring_layout({.soldiers = soldiers,
                                                .ring_size = 0.24F,
                                                .position = root.position,
                                                .yaw_degrees = root.yaw});
  for (std::size_t index = 0; index < men.size(); ++index) {
    auto const& man = men[index];
    QVector3D const feet(
        man.world_x, transform.position.y + man.elevation, man.world_z);
    GroundMarkerCmd noose;
    noose.center = feet + QVector3D(0.0F, 0.07F, 0.0F);
    noose.outer_radius = man.ring_size;
    noose.thickness = 0.055F;
    noose.color = k_hemp;
    noose.alpha = 0.95F * fade;
    renderer.ground_marker(noose);
    if (index % 4 == 0) {
      renderer.combat_dust(feet,
                           k_scuffed,
                           0.24F,
                           0.5F * fade,
                           time + (0.61F * static_cast<float>(index)));
    }
  }
}

} // namespace

void render_weapon_magic_statuses(FrameSubmitter* renderer,
                                  Engine::Core::World* world) {
  if (renderer == nullptr || world == nullptr) {
    return;
  }
  const bool reduced = Game::Accessibility::MotionSettings::reduced_motion();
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
  auto draw = [&](Engine::Core::EntityID id,
                  const Engine::Core::TransformComponent& transform,
                  const auto& status,
                  Affliction kind) {
    if (status.remaining_duration <= 0.0F || !shown(id, transform)) {
      return;
    }
    const float life = status.remaining_duration / std::max(0.05F, status.duration);
    const float fade = std::clamp(life / 0.2F, 0.0F, 1.0F);
    const float size =
        std::max(k_min_body_scale, std::max(transform.scale.x, transform.scale.z));
    const auto& pos = transform.position;
    const QVector3D center(pos.x, pos.y, pos.z);
    const QVector3D up(0.0F, 1.0F, 0.0F);
    // Keep the effect anchored when the unit turns, and stagger nearby units.
    const float seed = static_cast<float>(id % 127U) * 0.37F;
    const bool frost = kind == Affliction::Frost;
    if (frost) {
      // Rime spreads out from the feet, then the facets glint in place.
      const float elapsed = status.duration - status.remaining_duration;
      const float spread = reduced ? 1.0F : std::clamp(elapsed * 4.0F, 0.0F, 1.0F);
      GroundMarkerCmd rime;
      rime.center = center + up * 0.05F;
      rime.outer_radius = (0.33F + 0.22F * spread) * size;
      rime.thickness = rime.outer_radius;
      rime.color = k_frost;
      rime.alpha = 0.22F * fade;
      renderer->ground_marker(rime);
      for (int glint = 0; glint < 4; ++glint) {
        const float angle = seed + static_cast<float>(glint) * k_turn * 0.25F;
        const QVector3D radial(std::sin(angle), 0.0F, std::cos(angle));
        const float height = glint % 2 == 0 ? 0.12F : 0.23F;
        const float shimmer = reduced ? 0.0F : std::sin(time * 4.0F + angle);
        const QVector3D at =
            center + radial * (0.6F * rime.outer_radius) + up * (height * size);
        renderer->metal_spark(at,
                              k_frost,
                              0.10F * size,
                              0.9F * fade,
                              0.065F + 0.025F * shimmer,
                              radial + up * 0.4F);
      }
    } else {
      // Vapour rises in three staggered curls. Fade each one before it resets.
      for (int mote = 0; mote < 3; ++mote) {
        const float offset = (static_cast<float>(mote) + 0.5F) / 3.0F;
        const float phase = time * 0.85F + seed + offset;
        const float rise = reduced ? offset : phase - std::floor(phase);
        const float angle = seed + offset * k_turn + rise * 1.35F;
        const QVector3D radial(std::sin(angle), 0.0F, std::cos(angle));
        const QVector3D offset_xz = radial * (0.20F + 0.07F * rise);
        const QVector3D offset_y = up * (0.26F + 0.76F * rise);
        const float envelope = 4.0F * rise * (1.0F - rise);
        renderer->metal_spark(center + (offset_xz + offset_y) * size,
                              k_venom,
                              0.12F * size,
                              0.8F * fade * envelope,
                              0.035F + 0.06F * rise,
                              up);
      }
    }
    Render::LocalLight light;
    light.position = center + up * (frost ? 0.5F : 0.6F);
    light.color = frost ? k_frost : k_venom;
    light.radius = (frost ? 1.5F : 1.6F) + 0.4F * size;
    light.intensity = (frost ? 0.28F : 0.32F) * fade;
    renderer->local_light(light);
  };

  for (auto [id, poisoned, transform] :
       world->view<const Engine::Core::PoisonedStatusComponent,
                   const Engine::Core::TransformComponent>()) {
    draw(id, transform, poisoned, Affliction::Venom);
  }
  for (auto [id, chilled, transform] :
       world->view<const Engine::Core::ChilledStatusComponent,
                   const Engine::Core::TransformComponent>()) {
    if (!chilled.snared) {
      draw(id, transform, chilled, Affliction::Frost);
    } else if (chilled.remaining_duration > 0.0F && shown(id, transform)) {
      draw_cords(*renderer, *world, id, transform, chilled, reduced ? 0.0F : time);
    }
  }
}

} // namespace Render::GL
