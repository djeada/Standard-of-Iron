#pragma once

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include "animation/rig/issue_weapons.h"

namespace Render::GL {

struct SwordRenderConfig {
  QVector3D metal_color{0.72F, 0.73F, 0.78F};
  QVector3D grip_color{};
  QVector3D fuller_color{};
  float sword_length = Animation::Rig::IssueWeapon::sword_blade_length;
  float sword_width = 0.072F;
  float guard_half_width = 0.125F;
  float handle_radius = 0.016F;
  float pommel_radius = 0.045F;
  float pommel_length = 0.05F;
  float blade_ricasso = 0.12F;
  float blade_taper_bias = 0.62F;
  float blade_mid_width_scale = 1.12F;
  float blade_tip_width_scale = 0.16F;
  float blade_curve = 0.02F;
  float guard_curve = 0.03F;
  float guard_spike_length = 0.06F;
  int blade_back_spike_count = 0;
  float blade_back_spike_length = 0.06F;
  bool has_scabbard = true;
  int material_id = 3;
  bool has_hooked_pommel = false;
};

inline constexpr QVector3D k_sword_blade_axis_in_grip{0.02F, 0.97F, 0.0F};

[[nodiscard]] inline auto
sword_local_pose(const QVector3D& blade_axis_local) -> QMatrix4x4 {
  QVector3D blade_dir = blade_axis_local;
  if (blade_dir.lengthSquared() <= 1e-6F) {
    blade_dir = QVector3D(0.0F, 1.0F, 0.0F);
  } else {
    blade_dir.normalize();
  }

  QVector3D guard_right(0.0F, 0.0F, 1.0F);
  guard_right -= blade_dir * QVector3D::dotProduct(guard_right, blade_dir);
  if (guard_right.lengthSquared() <= 1e-6F) {
    guard_right = QVector3D(1.0F, 0.0F, 0.0F);
    guard_right -= blade_dir * QVector3D::dotProduct(guard_right, blade_dir);
  }
  guard_right.normalize();

  QVector3D const z_axis = QVector3D::crossProduct(guard_right, blade_dir).normalized();

  QMatrix4x4 pose;
  pose.setColumn(0, QVector4D(guard_right, 0.0F));
  pose.setColumn(1, QVector4D(blade_dir, 0.0F));
  pose.setColumn(2, QVector4D(z_axis, 0.0F));
  pose.setColumn(
      3,
      QVector4D(blade_dir * Animation::Rig::IssueWeapon::sword_blade_from_grip, 1.0F));
  return pose;
}

} // namespace Render::GL
