#pragma once

#include <QMatrix4x4>
#include <QVector3D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <utility>

namespace Render::GL {

struct ShadowRangeFit {
  float near_distance = 0.0F;
  float far_distance = 0.0F;
};

struct ShadowCascadeSphere {
  QVector3D center;
  float radius = 1.0F;
};

inline constexpr float k_shadow_split_lambda = 0.68F;
inline constexpr float k_shadow_range_near_margin = 0.94F;
inline constexpr float k_shadow_range_far_margin = 1.05F;
inline constexpr float k_shadow_sphere_padding = 1.03F;

[[nodiscard]] inline auto
fit_shadow_distance_range(const QVector3D& camera_position,
                          std::span<const QVector3D> ray_directions,
                          float slab_min_y,
                          float slab_max_y,
                          float min_distance,
                          float max_distance) noexcept -> ShadowRangeFit {
  min_distance = std::max(min_distance, 0.05F);
  max_distance = std::max(max_distance, min_distance + 1.0F);
  if (slab_max_y < slab_min_y) {
    std::swap(slab_min_y, slab_max_y);
  }

  if (ray_directions.empty()) {
    return {min_distance, max_distance};
  }

  // At radial distance d, the visible heights span camera.y + [low, high] * d.
  // Intersect that interval with the receiver slab. A horizontal or escaping
  // ray keeps the far limit, including when the eye sits on a slab boundary.
  float low = ray_directions.front().y();
  float high = low;
  for (const QVector3D& direction : ray_directions) {
    low = std::min(low, direction.y());
    high = std::max(high, direction.y());
  }
  if (ray_directions.size() == 5) {
    // The steepest ray of a pitched camera can pass through the middle
    // of an edge. Corner rays alone overestimate the nearest receiver.
    for (std::size_t edge : {0U, 2U}) {
      const auto mid = (ray_directions[edge] + ray_directions[edge + 1]).normalized();
      low = std::min(low, mid.y());
      high = std::max(high, mid.y());
    }
  }

  const float bottom = slab_min_y - camera_position.y();
  const float top = slab_max_y - camera_position.y();
  if ((top < 0.0F && low >= 0.0F) || (bottom > 0.0F && high <= 0.0F)) {
    return {min_distance, max_distance};
  }

  float nearest = 0.0F;
  if (top < 0.0F) {
    nearest = top / low;
  } else if (bottom > 0.0F) {
    nearest = bottom / high;
  }

  float farthest = max_distance;
  if (high < 0.0F) {
    farthest = bottom / high;
  } else if (low > 0.0F) {
    farthest = top / low;
  }

  ShadowRangeFit fit;
  fit.near_distance = std::clamp(
      nearest * k_shadow_range_near_margin, min_distance, max_distance - 1.0F);
  fit.far_distance = std::clamp(
      farthest * k_shadow_range_far_margin, fit.near_distance + 1.0F, max_distance);
  return fit;
}

[[nodiscard]] inline auto compute_shadow_cascade_splits(
    float near_distance,
    float far_distance,
    int cascade_count,
    float lambda = k_shadow_split_lambda) noexcept -> std::array<float, 4> {
  std::array<float, 4> splits{};
  cascade_count = std::clamp(cascade_count, 1, 4);
  near_distance = std::max(near_distance, 0.05F);
  far_distance = std::max(far_distance, near_distance + 1.0F);
  for (int cascade = 0; cascade < cascade_count; ++cascade) {
    const float p = static_cast<float>(cascade + 1) / static_cast<float>(cascade_count);
    const float logarithmic = near_distance * std::pow(far_distance / near_distance, p);
    const float uniform = near_distance + (far_distance - near_distance) * p;
    splits[static_cast<std::size_t>(cascade)] =
        logarithmic * lambda + uniform * (1.0F - lambda);
  }
  for (int cascade = cascade_count; cascade < 4; ++cascade) {
    splits[static_cast<std::size_t>(cascade)] = far_distance;
  }
  return splits;
}

// The shader begins sampling the next cascade before the previous split.
[[nodiscard]] inline auto shadow_blend_start(float split,
                                             float blend) noexcept -> float {
  return std::max(0.0F, split - std::max(split * blend, 0.001F));
}

[[nodiscard]] inline auto
fit_shadow_cascade_sphere(const QVector3D& camera_position,
                          std::span<const QVector3D, 4> corner_directions,
                          const QVector3D& forward,
                          float near_distance,
                          float far_distance) noexcept -> ShadowCascadeSphere {
  // Measure in camera space before adding the world translation. Rounding
  // large world coordinates here can push the radius across a texel scale.
  std::array<QVector3D, 8> corners{};
  QVector3D center;
  for (std::size_t i = 0; i < 4; ++i) {
    corners[i] = corner_directions[i] * near_distance;
    corners[i + 4] = corner_directions[i] * far_distance;
    center += corners[i] + corners[i + 4];
  }
  center /= 8.0F;

  float radius = 0.0F;
  for (const QVector3D& corner : corners) {
    radius = std::max(radius, (corner - center).length());
  }

  const std::array<std::pair<std::size_t, std::size_t>, 4> edges{
      {{0, 1}, {1, 3}, {3, 2}, {2, 0}}};
  for (const auto& [a, b] : edges) {
    const QVector3D mid = (corner_directions[a] + corner_directions[b]).normalized();
    radius = std::max(radius, (mid * far_distance - center).length());
  }
  radius = std::max(radius, (forward.normalized() * far_distance - center).length());

  ShadowCascadeSphere sphere;
  sphere.center = camera_position + center;
  sphere.radius = std::max(radius * k_shadow_sphere_padding, 1.0F);
  return sphere;
}

// About half an arcsecond between unit directions. Comparing chord lengths
// avoids the loss of precision of a float dot product close to one.
inline constexpr float k_shadow_light_noise = 2.5e-6F;
inline constexpr float k_shadow_caster_height_allowance = 10.0F;
inline constexpr float k_shadow_default_slab_min = -2.0F;
inline constexpr float k_shadow_default_slab_max = 6.0F;

struct ShadowLightBasis {
  QVector3D direction{0.0F, 1.0F, 0.0F};
  QVector3D right{1.0F, 0.0F, 0.0F};
  QVector3D up{0.0F, 0.0F, -1.0F};
};

[[nodiscard]] inline auto
follow_shadow_light_direction(const QVector3D& held,
                              const QVector3D& sun_direction) noexcept -> QVector3D {
  if (sun_direction.isNull()) {
    return held;
  }
  if (held.isNull() || (sun_direction - held).lengthSquared() >
                           k_shadow_light_noise * k_shadow_light_noise) {
    return sun_direction;
  }
  return held;
}

[[nodiscard]] inline auto
shadow_light_basis(const QVector3D& light_direction) noexcept -> ShadowLightBasis {
  ShadowLightBasis basis;
  if (light_direction.isNull()) {
    return basis;
  }

  // Rotate +Y to the sun along the shortest arc and carry +X with it.
  // This keeps the shadow grid continuous through the entire daylight
  // hemisphere, including directly overhead. Only the antipode is singular.
  const QVector3D sun = light_direction.normalized();
  basis.direction = sun;
  if (sun.y() < -0.999F) {
    basis.right = QVector3D::crossProduct(QVector3D(0, 0, 1), sun).normalized();
  } else {
    const float k = sun.x() / (1.0F + sun.y());
    basis.right = QVector3D(1.0F - k * sun.x(), -sun.x(), -k * sun.z()).normalized();
  }
  basis.up = QVector3D::crossProduct(sun, basis.right).normalized();
  return basis;
}

struct ShadowSunThrow {
  float stretch = 0.0F;
  float rigged_slack = 6.0F;
  float throw_scale = 1.0F;
};

[[nodiscard]] inline auto
shadow_sun_throw(const QVector3D& light_direction) noexcept -> ShadowSunThrow {
  ShadowSunThrow sun;
  sun.stretch = std::hypot(light_direction.x(), light_direction.z()) /
                std::max(light_direction.y(), 0.15F);
  sun.rigged_slack = 6.0F + 4.0F * std::min(sun.stretch, 4.0F);
  sun.throw_scale = std::sqrt(1.0F + sun.stretch * sun.stretch);
  return sun;
}

[[nodiscard]] inline auto
shadow_view_rays(const QMatrix4x4& inverse_view_projection,
                 const QVector3D& forward) -> std::array<QVector3D, 5> {
  std::array<QVector3D, 5> view_rays{};
  std::size_t corner = 0;
  for (int y : {-1, 1}) {
    for (int x : {-1, 1}) {
      const QVector4D near_h =
          inverse_view_projection *
          QVector4D(static_cast<float>(x), static_cast<float>(y), -1.0F, 1.0F);
      const QVector4D far_h =
          inverse_view_projection *
          QVector4D(static_cast<float>(x), static_cast<float>(y), 1.0F, 1.0F);
      // Keep the ray homogeneous until normalization, even for an infinite far plane.
      view_rays[corner] =
          (far_h.toVector3D() * near_h.w() - near_h.toVector3D() * far_h.w())
              .normalized();
      ++corner;
    }
  }
  view_rays[4] = forward.normalized();
  return view_rays;
}

struct ShadowReceiverSlab {
  float min_y = k_shadow_default_slab_min;
  float max_y = k_shadow_default_slab_max;
};

[[nodiscard]] inline auto
finish_shadow_receiver_slab(float terrain_min_y,
                            float terrain_max_y) noexcept -> ShadowReceiverSlab {
  ShadowReceiverSlab slab;
  if (std::isfinite(terrain_min_y) && std::isfinite(terrain_max_y) &&
      terrain_min_y <= terrain_max_y) {
    slab.min_y = terrain_min_y;
    slab.max_y = terrain_max_y;
  }
  slab.max_y += k_shadow_caster_height_allowance;
  return slab;
}

struct ShadowCascadeFrame {
  QVector3D center;
  float radius = 1.0F;
  float world_texel = 0.0F;
  float depth_span = 0.0F;
  QMatrix4x4 light_view;
  QMatrix4x4 light_projection;
  QMatrix4x4 light_view_projection;
};

[[nodiscard]] inline auto
fit_shadow_cascade_frame(const ShadowCascadeSphere& sphere,
                         const ShadowLightBasis& light,
                         int resolution) -> ShadowCascadeFrame {
  ShadowCascadeFrame frame;
  frame.radius = std::ceil(sphere.radius * 16.0F) / 16.0F;
  frame.world_texel =
      (frame.radius * 2.0F) / static_cast<float>(std::max(resolution, 1));
  const float x = QVector3D::dotProduct(sphere.center, light.right);
  const float y = QVector3D::dotProduct(sphere.center, light.up);
  const float snapped_x = std::round(x / frame.world_texel) * frame.world_texel;
  const float snapped_y = std::round(y / frame.world_texel) * frame.world_texel;
  frame.center =
      sphere.center + light.right * (snapped_x - x) + light.up * (snapped_y - y);
  frame.depth_span = frame.radius * 6.0F - 0.1F;

  // Use the same basis as the culler. Reconstructing it with lookAt from
  // two distant points loses precision and rotates the map during a pan.
  const float z = QVector3D::dotProduct(sphere.center, light.direction);
  frame.light_view.setRow(0, QVector4D(light.right, -snapped_x));
  frame.light_view.setRow(1, QVector4D(light.up, -snapped_y));
  frame.light_view.setRow(2, QVector4D(light.direction, -z - frame.radius * 2.5F));
  frame.light_projection.ortho(-frame.radius,
                               frame.radius,
                               -frame.radius,
                               frame.radius,
                               0.1F,
                               frame.radius * 6.0F);
  frame.light_view_projection = frame.light_projection * frame.light_view;
  return frame;
}

// How far the camera may get before a map no longer shows all it looks at.
[[nodiscard]] inline auto shadow_frame_leeway(float radius) noexcept -> float {
  return radius * (1.0F - 1.0F / k_shadow_sphere_padding);
}

// Whether a map that was drawn for one view will do for another: it shows all of it,
// and is not much coarser than a new one would be.
[[nodiscard]] inline auto
shadow_frame_suits(const ShadowCascadeFrame& drawn,
                   const ShadowCascadeSphere& needed) noexcept -> bool {
  constexpr float k_much_wider = 1.05F;
  const float all_of_it = needed.radius - shadow_frame_leeway(needed.radius);
  return (needed.center - drawn.center).length() + all_of_it <= drawn.radius &&
         drawn.radius <= needed.radius * k_much_wider;
}

struct ShadowCascadeCull {
  QVector3D center;
  float radius = 0.0F;
  QVector3D light_right;
  QVector3D light_up;
  QVector3D camera_position;
  float receiver_near = 0.0F;
  float receiver_far = 0.0F;
  float receiver_margin = 0.0F;
  float ground_height = 0.0F;
  float shadow_throw = 1.0F;
  float min_caster_radius = 0.0F;

  [[nodiscard]] auto accepts(const QVector3D& caster_center,
                             float caster_radius) const noexcept -> bool {
    const QVector3D relative = caster_center - center;
    const float reach = radius + caster_radius;
    if (std::abs(QVector3D::dotProduct(relative, light_right)) > reach ||
        std::abs(QVector3D::dotProduct(relative, light_up)) > reach) {
      return false;
    }
    const float caster_height =
        std::max(0.0F, caster_center.y() + caster_radius - ground_height);
    const float receiver_reach =
        caster_radius + receiver_margin + caster_height * shadow_throw;
    const float distance = (caster_center - camera_position).length();
    return distance + receiver_reach >= receiver_near &&
           distance - receiver_reach <= receiver_far;
  }
};

} // namespace Render::GL
