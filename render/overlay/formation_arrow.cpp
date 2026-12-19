#include "render/overlay/formation_arrow.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/visuals/tactical_palette.h"
#include "render/frame/submitter.h"

namespace Render::GL {

namespace {
constexpr auto k_gold = Game::Visuals::overlay_color(Game::Visuals::k_command_gold);
constexpr auto k_amber = Game::Visuals::overlay_color(0xFFA85B);
constexpr auto k_coral = Game::Visuals::overlay_color(0xFF7767);
} // namespace

void render_formation_preview(ISubmitter& renderer,
                              const FormationPlacementInfo& placement) {
  const auto accent = placement.accent_color.value_or(k_gold);
  for (const auto& slot : placement.slot_markers) {
    GroundMarkerCmd marker;
    marker.center = slot.center;
    marker.outer_radius = std::max(slot.half_width, 0.05F);
    marker.half_depth = std::max(slot.half_depth, 0.05F);
    marker.facing_degrees = slot.facing;
    marker.shape = slot.blocked    ? GroundMarkerShape::Blocked
                   : slot.adjusted ? GroundMarkerShape::Adjusted
                                   : GroundMarkerShape::Slot;
    marker.color = slot.blocked    ? k_coral
                   : slot.adjusted ? k_amber
                                   : slot.tint.value_or(accent);
    marker.alpha = 0.94F;
    renderer.ground_marker(marker);
  }

  GroundMarkerCmd pointer;
  pointer.center = placement.position;
  pointer.alpha = 1.0F;
  if (!placement.valid) {
    // A rejected doctrine may have no footprints at all.
    if (placement.slot_markers.empty()) {
      pointer.shape = GroundMarkerShape::Blocked;
      pointer.color = k_coral;
      pointer.outer_radius = 1.0F;
      pointer.half_depth = 1.0F;
      renderer.ground_marker(pointer);
    }
    return;
  }

  // The tail stays on the fitted pivot. A long drag stretches only the shaft.
  const float yaw = placement.angle_degrees * std::numbers::pi_v<float> / 180.0F;
  pointer.shape = GroundMarkerShape::Facing;
  pointer.color = k_gold;
  pointer.facing_degrees = placement.angle_degrees;
  pointer.outer_radius = 0.78F;
  pointer.half_depth = std::max(2.4F, placement.aim_distance) * 0.5F;
  pointer.center += QVector3D(std::sin(yaw), 0.0F, std::cos(yaw)) * pointer.half_depth;
  renderer.ground_marker(pointer);
}

} // namespace Render::GL
