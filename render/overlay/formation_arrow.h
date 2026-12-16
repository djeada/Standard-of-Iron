#pragma once

#include <QVector3D>

#include <array>
#include <optional>
#include <vector>

namespace Render::GL {
class FrameSubmitter;
class DrawResources;
} // namespace Render::GL

namespace Render::GL {

// The ground one company will stand on: its corners run from the front left
// around to the rear left, each at the height of the ground there.
struct FormationSlotMarker {
  std::array<QVector3D, 4> corners;
  std::optional<QVector3D> tint;
  bool blocked = false;
  bool adjusted = false;
};

struct FormationPlacementInfo {
  QVector3D position;
  float angle_degrees = 0.0F;
  bool active = false;

  float aim_distance = 0.0F;

  float fade_alpha = 1.0F;

  std::optional<QVector3D> accent_color;
  std::vector<FormationSlotMarker> slot_markers;
};

void render_formation_arrow(FrameSubmitter* renderer,
                            const DrawResources* resources,
                            const FormationPlacementInfo& placement);

void render_formation_slot_preview(FrameSubmitter* renderer,
                                   const DrawResources* resources,
                                   const FormationPlacementInfo& placement);

} // namespace Render::GL
