#include "render/overlay/formation_arrow.h"

#include <QMatrix4x4>
#include <QQuaternion>
#include <qvectornd.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "game/visuals/tactical_palette.h"
#include "render/frame/draw_resources.h"
#include "render/frame/frame_submitter.h"
#include "render/geom/primitives.h"
#include "render/geom/selection_disc.h"

namespace Render::GL {

namespace {
constexpr auto k_gold = Game::Visuals::overlay_color(Game::Visuals::k_command_gold);
constexpr auto k_ink = Game::Visuals::overlay_color(Game::Visuals::k_charcoal);
} // namespace

void render_formation_arrow(FrameSubmitter* renderer,
                            const DrawResources* resources,
                            const FormationPlacementInfo& placement) {
  if ((renderer == nullptr) || (resources == nullptr) || !placement.active) {
    return;
  }
  if (placement.fade_alpha <= 0.0F) {
    return;
  }

  Mesh* const arrow_mesh = get_orientation_arrow();
  if (arrow_mesh == nullptr) {
    return;
  }

  float const visual_angle_degrees = placement.angle_degrees + 180.0F;

  float const base_y = placement.position.y() + 0.12F;

  QVector3D const glow_color = placement.accent_color.value_or(k_gold);

  float const fa = std::clamp(placement.fade_alpha, 0.0F, 1.0F);

  QMatrix4x4 base_xform;
  base_xform.translate(placement.position.x(), base_y, placement.position.z());
  base_xform.rotate(visual_angle_degrees, 0.0F, 1.0F, 0.0F);

  if (Mesh* const glow_mesh = Render::Geom::SelectionDisc::get()) {
    QMatrix4x4 glow_xform;
    glow_xform.translate(placement.position.x(),
                         placement.position.y() + 0.035F,
                         placement.position.z());
    glow_xform.rotate(visual_angle_degrees, 0.0F, 1.0F, 0.0F);
    glow_xform.translate(0.0F, 0.0F, -0.78F);
    glow_xform.scale(0.58F, 1.0F, 1.10F);
    renderer->mesh(glow_mesh, glow_xform, glow_color, nullptr, 0.26F * fa);
  }

  constexpr float k_arrow_length = 1.56F;
  constexpr float k_aim_arrow_scale = 1.35F;
  float const aim = std::max(0.0F, placement.aim_distance);
  bool const aiming = aim > k_arrow_length;
  float const arrow_scale = aiming ? k_aim_arrow_scale : 1.0F;
  float const reach =
      aiming ? std::max(aim - k_arrow_length * arrow_scale, 0.0F) : 0.0F;

  if (aiming && reach > 0.0F) {
    if (Mesh* const beam_mesh = get_unit_cube()) {
      constexpr auto beam_color =
          Game::Visuals::overlay_color(Game::Visuals::k_parchment_light);
      QMatrix4x4 beam_xform = base_xform;
      beam_xform.translate(0.0F, 0.0F, -reach * 0.5F);
      beam_xform.scale(0.08F, 0.03F, reach * 0.5F);
      renderer->mesh(beam_mesh, beam_xform, beam_color, nullptr, 0.9F * fa);
    }
    if (Mesh* const pivot_mesh = Render::Geom::SelectionDisc::get()) {
      QMatrix4x4 pivot_xform;
      pivot_xform.translate(placement.position.x(),
                            placement.position.y() + 0.045F,
                            placement.position.z());
      pivot_xform.scale(0.42F, 1.0F, 0.42F);
      renderer->mesh(pivot_mesh, pivot_xform, k_gold, nullptr, 0.55F * fa);
    }
  }

  QMatrix4x4 arrow_xform = base_xform;
  arrow_xform.translate(0.0F, 0.0F, -reach);
  arrow_xform.scale(arrow_scale, 0.34F, arrow_scale);
  QMatrix4x4 outline = arrow_xform;
  outline.translate(0.0F, -0.07F, 0.04F);
  outline.scale(1.17F, 1.0F, 1.08F);
  renderer->mesh(arrow_mesh, outline, k_ink, nullptr, 0.90F * fa);
  renderer->mesh(arrow_mesh, arrow_xform, k_gold, nullptr, 0.98F * fa);
}

namespace {

// A bar lying on the ground from one point to the other.
void ground_bar(FrameSubmitter& renderer,
                Mesh* cube,
                const QVector3D& from,
                const QVector3D& to,
                float half_thickness,
                const QVector3D& color,
                float alpha) {
  QVector3D const along = to - from;
  QMatrix4x4 xform;
  xform.translate((from + to) * 0.5F + QVector3D(0.0F, 0.08F, 0.0F));
  xform.rotate(
      QQuaternion::rotationTo(QVector3D(0.0F, 0.0F, 1.0F), along.normalized()));
  xform.scale(half_thickness, 0.02F, along.length() * 0.5F + half_thickness);
  renderer.mesh(cube, xform, color, nullptr, alpha);
}

} // namespace

void render_formation_slot_preview(FrameSubmitter* renderer,
                                   const DrawResources* resources,
                                   const FormationPlacementInfo& placement) {
  Mesh* const cube = get_unit_cube();
  if (renderer == nullptr || resources == nullptr || cube == nullptr ||
      !placement.active || placement.fade_alpha <= 0.0F) {
    return;
  }

  float const fade = std::clamp(placement.fade_alpha, 0.0F, 1.0F);
  QVector3D const accent = placement.accent_color.value_or(k_gold);
  QVector3D const adjusted_color(1.00F, 0.46F, 0.11F);
  QVector3D const blocked_color(0.85F, 0.16F, 0.12F);
  constexpr float k_front_half_thickness = 0.16F;
  constexpr float k_side_half_thickness = 0.05F;

  for (const auto& marker : placement.slot_markers) {
    auto const& [front_left, front_right, rear_right, rear_left] = marker.corners;
    QVector3D const color = marker.blocked    ? blocked_color
                            : marker.adjusted ? adjusted_color
                                              : marker.tint.value_or(accent);
    ground_bar(*renderer,
               cube,
               front_left,
               front_right,
               k_front_half_thickness,
               color,
               0.95F * fade);
    for (auto const& [from, to] : {std::pair{front_right, rear_right},
                                   std::pair{rear_right, rear_left},
                                   std::pair{rear_left, front_left}}) {
      ground_bar(*renderer, cube, from, to, k_side_half_thickness, color, 0.6F * fade);
    }
  }
}

} // namespace Render::GL
