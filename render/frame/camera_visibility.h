#pragma once

#include <QVector3D>

namespace Render::GL {

class Camera;

// Frustum and distance tests against one frame's camera. Effects build one from
// the camera of the renderer drawing them, so a second renderer (the commander
// portrait, the arena) culls against its own view. Without a camera everything
// counts as visible.
class CameraVisibility {
public:
  explicit CameraVisibility(const Camera* camera) noexcept
      : m_camera(camera) {}

  [[nodiscard]] auto is_position_visible(float world_x,
                                         float world_y,
                                         float world_z,
                                         float radius = 1.0F) const -> bool;

  [[nodiscard]] auto is_position_visible(const QVector3D& position,
                                         float radius = 1.0F) const -> bool;

  // Whether any of a band shows that is this wide on both sides of a line.
  [[nodiscard]] auto is_band_visible(const QVector3D& start,
                                     const QVector3D& end,
                                     float radius) const -> bool;

  [[nodiscard]] auto
  is_entity_visible(float world_x, float world_z, float radius = 2.0F) const -> bool;

  [[nodiscard]] auto
  should_process_detailed_effects(float world_x,
                                  float world_y,
                                  float world_z,
                                  float max_detail_distance = 50.0F) const -> bool;

  [[nodiscard]] auto has_camera() const -> bool { return m_camera != nullptr; }

private:
  const Camera* m_camera{nullptr};
};

} // namespace Render::GL
