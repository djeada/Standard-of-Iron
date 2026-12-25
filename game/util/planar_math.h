#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <utility>

namespace Game::Systems {

[[nodiscard]] inline auto planar_length(float x, float z) noexcept -> float {
  return std::sqrt((x * x) + (z * z));
}

[[nodiscard]] inline auto yaw_degrees_from_direction(float dx,
                                                     float dz) noexcept -> float {
  return std::atan2(dx, dz) * 180.0F / std::numbers::pi_v<float>;
}

[[nodiscard]] inline auto signed_yaw_delta(float from_degrees,
                                           float to_degrees) noexcept -> float {

  float const delta = to_degrees - from_degrees;
  if (delta >= -180.0F && delta <= 180.0F) {
    return delta;
  }
  return std::remainder(delta, 360.0F);
}

[[nodiscard]] inline auto turn_yaw_toward(float current_degrees,
                                          float target_degrees,
                                          float max_step_degrees) noexcept -> float {
  float const delta = signed_yaw_delta(current_degrees, target_degrees);
  float const step = std::max(0.0F, max_step_degrees);
  return current_degrees + std::clamp(delta, -step, step);
}

// A place on the ground, or the way from one to another.
struct PlanarPoint {
  float x{0.0F};
  float z{0.0F};

  auto operator==(const PlanarPoint&) const -> bool = default;
};

[[nodiscard]] constexpr auto operator+(PlanarPoint a,
                                       PlanarPoint b) noexcept -> PlanarPoint {
  return {.x = a.x + b.x, .z = a.z + b.z};
}
[[nodiscard]] constexpr auto operator-(PlanarPoint a,
                                       PlanarPoint b) noexcept -> PlanarPoint {
  return {.x = a.x - b.x, .z = a.z - b.z};
}
[[nodiscard]] constexpr auto operator*(PlanarPoint way,
                                       float times) noexcept -> PlanarPoint {
  return {.x = way.x * times, .z = way.z * times};
}

[[nodiscard]] constexpr auto planar_dot(PlanarPoint a,
                                        PlanarPoint b) noexcept -> float {
  return (a.x * b.x) + (a.z * b.z);
}

[[nodiscard]] inline auto planar_length(PlanarPoint way) noexcept -> float {
  return planar_length(way.x, way.z);
}

[[nodiscard]] inline auto no_longer_than(PlanarPoint way,
                                         float limit) noexcept -> PlanarPoint {
  float const length = planar_length(way);
  return length > limit ? way * (limit / length) : way;
}

// The way a body turned to `yaw_degrees` faces.
[[nodiscard]] inline auto
direction_from_yaw_degrees(float yaw_degrees) noexcept -> PlanarPoint {
  float const yaw = yaw_degrees * std::numbers::pi_v<float> / 180.0F;
  return {.x = std::sin(yaw), .z = std::cos(yaw)};
}

struct SegmentSpan {
  float enter{0.0F};
  float exit{1.0F};
};

enum class BoxEdges : std::uint8_t {
  Solid,
  Open
};

[[nodiscard]] inline auto segment_box_span(float start_x,
                                           float start_z,
                                           float delta_x,
                                           float delta_z,
                                           float half_x,
                                           float half_z,
                                           BoxEdges edges = BoxEdges::Solid) noexcept
    -> std::optional<SegmentSpan> {
  constexpr float k_parallel = 1.0e-5F;
  bool const solid = edges == BoxEdges::Solid;
  SegmentSpan span;
  auto const slab = [&span, solid](float start, float delta, float half) {
    if (std::abs(delta) <= k_parallel) {
      return solid ? std::abs(start) <= half : std::abs(start) < half;
    }
    float t0 = (-half - start) / delta;
    float t1 = (half - start) / delta;
    if (t0 > t1) {
      std::swap(t0, t1);
    }
    span.enter = std::max(span.enter, t0);
    span.exit = std::min(span.exit, t1);
    return solid ? span.enter <= span.exit : span.enter < span.exit;
  };
  if (!slab(start_x, delta_x, half_x) || !slab(start_z, delta_z, half_z)) {
    return std::nullopt;
  }
  return span;
}

// What is left of `span` where a way that climbs by `rise` from `start` runs between
// two heights.
[[nodiscard]] inline auto
between_heights(SegmentSpan span,
                float start,
                float rise,
                float bottom,
                float top) noexcept -> std::optional<SegmentSpan> {
  constexpr float k_level = 1.0e-5F;
  if (std::abs(rise) <= k_level) {
    return start >= bottom && start <= top ? std::optional(span) : std::nullopt;
  }
  auto const [at_one, at_the_other] =
      std::minmax({(bottom - start) / rise, (top - start) / rise});
  span.enter = std::max(span.enter, at_one);
  span.exit = std::min(span.exit, at_the_other);
  return span.enter <= span.exit ? std::optional(span) : std::nullopt;
}

[[nodiscard]] inline auto
segment_box_entry(PlanarPoint from, PlanarPoint to, float half_x, float half_z) noexcept
    -> std::optional<float> {
  auto const span = segment_box_span(
      from.x, from.z, to.x - from.x, to.z - from.z, half_x, half_z, BoxEdges::Open);
  if (!span.has_value()) {
    return std::nullopt;
  }
  return span->enter;
}

// The shortest way between a segment and a box round the origin, 0 where they meet.
[[nodiscard]] inline auto segment_box_gap(PlanarPoint from,
                                          PlanarPoint to,
                                          float half_x,
                                          float half_z) noexcept -> float {
  float const dx = to.x - from.x;
  float const dz = to.z - from.z;
  if (segment_box_span(from.x, from.z, dx, dz, half_x, half_z).has_value()) {
    return 0.0F;
  }
  auto const from_box = [half_x, half_z](PlanarPoint point) {
    return planar_length(std::max(std::abs(point.x) - half_x, 0.0F),
                         std::max(std::abs(point.z) - half_z, 0.0F));
  };
  float gap = std::min(from_box(from), from_box(to));
  float const length_sq = std::max((dx * dx) + (dz * dz), 1.0e-12F);
  for (PlanarPoint const corner : {PlanarPoint{-half_x, -half_z},
                                   PlanarPoint{-half_x, half_z},
                                   PlanarPoint{half_x, -half_z},
                                   PlanarPoint{half_x, half_z}}) {
    float const along = std::clamp(
        (((corner.x - from.x) * dx) + ((corner.z - from.z) * dz)) / length_sq,
        0.0F,
        1.0F);
    gap = std::min(gap,
                   planar_length(from.x + (along * dx) - corner.x,
                                 from.z + (along * dz) - corner.z));
  }
  return gap;
}

template <typename Usable>
[[nodiscard]] auto box_detour_corner(PlanarPoint from,
                                     PlanarPoint to,
                                     float half_x,
                                     float half_z,
                                     float margin,
                                     Usable&& usable) -> std::optional<PlanarPoint> {
  constexpr float k_skin = 0.02F;
  constexpr float k_reached = 0.09F;
  float const skin_x = half_x - k_skin;
  float const skin_z = half_z - k_skin;
  const PlanarPoint corners[4] = {{-half_x - margin, -half_z - margin},
                                  {half_x + margin, -half_z - margin},
                                  {half_x + margin, half_z + margin},
                                  {-half_x - margin, half_z + margin}};
  auto const blocked = [skin_x, skin_z](PlanarPoint a, PlanarPoint b) {
    return segment_box_entry(a, b, skin_x, skin_z).has_value();
  };
  auto const span = [](PlanarPoint a, PlanarPoint b) {
    return planar_length(b.x - a.x, b.z - a.z);
  };
  std::optional<PlanarPoint> best;
  float best_cost = 0.0F;
  for (int index = 0; index < 4; ++index) {
    PlanarPoint const corner = corners[index];
    float const reach = span(from, corner);
    if (reach < k_reached || blocked(from, corner) || !usable(corner)) {
      continue;
    }
    float onward = span(corner, to);
    if (blocked(corner, to)) {
      PlanarPoint const next = corners[(index + 1) % 4];
      PlanarPoint const prior = corners[(index + 3) % 4];
      onward = std::min(span(corner, next) + span(next, to),
                        span(corner, prior) + span(prior, to));
    }
    if (!best.has_value() || reach + onward < best_cost) {
      best = corner;
      best_cost = reach + onward;
    }
  }
  return best;
}

} // namespace Game::Systems
