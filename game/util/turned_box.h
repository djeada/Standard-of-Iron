#pragma once

#include <algorithm>
#include <cmath>
#include <limits>

#include "planar_math.h"

namespace Game::Systems {

// A box on the ground, turned about its centre: the body of a house, a wagon, the
// foot of a stone.
struct TurnedBox {
  float center_x{0.0F};
  float center_z{0.0F};
  float half_x{0.0F};
  float half_z{0.0F};
  float cosine{1.0F};
  float sine{0.0F};

  // Half extents of the axis-aligned box around the turned one.
  [[nodiscard]] auto bounds_half_x() const noexcept -> float {
    return (std::abs(cosine) * half_x) + (std::abs(sine) * half_z);
  }
  [[nodiscard]] auto bounds_half_z() const noexcept -> float {
    return (std::abs(sine) * half_x) + (std::abs(cosine) * half_z);
  }

  // The same box with so much more on every side.
  [[nodiscard]] constexpr auto grown(float berth) const noexcept -> TurnedBox {
    auto box = *this;
    box.half_x += berth;
    box.half_z += berth;
    return box;
  }
  // The same box somewhere else.
  [[nodiscard]] constexpr auto moved(PlanarPoint way) const noexcept -> TurnedBox {
    auto box = *this;
    box.center_x += way.x;
    box.center_z += way.z;
    return box;
  }

  // A world direction or offset seen along the box's own axes, and back.
  [[nodiscard]] auto into_body(float dx, float dz) const noexcept -> PlanarPoint {
    return {.x = (dx * cosine) - (dz * sine), .z = (dx * sine) + (dz * cosine)};
  }
  [[nodiscard]] auto out_of_body(float local_x,
                                 float local_z) const noexcept -> PlanarPoint {
    return {.x = (local_x * cosine) + (local_z * sine),
            .z = (local_z * cosine) - (local_x * sine)};
  }

  // A place in the world seen from the middle of the box, and back.
  [[nodiscard]] auto local(PlanarPoint place) const noexcept -> PlanarPoint {
    return into_body(place.x - center_x, place.z - center_z);
  }
  [[nodiscard]] auto world(PlanarPoint local) const noexcept -> PlanarPoint {
    auto const offset = out_of_body(local.x, local.z);
    return {.x = center_x + offset.x, .z = center_z + offset.z};
  }

  // Whether a place lies within the box, or no further than `berth` from its faces.
  [[nodiscard]] auto holds(PlanarPoint place,
                           float berth = 0.0F) const noexcept -> bool {
    auto const at = local(place);
    return std::abs(at.x) < half_x + berth && std::abs(at.z) < half_z + berth;
  }

  // How far from the box a place lies, and below zero how deep within it.
  [[nodiscard]] auto distance_to(PlanarPoint place) const noexcept -> float {
    auto const at = local(place);
    float const out_x = std::abs(at.x) - half_x;
    float const out_z = std::abs(at.z) - half_z;
    return planar_length(std::max(out_x, 0.0F), std::max(out_z, 0.0F)) +
           std::min(std::max(out_x, out_z), 0.0F);
  }

  // The shortest way out of the box grown by `berth` on every side, through its nearest
  // face; nothing for whoever is outside it.
  [[nodiscard]] auto way_out(PlanarPoint place,
                             float berth = 0.0F) const noexcept -> PlanarPoint {
    auto const at = local(place);
    float const by_side = half_x + berth - std::abs(at.x);
    float const by_end = half_z + berth - std::abs(at.z);
    if (by_side <= 0.0F || by_end <= 0.0F) {
      return {};
    }
    return by_side <= by_end ? out_of_body(std::copysign(by_side, at.x), 0.0F)
                             : out_of_body(0.0F, std::copysign(by_end, at.z));
  }

  // How far a circle of `radius` at (x, z) reaches into the body; 0 or less
  // when it stands clear.
  [[nodiscard]] auto
  overlap_depth(float x, float z, float radius) const noexcept -> float {
    return radius - std::max(distance_to({.x = x, .z = z}), 0.0F);
  }

  auto operator==(const TurnedBox&) const noexcept -> bool = default;
};

// A block that fills the room over its ground between two heights. What stands goes
// down to its foot, however the ground falls away; the rest hangs.
struct Mass {
  static constexpr float k_to_its_foot = std::numeric_limits<float>::lowest();

  TurnedBox ground;
  float bottom{k_to_its_foot};
  float top{0.0F};

  [[nodiscard]] constexpr auto hangs() const noexcept -> bool {
    return bottom > k_to_its_foot;
  }
};

// Whether two boxes share any ground: they do unless a line along a side of one of them
// parts them.
[[nodiscard]] inline auto overlap(const TurnedBox& one,
                                  const TurnedBox& other) noexcept -> bool {
  auto const parted_along_sides_of = [](const TurnedBox& box, const TurnedBox& far) {
    auto const between = box.local({.x = far.center_x, .z = far.center_z});
    // The far box, seen along the sides of this one.
    TurnedBox const seen{.half_x = far.half_x,
                         .half_z = far.half_z,
                         .cosine = (far.cosine * box.cosine) + (far.sine * box.sine),
                         .sine = (far.sine * box.cosine) - (far.cosine * box.sine)};
    return std::abs(between.x) >= box.half_x + seen.bounds_half_x() ||
           std::abs(between.z) >= box.half_z + seen.bounds_half_z();
  };
  return !parted_along_sides_of(one, other) && !parted_along_sides_of(other, one);
}

// The smallest box square to the world that holds both.
[[nodiscard]] inline auto box_around(const TurnedBox& one,
                                     const TurnedBox& other) noexcept -> TurnedBox {
  float const min_x = std::min(one.center_x - one.bounds_half_x(),
                               other.center_x - other.bounds_half_x());
  float const max_x = std::max(one.center_x + one.bounds_half_x(),
                               other.center_x + other.bounds_half_x());
  float const min_z = std::min(one.center_z - one.bounds_half_z(),
                               other.center_z - other.bounds_half_z());
  float const max_z = std::max(one.center_z + one.bounds_half_z(),
                               other.center_z + other.bounds_half_z());
  return {.center_x = (min_x + max_x) * 0.5F,
          .center_z = (min_z + max_z) * 0.5F,
          .half_x = (max_x - min_x) * 0.5F,
          .half_z = (max_z - min_z) * 0.5F};
}

// The box of a body that faces along `heading`, a direction of length one.
[[nodiscard]] constexpr auto box_facing(PlanarPoint center,
                                        PlanarPoint heading,
                                        float half_width,
                                        float half_length) noexcept -> TurnedBox {
  return {.center_x = center.x,
          .center_z = center.z,
          .half_x = half_width,
          .half_z = half_length,
          .cosine = heading.z,
          .sine = heading.x};
}

[[nodiscard]] inline auto box_facing(PlanarPoint center,
                                     float yaw_degrees,
                                     float half_width,
                                     float half_length) noexcept -> TurnedBox {
  return box_facing(
      center, direction_from_yaw_degrees(yaw_degrees), half_width, half_length);
}

} // namespace Game::Systems
