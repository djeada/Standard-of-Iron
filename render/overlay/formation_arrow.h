#pragma once

#include <QVector3D>

#include <optional>
#include <vector>

namespace Render::GL {
class ISubmitter;

struct FormationSlotMarker {
  QVector3D center;
  float half_width = 0.0F;
  float half_depth = 0.0F;
  float facing = 0.0F;
  std::optional<QVector3D> tint;
  bool blocked = false;
  bool adjusted = false;
};

struct FormationPlacementInfo {
  QVector3D position;
  float angle_degrees = 0.0F;
  bool valid = false;
  float aim_distance = 0.0F;
  std::optional<QVector3D> accent_color;
  std::vector<FormationSlotMarker> slot_markers;
};

void render_formation_preview(ISubmitter& renderer,
                              const FormationPlacementInfo& placement);

} // namespace Render::GL
