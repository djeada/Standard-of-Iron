#include "render/overlay/target_focus_rings.h"

#include <algorithm>
#include <cmath>

#include "game/accessibility/team_identity.h"
#include "game/map/terrain_service.h"
#include "render/frame/frame_submitter.h"
#include "render/geom/mode_indicator.h"
#include "render/overlay/target_marker_glyph.h"

namespace Render::GL {

namespace {

const QVector3D k_hostile_lock_color(1.0F, 0.40F, 0.20F);
const QVector3D k_friendly_focus_color(1.0F, 0.84F, 0.32F);
const QVector3D k_neutral_focus_color(0.86F, 0.86F, 0.80F);
const QVector3D k_incoming_color(0.96F, 0.16F, 0.12F);

constexpr float k_lock_thickness = 0.16F;
constexpr float k_lock_alpha = 0.95F;
constexpr float k_lock_scale = 1.22F;
constexpr float k_incoming_thickness = 0.11F;
constexpr float k_incoming_alpha = 0.85F;
constexpr float k_incoming_scale = 1.10F;
constexpr float k_inspect_thickness = 0.14F;
constexpr float k_inspect_alpha = 0.90F;
constexpr float k_inspect_scale = 1.30F;
constexpr float k_ring_lift = 0.03F;

} // namespace

void render_target_focus_rings(FrameSubmitter* renderer,
                               const DrawResources* resources,
                               std::span<const TargetFocusVisual> visuals,
                               const TargetFocusStyle& style) {
  if ((renderer == nullptr) || (resources == nullptr) || visuals.empty()) {
    return;
  }

  const Camera* camera = renderer->camera();
  const auto basis = TargetMarker::basis_for(camera);
  const auto& terrain = renderer->world_view().terrain_or_empty();
  float const time = renderer->get_animation_time();
  float const pulse =
      style.reduced_motion ? 1.0F : 0.90F + 0.10F * std::sin(time * 5.2F);
  float const chevron_spin = style.reduced_motion ? 0.0F : std::fmod(time * 0.9F, 1.0F);

  for (const auto& visual : visuals) {
    QVector3D const grounded = terrain.resolve_surface_world_position(
        visual.position.x(), visual.position.z(), 0.0F, visual.position.y());
    GroundMarkerCmd ring;
    ring.center = QVector3D(grounded.x(), grounded.y() + k_ring_lift, grounded.z());

    switch (visual.role) {
    case TargetFocusVisualRole::Inspected: {
      QVector3D const color = visual.hostile       ? k_hostile_lock_color
                              : visual.is_building ? k_friendly_focus_color
                                                   : k_neutral_focus_color;
      ring.outer_radius = visual.radius * k_inspect_scale;
      ring.thickness = k_inspect_thickness;
      ring.color = color;
      ring.alpha = k_inspect_alpha;
      ring.pattern = Game::Accessibility::TeamPattern::Solid;
      ring.focused = true;
      renderer->ground_marker(ring);
      break;
    }
    case TargetFocusVisualRole::LockedTarget: {
      ring.outer_radius = visual.radius * k_lock_scale * pulse;
      ring.thickness = k_lock_thickness;
      ring.color = visual.hostile ? k_hostile_lock_color : k_neutral_focus_color;
      ring.alpha = k_lock_alpha;
      ring.pattern = Game::Accessibility::TeamPattern::Solid;
      ring.focused = true;
      renderer->ground_marker(ring);

      TargetMarker::draw_glyph(renderer,
                               basis,
                               grounded,
                               visual.radius,
                               Render::Geom::IndicatorKind::Attack,
                               ring.color);
      break;
    }
    case TargetFocusVisualRole::IncomingAttacker: {
      ring.outer_radius = visual.radius * k_incoming_scale;
      ring.thickness = k_incoming_thickness;
      ring.color = k_incoming_color;
      ring.alpha = k_incoming_alpha;
      ring.pattern = Game::Accessibility::TeamPattern::Chevron;
      ring.phase = chevron_spin;
      ring.focused = false;
      renderer->ground_marker(ring);
      break;
    }
    }
  }
}

} // namespace Render::GL
