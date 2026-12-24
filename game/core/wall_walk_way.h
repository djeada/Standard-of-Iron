#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ranges>
#include <span>
#include <utility>
#include <vector>

#include "game/util/planar_math.h"

namespace Game::Systems::WallWalk {

// A spot on the way over a wall, in the world.
struct WaySpot {
  float x{0.0F};
  float y{0.0F};
  float z{0.0F};
  // Where a man looks who stands here. Nowhere on a stretch he only passes.
  PlanarPoint look;

  auto operator==(const WaySpot&) const -> bool = default;
};

[[nodiscard]] inline auto apart(const WaySpot& a, const WaySpot& b) -> float {
  float const x = b.x - a.x;
  float const y = b.y - a.y;
  float const z = b.z - a.z;
  return std::sqrt((x * x) + (y * y) + (z * z));
}

// Two ways up a wall that touch the ground this close together are the same one.
[[nodiscard]] inline auto is_same_foot(PlanarPoint a, PlanarPoint b) -> bool {
  constexpr float k_apart = 0.5F;
  return planar_length(a - b) < k_apart;
}

// How much further a way up seems when others are on it, whose feet are `taken`: as far
// as a man walks until a company is up or down.
[[nodiscard]] inline auto wait_at(PlanarPoint foot,
                                  std::span<const PlanarPoint> taken) -> float {
  constexpr float k_wait = 30.0F;
  bool const is_taken = std::ranges::any_of(
      taken, [&](PlanarPoint other) { return is_same_foot(foot, other); });
  return is_taken ? k_wait : 0.0F;
}

// The way of a company up, along or down a wall. Its men go one behind the other, from
// where the last of them gets on to where the first shall stand. How far a man has come
// shows in where he is.
class Way {
public:
  // The stretch between two spots of it, as the feet go.
  struct Leg {
    float run{0.0F};
    float rise{0.0F};
    PlanarPoint heading;

    // Hands are needed as well as feet.
    [[nodiscard]] auto is_steep() const -> bool {
      constexpr float k_steepest_walk = 1.3F;
      return std::abs(rise) > k_steepest_walk * run;
    }
    [[nodiscard]] auto is_level() const -> bool {
      constexpr float k_steepest_level = 0.05F;
      return std::abs(rise) <= k_steepest_level * run;
    }
  };
  struct Place {
    WaySpot spot;
    Leg leg;
  };
  struct Nearest {
    float along{0.0F};
    float off{0.0F};
  };
  // Some of its length.
  struct Part {
    float from{0.0F};
    float to{0.0F};
  };

  Way() = default;
  explicit Way(std::span<const WaySpot> spots) {
    for (auto const& spot : spots) {
      add(spot);
    }
  }

  void add(const WaySpot& spot) {
    float const step = m_spots.empty() ? 0.0F : apart(m_spots.back(), spot);
    if (!m_spots.empty() && step < k_same_spot) {
      return;
    }
    m_along.push_back(length() + step);
    m_spots.push_back(spot);
  }

  // Takes away what lies before the one and beyond the other.
  void keep(float from, float to) {
    if (from < k_same_spot && to > length() - k_same_spot) {
      return;
    }
    Way kept;
    kept.add(at(from).spot);
    for (std::size_t spot = 0; spot < m_spots.size(); ++spot) {
      if (m_along[spot] > from && m_along[spot] < to) {
        kept.add(m_spots[spot]);
      }
    }
    kept.add(at(to).spot);
    *this = std::move(kept);
  }

  [[nodiscard]] auto spots() const -> const std::vector<WaySpot>& { return m_spots; }
  [[nodiscard]] auto length() const -> float {
    return m_along.empty() ? 0.0F : m_along.back();
  }
  // How far along it the last stretch begins. On a way down, that crosses the open
  // ground before the lowest step.
  [[nodiscard]] auto last_leg_begins() const -> float {
    return m_along.size() > 1U ? m_along[m_along.size() - 2U] : 0.0F;
  }
  // The part of it that lies on a walk, where men may stand. Nothing at its very end if
  // it never gets there.
  [[nodiscard]] auto walk() const -> Part {
    Part walk{.from = length(), .to = length()};
    bool found = false;
    for (std::size_t spot = 0; spot < m_spots.size(); ++spot) {
      if (m_spots[spot].look != PlanarPoint{}) {
        walk.from = found ? walk.from : m_along[spot];
        walk.to = m_along[spot];
        found = true;
      }
    }
    return walk;
  }

  [[nodiscard]] auto at(float along) const -> Place {
    if (m_spots.size() < 2U) {
      return {.spot = m_spots.empty() ? WaySpot{} : m_spots.front(), .leg = {}};
    }
    auto const next = std::clamp<std::ptrdiff_t>(
        std::ranges::lower_bound(m_along, along) - m_along.begin(),
        1,
        std::ssize(m_along) - 1);
    auto const end = static_cast<std::size_t>(next);
    auto const& from = m_spots[end - 1U];
    auto const& to = m_spots[end];
    float const share = std::clamp(
        (along - m_along[end - 1U]) / (m_along[end] - m_along[end - 1U]), 0.0F, 1.0F);
    PlanarPoint const way{.x = to.x - from.x, .z = to.z - from.z};
    float const run = planar_length(way);
    return {.spot = {.x = from.x + (way.x * share),
                     .y = from.y + ((to.y - from.y) * share),
                     .z = from.z + (way.z * share),
                     .look = share < 0.5F ? from.look : to.look},
            .leg = {.run = run,
                    .rise = to.y - from.y,
                    .heading = run > 0.0F ? way * (1.0F / run) : PlanarPoint{}}};
  }

  // The spot of it nearest to somebody, wherever he is.
  [[nodiscard]] auto nearest(const WaySpot& place) const -> Nearest {
    return nearest(place, {.from = 0.0F, .to = length()});
  }
  // The same of one part.
  [[nodiscard]] auto nearest(const WaySpot& place, Part part) const -> Nearest {
    Nearest best{.along = part.from, .off = apart(at(part.from).spot, place)};
    for (std::size_t end = 1; end < m_spots.size(); ++end) {
      if (m_along[end] < part.from || m_along[end - 1U] > part.to) {
        continue;
      }
      auto const& from = m_spots[end - 1U];
      auto const& to = m_spots[end];
      float const length = m_along[end] - m_along[end - 1U];
      float const share = (((place.x - from.x) * (to.x - from.x)) +
                           ((place.y - from.y) * (to.y - from.y)) +
                           ((place.z - from.z) * (to.z - from.z))) /
                          (length * length);
      float const along =
          std::clamp(m_along[end - 1U] + (length * std::clamp(share, 0.0F, 1.0F)),
                     part.from,
                     part.to);
      float const off = apart(at(along).spot, place);
      if (off < best.off) {
        best = {.along = along, .off = off};
      }
    }
    return best;
  }

private:
  static constexpr float k_same_spot = 0.01F;

  std::vector<WaySpot> m_spots;
  // How far along the way each of them lies.
  std::vector<float> m_along;
};

} // namespace Game::Systems::WallWalk
