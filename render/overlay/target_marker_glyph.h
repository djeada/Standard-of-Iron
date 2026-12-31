#pragma once

#include <QVector3D>

#include "render/frame/frame_submitter.h"
#include "render/geom/indicator_billboard.h"
#include "render/geom/mode_indicator.h"
#include "scene/camera.h"

namespace Render::GL::TargetMarker {

[[nodiscard]] inline auto basis_for(const Camera* camera) -> Geom::BillboardBasis {
  return camera ? Geom::indicator_billboard(camera->get_view_matrix())
                : Geom::BillboardBasis{};
}

inline void draw_glyph(FrameSubmitter* renderer,
                       const Geom::BillboardBasis& basis,
                       const QVector3D& ground_position,
                       float radius,
                       Geom::IndicatorKind kind,
                       const QVector3D& color) {
  if (Geom::indicator_has_glyph(kind)) {
    renderer->mode_indicator(Geom::indicator_model(basis, ground_position, radius),
                             static_cast<int>(kind),
                             color,
                             Geom::k_indicator_alpha);
  }
}

} // namespace Render::GL::TargetMarker
