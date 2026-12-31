#include "render/overlay/interaction_target_markers.h"

#include <algorithm>
#include <cmath>

#include "game/accessibility/team_identity.h"
#include "game/map/terrain_service.h"
#include "render/frame/frame_submitter.h"
#include "render/frame/local_lighting.h"
#include "render/geom/mode_indicator.h"
#include "render/overlay/target_marker_glyph.h"

namespace Render::GL {

namespace {

constexpr float k_idle_alpha = 0.7F;
constexpr float k_hovered_alpha = 1.0F;
constexpr float k_idle_thickness = 0.14F;
constexpr float k_hovered_thickness = 0.26F;
constexpr float k_hovered_ring_scale = 1.45F;

constexpr QVector3D k_glow_gold{1.0F, 0.78F, 0.30F};
constexpr QVector3D k_glow_pale_gold{1.0F, 0.94F, 0.72F};
constexpr float k_glow_intensity = 0.62F;
constexpr float k_glow_pulse = 0.14F;
constexpr float k_glow_pulse_rate = 3.2F;

void draw_hover_glow(FrameSubmitter* renderer,
                     const QVector3D& ground_position,
                     float radius,
                     bool reduced_motion) {
  float const time = reduced_motion ? 0.0F : renderer->get_animation_time();
  float const intensity =
      reduced_motion
          ? k_glow_intensity
          : k_glow_intensity + k_glow_pulse * std::sin(time * k_glow_pulse_rate);
  QVector3D const position(
      ground_position.x(), ground_position.y() + 0.08F, ground_position.z());

  renderer->healer_aura(position, k_glow_gold, radius, intensity, time);
  renderer->healer_aura(
      position, k_glow_pale_gold, radius * 0.78F, intensity * 0.9F, time);
  renderer->healer_aura(
      position, k_glow_pale_gold, radius * 0.52F, intensity * 0.8F, time);

  Render::LocalLight glow;
  glow.position = ground_position + QVector3D(0.0F, radius * 0.75F, 0.0F);
  glow.color = k_glow_gold;
  glow.radius = std::clamp(radius * 2.6F, 4.0F, 9.0F);
  glow.intensity = 0.5F * intensity;
  renderer->local_light(glow);
}

} // namespace

void render_interaction_target_markers(
    FrameSubmitter* renderer,
    const DrawResources* resources,
    std::span<const InteractionTargetMarkerVisual> markers,
    bool reduced_motion) {
  if ((renderer == nullptr) || (resources == nullptr) || markers.empty()) {
    return;
  }

  const Camera* camera = renderer->camera();
  const auto basis = TargetMarker::basis_for(camera);

  const auto& terrain_service = renderer->world_view().terrain_or_empty();
  for (const auto& marker : markers) {
    GroundMarkerCmd ring;
    ring.center =
        QVector3D(marker.position.x(), marker.position.y(), marker.position.z());
    ring.outer_radius =
        marker.hovered ? marker.radius * k_hovered_ring_scale : marker.radius;
    ring.thickness = marker.hovered ? k_hovered_thickness : k_idle_thickness;
    ring.focused = marker.hovered;
    ring.color = Render::Geom::indicator_base_color(marker.action);
    ring.alpha = marker.hovered ? k_hovered_alpha : k_idle_alpha;
    ring.pattern = marker.hovered ? Game::Accessibility::TeamPattern::DoubleRing
                                  : Game::Accessibility::TeamPattern::Solid;
    renderer->ground_marker(ring);

    if (!marker.hovered) {
      continue;
    }

    QVector3D const grounded = terrain_service.resolve_surface_world_position(
        marker.position.x(), marker.position.z(), 0.0F, marker.position.y());
    draw_hover_glow(renderer, grounded, marker.radius, reduced_motion);
    TargetMarker::draw_glyph(
        renderer, basis, grounded, marker.radius, marker.action, ring.color);
  }
}

} // namespace Render::GL
