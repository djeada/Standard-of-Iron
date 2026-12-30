#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <optional>

#include "render/gl/ubo_bindings.h"

namespace Render::GL {

// Matches the std140 FrameData block. A light pass supplies its own matrix
// and no camera projection, so it cannot inherit perspective depth correction.
using FrameData = std::array<float, k_frame_data_bytes / sizeof(float)>;

[[nodiscard]] inline auto
pack_frame_data(const QMatrix4x4& view_proj,
                const QMatrix4x4* projection,
                const QVector3D& eye,
                const std::optional<QVector3D>& focus) -> FrameData {
  FrameData block{};
  std::copy_n(view_proj.constData(), 16, block.begin());
  if (projection == nullptr) {
    block[16] = 1.0F;
  } else if ((*projection)(3, 2) == -1.0F && (*projection)(3, 3) == 0.0F) {
    block[18] = -(*projection)(2, 2);
    block[19] = (*projection)(2, 3);
  }
  block[20] = eye.x();
  block[21] = eye.y();
  block[22] = eye.z();
  if (focus) {
    block[24] = focus->x();
    block[25] = focus->y();
    block[26] = focus->z();
    block[27] = 1.0F;
  }
  return block;
}

} // namespace Render::GL
