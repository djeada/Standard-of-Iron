#include "render/creature/humanoid/runtime/pose_primitives.h"

#include <algorithm>
#include <cmath>

#include "animation/rig/humanoid_proportions.h"
#include "render/creature/humanoid/humanoid_types.h"
#include "render/creature/humanoid/runtime/humanoid_math.h"

namespace Render::Humanoid::PosePrimitives {

namespace {

using HP = Render::GL::HumanProportions;

} // namespace

auto hip_position(const QVector3D& pelvis,
                  Render::GL::Side side) noexcept -> QVector3D {
  float const sign = side == Render::GL::Side::Left ? -1.0F : 1.0F;
  return pelvis +
         QVector3D(sign * HP::HIP_LATERAL_OFFSET, HP::HIP_VERTICAL_OFFSET, 0.0F);
}

auto turned(const QVector3D& offset, float yaw) noexcept -> QVector3D {
  float const c = std::cos(yaw);
  float const s = std::sin(yaw);
  return {offset.x() * c + offset.z() * s, offset.y(), offset.z() * c - offset.x() * s};
}

auto arm_reach_limit(float upper_arm_len,
                     float fore_arm_len,
                     float fraction) noexcept -> float {
  return (upper_arm_len + fore_arm_len) * fraction;
}

auto humanoid_arm_reach_limit(float height_scale, float fraction) noexcept -> float {
  return arm_reach_limit(HP::UPPER_ARM_LEN, HP::FORE_ARM_LEN, fraction) * height_scale;
}

auto clamp_to_reach(const QVector3D& root,
                    const QVector3D& target,
                    float max_reach) -> QVector3D {
  QVector3D const offset = target - root;
  float const distance = offset.length();
  if (distance <= max_reach || distance < 1e-5F) {
    return target;
  }
  return root + offset * (max_reach / distance);
}

auto solve_arm_ik(const QVector3D& shoulder,
                  const QVector3D& hand,
                  const ArmIkParams& params) -> QVector3D {
  QVector3D const shoulder_to_hand = hand - shoulder;
  float const distance = shoulder_to_hand.length();
  if (distance < 1e-5F) {
    return shoulder + QVector3D(0.0F, -params.upper_arm_len, 0.0F);
  }

  float const min_reach =
      std::max(std::abs(params.upper_arm_len - params.fore_arm_len) + 1e-4F, 1e-3F);
  float const max_reach =
      std::max(params.upper_arm_len + params.fore_arm_len - 1e-4F, min_reach + 1e-4F);
  float const clamped_distance = std::clamp(distance, min_reach, max_reach);

  QVector3D const dir = shoulder_to_hand / distance;

  float cos_theta = ((params.upper_arm_len * params.upper_arm_len) +
                     (clamped_distance * clamped_distance) -
                     (params.fore_arm_len * params.fore_arm_len)) /
                    (2.0F * params.upper_arm_len * clamped_distance);
  cos_theta = std::clamp(cos_theta, -1.0F, 1.0F);
  float const sin_theta = std::sqrt(std::max(0.0F, 1.0F - (cos_theta * cos_theta)));

  QVector3D pole = params.bend_preference;
  if (pole.lengthSquared() < 1e-6F) {
    pole = QVector3D(0.0F, -1.0F, 0.0F);
  } else {
    pole.normalize();
  }

  QVector3D bend_axis = pole - dir * QVector3D::dotProduct(dir, pole);
  if (bend_axis.lengthSquared() < 1e-6F) {
    bend_axis = QVector3D::crossProduct(dir, QVector3D(0.0F, 1.0F, 0.0F));
    if (bend_axis.lengthSquared() < 1e-6F) {
      bend_axis = QVector3D::crossProduct(dir, QVector3D(1.0F, 0.0F, 0.0F));
    }
  }
  bend_axis.normalize();

  return shoulder + dir * (cos_theta * params.upper_arm_len) +
         bend_axis * (sin_theta * params.upper_arm_len);
}

auto solve_elbow_ik(const QVector3D& shoulder,
                    const QVector3D& hand,
                    const QVector3D& outward_dir,
                    float along_frac,
                    float lateral_offset,
                    float y_bias,
                    float outward_sign,
                    float height_scale) -> QVector3D {
  (void)along_frac;

  QVector3D outward = outward_dir * outward_sign;
  if (outward.lengthSquared() < 1e-8F) {
    outward = QVector3D(1.0F, 0.0F, 0.0F);
  } else {
    outward.normalize();
  }

  float const scale = std::max(0.25F, height_scale);
  float const lateral_weight =
      std::clamp(std::abs(lateral_offset) * 4.0F, 0.22F, 0.72F);
  // Lead with the elbow as the hand rises overhead. A fixed downward pole
  // can line up with the arm and flip the elbow through the body in one frame.
  float const lift = std::max(0.0F, (hand - shoulder).normalized().y());
  QVector3D const pole = outward * lateral_weight +
                         QVector3D(0.0F, -0.88F + y_bias * 1.5F, -0.24F + 1.4F * lift);

  return solve_arm_ik(shoulder,
                      hand,
                      {.upper_arm_len = HP::UPPER_ARM_LEN * scale,
                       .fore_arm_len = HP::FORE_ARM_LEN * scale,
                       .bend_preference = pole});
}

auto solve_knee_ik(const QVector3D& hip,
                   const QVector3D& foot,
                   const KneeIkParams& params) -> QVector3D {
  QVector3D const hip_to_foot = foot - hip;
  float const distance = hip_to_foot.length();
  if (distance < 1e-5F) {
    return hip;
  }

  float const reach = params.upper_leg_len + params.lower_leg_len;
  float const min_reach =
      std::max(std::abs(params.upper_leg_len - params.lower_leg_len) + 1e-4F, 1e-3F);
  float const max_reach = std::max(reach - 1e-4F, min_reach + 1e-4F);
  float const clamped_dist = std::clamp(distance, min_reach, max_reach);

  QVector3D const dir = hip_to_foot / distance;

  float cos_theta =
      (params.upper_leg_len * params.upper_leg_len + clamped_dist * clamped_dist -
       params.lower_leg_len * params.lower_leg_len) /
      (2.0F * params.upper_leg_len * clamped_dist);
  cos_theta = std::clamp(cos_theta, -1.0F, 1.0F);
  float const sin_theta = std::sqrt(std::max(0.0F, 1.0F - cos_theta * cos_theta));

  QVector3D bend_pref = params.bend_preference;
  if (bend_pref.lengthSquared() < 1e-6F) {
    bend_pref = QVector3D(0.0F, 0.0F, 1.0F);
  } else {
    bend_pref.normalize();
  }

  QVector3D bend_axis = bend_pref - dir * QVector3D::dotProduct(dir, bend_pref);
  if (bend_axis.lengthSquared() < 1e-6F) {
    bend_axis = QVector3D::crossProduct(dir, QVector3D(0.0F, 1.0F, 0.0F));
    if (bend_axis.lengthSquared() < 1e-6F) {
      bend_axis = QVector3D::crossProduct(dir, QVector3D(1.0F, 0.0F, 0.0F));
    }
  }
  bend_axis.normalize();

  QVector3D const center = hip + dir * (cos_theta * params.upper_leg_len);
  float const radius = sin_theta * params.upper_leg_len;
  QVector3D knee = center + bend_axis * radius;

  auto clamp_knee_height_on_circle = [&](float target_y) {
    if (radius <= 1.0e-5F) {
      return;
    }
    QVector3D const up_perp = QVector3D(0.0F, 1.0F, 0.0F) - dir * dir.y();
    float const up_perp_len = up_perp.length();
    if (up_perp_len <= 1.0e-5F) {
      return;
    }
    QVector3D const e_up = up_perp / up_perp_len;
    QVector3D side_vec = bend_axis - e_up * QVector3D::dotProduct(bend_axis, e_up);
    if (side_vec.lengthSquared() <= 1.0e-6F) {
      side_vec = QVector3D::crossProduct(dir, e_up);
    }
    side_vec.normalize();
    float const sin_phi =
        std::clamp((target_y - center.y()) / (radius * e_up.y()), -1.0F, 1.0F);
    float const cos_phi = std::sqrt(std::max(0.0F, 1.0F - (sin_phi * sin_phi)));
    bend_axis = side_vec * cos_phi + e_up * sin_phi;
    knee = center + bend_axis * radius;
  };

  if (knee.y() < params.knee_floor) {
    clamp_knee_height_on_circle(params.knee_floor);
  }

  if (params.clamp_to_hip_height && knee.y() > hip.y()) {
    clamp_knee_height_on_circle(hip.y());
  }

  return knee;
}

auto compute_right_axis(const Render::GL::HumanoidPose& pose) -> QVector3D {
  QVector3D right_axis = pose.shoulder_r - pose.shoulder_l;
  right_axis.setY(0.0F);
  if (right_axis.lengthSquared() < 1e-8F) {
    right_axis = QVector3D(1.0F, 0.0F, 0.0F);
  }
  right_axis.normalize();
  return right_axis;
}

auto compute_outward_dir(const Render::GL::HumanoidPose& pose,
                         Render::GL::Side side) -> QVector3D {
  QVector3D const right_axis = compute_right_axis(pose);
  return (side == Render::GL::Side::Left) ? -right_axis : right_axis;
}

} // namespace Render::Humanoid::PosePrimitives
