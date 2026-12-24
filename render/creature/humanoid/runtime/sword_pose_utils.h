#pragma once

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <cstdint>

#include "animation/rig/issue_weapons.h"

namespace Render::GL {

// The kinds of sword the armies of the war carried. Each has its own blade and
// its own hilt.
enum class SwordForm : std::uint8_t {
  Gladius,  // the Romans' Spanish sword: waisted, with a long point
  Antennae, // the Iberian and Punic sword with two horns on its pommel
  LaTene,   // the Gauls' long slashing sword with a blunt tip
  Falcata,  // the forward-curving Iberian sword with a hooked grip
  Leaf,     // the Greek leaf-shaped blade
  Barrow,   // notched iron out of a grave
};

struct SwordRenderConfig {
  SwordForm form = SwordForm::Gladius;
  float sword_length = Animation::Rig::IssueWeapon::sword_blade_length;
  float sword_width = 0.098F;
  QVector3D metal_color{0.72F, 0.73F, 0.78F};
  // Guard plate, pommel and rivets.
  QVector3D fitting_color{0.62F, 0.44F, 0.20F};
  QVector3D grip_color{0.34F, 0.21F, 0.12F};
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
