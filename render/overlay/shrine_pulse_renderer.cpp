#include "render/overlay/shrine_pulse_renderer.h"

#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "game/map/render_visibility_rules.h"
#include "game/map/visibility_service.h"
#include "render/frame/camera_visibility.h"
#include "render/frame/draw_commands.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/local_lighting.h"
#include "render/ground/building_ground.h"

namespace Render::GL {
namespace {

void submit_wave_ring(FrameSubmitter* renderer,
                      const QVector3D& center,
                      float radius,
                      float thickness,
                      const QVector3D& color,
                      float alpha,
                      float phase) {
  GroundMarkerCmd ring;
  ring.center = center + QVector3D(0.0F, 0.06F, 0.0F);
  ring.outer_radius = radius;
  ring.thickness = thickness;
  ring.color = color;
  ring.alpha = alpha;
  ring.phase = phase;
  ring.focused = true;
  renderer->ground_marker(ring);
}

} // namespace

void render_shrine_pulses(FrameSubmitter* renderer, bool reduced_effects) {
  if (renderer == nullptr) {
    return;
  }
  const auto& pulses = renderer->building_ground().shrine_pulses;
  if (pulses.empty()) {
    return;
  }

  const CameraVisibility camera_visibility{renderer->camera()};
  const auto& world = renderer->world_view();
  const auto fog =
      world.has_visibility() ? world.visibility()->snapshot_ptr() : nullptr;
  const float anim_time = renderer->get_animation_time();

  for (const auto& pulse : pulses) {
    if (fog != nullptr &&
        !Game::Map::should_render_combat_effect(*fog, pulse.x, pulse.z)) {
      continue;
    }
    const QVector3D center(pulse.x, pulse.y, pulse.z);
    if (!camera_visibility.is_position_visible(center, pulse.radius + 4.0F)) {
      continue;
    }

    const float t = std::clamp(pulse.progress, 0.0F, 1.0F);
    const float fade = std::sin(t * 3.14159265F);
    const float wave_r = std::max(0.8F, t * pulse.radius);

    if (pulse.purifying) {
      const QVector3D primary_color(0.56F, 0.96F, 0.68F);
      const QVector3D secondary_color(0.98F, 0.88F, 0.46F);
      submit_wave_ring(renderer,
                       center,
                       wave_r,
                       0.28F + 0.18F * (1.0F - t),
                       primary_color,
                       0.85F * fade,
                       anim_time);
      if (wave_r > 2.2F) {
        submit_wave_ring(renderer,
                         center,
                         wave_r * 0.72F,
                         0.18F,
                         secondary_color,
                         0.62F * fade,
                         anim_time * 1.3F);
      }
      renderer->healer_aura(
          center, primary_color, 2.4F + 2.8F * (1.0F - t), 1.35F * fade, anim_time);

      if (!reduced_effects) {
        constexpr int k_motes = 6;
        for (int i = 0; i < k_motes; ++i) {
          const float angle =
              (6.2831853F * static_cast<float>(i)) / static_cast<float>(k_motes) +
              t * 1.8F;
          const QVector3D mote_pos(pulse.x + std::cos(angle) * wave_r * 0.85F,
                                   pulse.y + 0.35F + t * 1.6F,
                                   pulse.z + std::sin(angle) * wave_r * 0.85F);
          renderer->metal_spark(mote_pos,
                                secondary_color,
                                0.55F,
                                0.90F * fade,
                                anim_time + static_cast<float>(i) * 0.37F,
                                QVector3D(0.0F, 1.0F, 0.0F));
        }
      }

      Render::LocalLight light;
      light.position = center + QVector3D(0.0F, 1.8F, 0.0F);
      light.color = QVector3D(0.66F, 0.98F, 0.72F);
      light.radius = std::max(6.0F, wave_r + 3.0F);
      light.intensity = 2.6F * fade;
      renderer->local_light(light);
    } else {
      const QVector3D dark_violet(0.48F, 0.30F, 0.68F);
      const QVector3D bone_ash(0.56F, 0.60F, 0.68F);
      submit_wave_ring(renderer,
                       center,
                       wave_r,
                       0.30F + 0.16F * (1.0F - t),
                       dark_violet,
                       0.88F * fade,
                       anim_time);
      if (wave_r > 2.0F) {
        submit_wave_ring(renderer,
                         center,
                         wave_r * 0.62F,
                         0.18F,
                         bone_ash,
                         0.55F * fade,
                         anim_time * 0.9F);
      }
      renderer->healer_aura(
          center, dark_violet, 2.8F + 2.4F * t, 1.25F * fade, anim_time);
      if (!reduced_effects) {
        renderer->combat_dust(center,
                              QVector3D(0.24F, 0.22F, 0.28F),
                              3.2F + 2.5F * t,
                              1.10F * fade,
                              anim_time);
      }

      Render::LocalLight light;
      light.position = center + QVector3D(0.0F, 1.6F, 0.0F);
      light.color = QVector3D(0.52F, 0.34F, 0.78F);
      light.radius = std::max(6.0F, wave_r + 2.5F);
      light.intensity = 2.4F * fade;
      renderer->local_light(light);
    }
  }
}

} // namespace Render::GL
