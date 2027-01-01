#pragma once

#include <QMatrix4x4>
#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "render/gl/ubo_bindings.h"

namespace Render::GL {

// Matches the std140 FrameData block. A light pass supplies its own matrix
// and no camera projection, so it cannot inherit perspective depth correction.
using FrameData = std::array<float, k_frame_data_bytes / sizeof(float)>;

struct CameraDepthFit {
  float near_plane;
  float far_plane;
  float scene_ceiling;
};

// Leave the lens and its clip planes alone. Above the highest casters,
// most of the ordinary perspective depth range is spent on empty air.
// Bound the steepest ray by the length of a corner ray at unit depth.
[[nodiscard]] inline auto aerial_depth_gain(const QMatrix4x4& projection,
                                            float eye_height,
                                            const CameraDepthFit& fit) -> float {
  if (eye_height <= fit.scene_ceiling || fit.near_plane <= 0.0F ||
      fit.far_plane <= fit.near_plane) {
    return 1.0F;
  }
  const float corner =
      std::hypot(1.0F, 1.0F / projection(0, 0), 1.0F / projection(1, 1));
  const float clear = (eye_height - fit.scene_ceiling) / corner;
  // The change of slope stays inside the first third of the clear space.
  return std::clamp(0.25F * clear / fit.near_plane, 1.0F, 96.0F);
}

[[nodiscard]] inline auto
pack_frame_data(const QMatrix4x4& view_proj,
                const QMatrix4x4* projection,
                const QVector3D& eye,
                const std::optional<QVector3D>& focus,
                std::optional<CameraDepthFit> fit = std::nullopt) -> FrameData {
  FrameData block{};
  std::copy_n(view_proj.constData(), 16, block.begin());
  if (projection == nullptr) {
    block[16] = 1.0F;
  } else if ((*projection)(3, 2) == -1.0F && (*projection)(3, 3) == 0.0F) {
    block[18] = -(*projection)(2, 2);
    block[19] = (*projection)(2, 3);
    if (fit) {
      const float gain = aerial_depth_gain(*projection, eye.y(), *fit);
      if (gain > 1.0F) {
        block[17] = gain;
        // The small coefficient of (clip.z - clip.w), computed directly
        // instead of subtracting one from a rounded projection entry.
        block[18] = -block[19] / fit->far_plane;
      }
    }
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
