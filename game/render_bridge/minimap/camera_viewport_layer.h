#pragma once

#include <QImage>
#include <QPointF>
#include <QRect>

#include <array>

namespace Game::Map::Minimap {

// The ground the camera sees, in map cells: near left, far left, far right, near
// right.
using ViewCorners = std::array<QPointF, 4>;

class CameraViewportLayer {
public:
  CameraViewportLayer() = default;

  void init(int width, int height, float world_width, float world_height);

  [[nodiscard]] auto is_initialized() const -> bool { return !m_image.isNull(); }

  void update(const ViewCorners& corners);

  [[nodiscard]] auto get_image() const -> const QImage& { return m_image; }

  [[nodiscard]] auto content_rect() const -> const QRect& { return m_content_rect; }

private:
  QImage m_image;
  QRect m_content_rect;
  float m_unit = 1.0F;
  float m_scale_x = 1.0F;
  float m_scale_y = 1.0F;
  float m_offset_x = 0.0F;
  float m_offset_y = 0.0F;
};

} // namespace Game::Map::Minimap
