#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

#include "game/util/planar_math.h"

namespace Engine::Core {

using Game::Systems::PlanarPoint;

// The road a troop walks, from where it was laid to its end, and how far along it the
// troop has come. A troop that walks nowhere has one that is not laid.
class Route {
public:
  struct Corner {
    PlanarPoint at;
    // From the start to here, along the road.
    float along{0.0F};

    auto operator==(const Corner&) const -> bool = default;
  };

  // The place on the road nearest to a troop, and how far to the side of it that is.
  struct Projection {
    float along{0.0F};
    float aside{0.0F};
  };

  enum class FirstLeg : bool {
    Open,
    // Through what sealed the troop in, whether or not anybody may stand there.
    BreaksOut
  };

  // One straight leg, after which it may go on round further corners.
  void lay(PlanarPoint from, PlanarPoint to, FirstLeg first_leg = FirstLeg::Open);
  void go_on_to(PlanarPoint next);
  void clear();

  [[nodiscard]] auto is_laid() const -> bool { return !m_corners.empty(); }
  [[nodiscard]] auto corners() const -> std::span<const Corner> { return m_corners; }
  [[nodiscard]] auto length() const -> float {
    return is_laid() ? m_corners.back().along : 0.0F;
  }
  [[nodiscard]] auto travelled() const -> float { return m_travelled; }
  [[nodiscard]] auto remaining() const -> float { return length() - m_travelled; }
  [[nodiscard]] auto end() const -> PlanarPoint {
    return is_laid() ? m_corners.back().at : PlanarPoint{};
  }

  // What still lies before the troop: the end at least, if the road is laid.
  [[nodiscard]] auto corners_ahead() const -> std::span<const Corner>;
  [[nodiscard]] auto next_corner() const -> PlanarPoint {
    return is_laid() ? corners_ahead().front().at : PlanarPoint{};
  }
  [[nodiscard]] auto on_last_leg() const -> bool {
    return corners_ahead().size() <= 1U;
  }
  [[nodiscard]] auto is_breaking_out() const -> bool;

  // Looks no further ahead than the window, and never back.
  [[nodiscard]] auto project(PlanarPoint place, float window) const -> Projection;
  void advance_to(float along);

  [[nodiscard]] auto point_at(float along) const -> PlanarPoint;
  // Which way it leads there. Nowhere, if it is too short to say.
  [[nodiscard]] auto tangent_at(float along) const -> PlanarPoint;
  [[nodiscard]] auto next_corner_after(float along) const -> float;

  // How far along lies the place to head for: past a corner that is close already, as
  // far as the way there from where the troop stands is clear.
  template <typename SegmentClear>
  [[nodiscard]] auto steering_aim(PlanarPoint from,
                                  float lookahead,
                                  float min_aim_distance,
                                  const SegmentClear& segment_clear) const -> float {
    constexpr float k_fallback_lookahead = 0.45F;
    constexpr int k_max_extensions = 16;
    constexpr int k_clear_bisections = 6;
    float const reach =
        std::isfinite(lookahead) && lookahead > 0.0F ? lookahead : k_fallback_lookahead;
    float const near_by =
        std::isfinite(min_aim_distance) ? min_aim_distance : reach * 0.75F;
    float const target = std::min(length(), m_travelled + reach);
    float aim = std::min(target, next_corner_after(m_travelled));
    for (int extension = 0; extension < k_max_extensions && aim < target; ++extension) {
      if (planar_length(point_at(aim) - from) >= near_by) {
        break;
      }
      float const next = std::min(target, next_corner_after(aim));
      if (segment_clear(from, point_at(next))) {
        aim = next;
        continue;
      }
      float blocked = next;
      for (int bisection = 0; bisection < k_clear_bisections; ++bisection) {
        float const middle = (aim + blocked) * 0.5F;
        bool const is_clear = segment_clear(from, point_at(middle));
        aim = is_clear ? middle : aim;
        blocked = is_clear ? blocked : middle;
      }
      break;
    }
    return aim;
  }

  auto operator==(const Route&) const -> bool = default;

private:
  std::vector<Corner> m_corners;
  float m_travelled{0.0F};
  FirstLeg m_first_leg{FirstLeg::Open};
};

} // namespace Engine::Core
