#pragma once

#include <QMatrix4x4>
#include <QVector3D>
#include <QtGlobal>
#include <QtMath>

#include <cmath>

// The interactive campaign map camera: an orbit around a panned point of the
// unit map square. The renderer draws with it and the Qt Quick item picks
// provinces with it, so both see the same projection.
namespace CampaignMapRender {

inline constexpr float k_min_orbit_distance = 0.3F;
inline constexpr float k_max_orbit_distance = 5.0F;
// The map square holds 28 degrees of longitude and 17.5 of latitude. At 39 north
// that is a picture 1.25 times as wide as high.
inline constexpr float k_map_height = 0.8014F;

inline auto build_mvp_matrix(float width,
                             float height,
                             float yaw_deg,
                             float pitch_deg,
                             float distance,
                             float pan_u,
                             float pan_v) -> QMatrix4x4 {
  const float view_w = qMax(1.0F, width);
  const float view_h = qMax(1.0F, height);
  const float aspect = view_w / view_h;

  QMatrix4x4 projection;
  projection.perspective(45.0F, aspect, 0.1F, 10.0F);

  const float clamped_pan_u = qBound(-0.5F, pan_u, 0.5F);
  const float clamped_pan_v = qBound(-0.5F, pan_v, 0.5F);
  const QVector3D center(0.5F + clamped_pan_u, 0.0F, 0.5F + clamped_pan_v);
  const float yaw_rad = qDegreesToRadians(yaw_deg);
  const float pitch_rad = qDegreesToRadians(pitch_deg);
  const float clamped_distance = qMax(k_min_orbit_distance, distance);

  const float cos_pitch = std::cos(pitch_rad);
  const float sin_pitch = std::sin(pitch_rad);
  const float cos_yaw = std::cos(yaw_rad);
  const float sin_yaw = std::sin(yaw_rad);

  QVector3D eye(center.x() + clamped_distance * sin_yaw * cos_pitch,
                center.y() + clamped_distance * sin_pitch,
                center.z() + clamped_distance * cos_yaw * cos_pitch);

  QMatrix4x4 view;
  view.lookAt(eye, center, QVector3D(0.0F, 0.0F, 1.0F));

  QMatrix4x4 model;
  model.translate(0.0F, 0.0F, 0.5F);
  model.scale(1.0F, 1.0F, k_map_height);
  model.translate(0.0F, 0.0F, -0.5F);
  return projection * view * model;
}

} // namespace CampaignMapRender
