#include "render/frame/camera_visibility.h"

#include <algorithm>
#include <cmath>

#include "scene/camera.h"

namespace Render::GL {

auto CameraVisibility::is_position_visible(float world_x,
                                           float world_y,
                                           float world_z,
                                           float radius) const -> bool {
  if (m_camera == nullptr) {
    return true;
  }
  return m_camera->is_in_frustum(QVector3D(world_x, world_y, world_z), radius);
}

auto CameraVisibility::is_position_visible(const QVector3D& position,
                                           float radius) const -> bool {
  return is_position_visible(position.x(), position.y(), position.z(), radius);
}

auto CameraVisibility::is_band_visible(const QVector3D& start,
                                       const QVector3D& end,
                                       float radius) const -> bool {
  // Balls as far apart as they are wide, each large enough to fill the gap to the next.
  const float width = std::max(radius, 0.1F);
  const int steps =
      std::max(static_cast<int>(std::ceil((end - start).length() / width)), 1);
  for (int i = 0; i <= steps; ++i) {
    const float share = static_cast<float>(i) / static_cast<float>(steps);
    if (is_position_visible(start + (end - start) * share, 1.2F * width)) {
      return true;
    }
  }
  return false;
}

auto CameraVisibility::is_entity_visible(float world_x,
                                         float world_z,
                                         float radius) const -> bool {
  constexpr float k_default_entity_height = 0.5F;
  return is_position_visible(world_x, k_default_entity_height, world_z, radius);
}

namespace {
constexpr float k_detail_effects_frustum_radius = 2.0F;
}

auto CameraVisibility::should_process_detailed_effects(float world_x,
                                                       float world_y,
                                                       float world_z,
                                                       float max_detail_distance) const
    -> bool {
  if (m_camera == nullptr) {
    return true;
  }

  if (!m_camera->is_in_frustum(QVector3D(world_x, world_y, world_z),
                               k_detail_effects_frustum_radius)) {
    return false;
  }

  QVector3D const cam_pos = m_camera->get_position();
  float const dx = world_x - cam_pos.x();
  float const dy = world_y - cam_pos.y();
  float const dz = world_z - cam_pos.z();
  float const dist_sq = dx * dx + dy * dy + dz * dz;
  return dist_sq <= max_detail_distance * max_detail_distance;
}

} // namespace Render::GL
