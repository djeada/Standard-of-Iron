#include "camera_viewport_layer.h"

#include <QPainter>
#include <QPen>
#include <QPolygonF>

#include "minimap_palette.h"
#include "minimap_utils.h"

namespace Game::Map::Minimap {

namespace {
constexpr float k_line_width = 1.5F;
constexpr float k_casing_width = 3.5F;
constexpr int k_casing_alpha = 150;
} // namespace

void CameraViewportLayer::init(int width,
                               int height,
                               float world_width,
                               float world_height) {
  m_unit = stroke_unit(width);
  const auto [extent_width, extent_height] =
      rotated_world_bounds(world_width, world_height);
  m_scale_x = static_cast<float>(width) / extent_width;
  m_scale_y = static_cast<float>(height) / extent_height;
  m_offset_x = extent_width * 0.5F;
  m_offset_y = extent_height * 0.5F;

  m_image = QImage(width, height, QImage::Format_ARGB32_Premultiplied);
  m_image.fill(Qt::transparent);
  m_content_rect = QRect();
}

void CameraViewportLayer::update(const ViewCorners& corners) {
  if (m_image.isNull()) {
    return;
  }

  QPainter painter(&m_image);
  if (!m_content_rect.isEmpty()) {
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(m_content_rect, Qt::transparent);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
  }
  painter.setRenderHint(QPainter::Antialiasing, true);

  const auto& orient = MinimapOrientation::instance();
  QPolygonF outline;
  outline.reserve(static_cast<qsizetype>(corners.size()));
  for (const QPointF& corner : corners) {
    const qreal x = corner.x() * orient.cos_yaw() - corner.y() * orient.sin_yaw();
    const qreal y = corner.x() * orient.sin_yaw() + corner.y() * orient.cos_yaw();
    outline << QPointF((x + m_offset_x) * m_scale_x, (y + m_offset_y) * m_scale_y);
  }

  const auto line = [this](const QColor& color, float width) {
    QPen pen(color, width * m_unit);
    pen.setJoinStyle(Qt::MiterJoin);
    return pen;
  };
  painter.setBrush(Qt::NoBrush);
  painter.setPen(line(Palette::RIM_FOE.ink(k_casing_alpha), k_casing_width));
  painter.drawPolygon(outline);
  painter.setPen(line(Palette::RIM_FRIEND.ink(), k_line_width));
  painter.drawPolygon(outline);

  const int margin = static_cast<int>(k_casing_width * m_unit) + 2;
  m_content_rect = outline.boundingRect()
                       .toAlignedRect()
                       .adjusted(-margin, -margin, margin, margin)
                       .intersected(m_image.rect());
}

} // namespace Game::Map::Minimap
