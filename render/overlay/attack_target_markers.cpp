#include "render/overlay/attack_target_markers.h"

#include "game/accessibility/team_identity.h"
#include "game/map/terrain_service.h"
#include "render/frame/frame_submitter.h"
#include "render/geom/mode_indicator.h"
#include "render/overlay/target_marker_glyph.h"

namespace Render::GL {

namespace {

constexpr float k_hostile_alpha = 0.14F;
constexpr float k_hovered_alpha = 0.9F;
constexpr float k_hostile_thickness = 0.07F;
constexpr float k_hovered_thickness = 0.16F;
constexpr float k_hovered_ring_scale = 1.18F;

const QVector3D k_hostile_color(0.86F, 0.22F, 0.16F);
const QVector3D k_hovered_color(1.0F, 0.42F, 0.28F);
const QVector3D k_blocked_color(0.62F, 0.63F, 0.68F);

} // namespace

void render_attack_target_markers(FrameSubmitter* renderer,
                                  const DrawResources* resources,
                                  std::span<const AttackTargetMarkerVisual> markers) {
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
    ring.thickness = marker.hovered ? k_hovered_thickness : k_hostile_thickness;
    ring.focused = marker.hovered;

    if (!marker.hovered) {
      ring.color = k_hostile_color;
      ring.alpha = k_hostile_alpha;
      ring.pattern = Game::Accessibility::TeamPattern::Solid;
      renderer->ground_marker(ring);
      continue;
    }

    ring.color = marker.attackable ? k_hovered_color : k_blocked_color;
    ring.alpha = k_hovered_alpha;
    ring.pattern = marker.attackable ? Game::Accessibility::TeamPattern::DoubleRing
                                     : Game::Accessibility::TeamPattern::Dashed;
    renderer->ground_marker(ring);

    QVector3D const grounded = terrain_service.resolve_surface_world_position(
        marker.position.x(), marker.position.z(), 0.0F, marker.position.y());
    const auto action = marker.attackable ? Render::Geom::IndicatorKind::Attack
                                          : Render::Geom::IndicatorKind::Blocked;
    TargetMarker::draw_glyph(
        renderer, basis, grounded, marker.radius, action, ring.color);
  }
}

} // namespace Render::GL
