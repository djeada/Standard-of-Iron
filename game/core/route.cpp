#include "route.h"

#include <ranges>

namespace Engine::Core {

namespace {

// Closer than this to a corner it is passed.
constexpr float k_at_a_corner = 1.0e-4F;
// So near the end of the leg that breaks out, a troop is out.
constexpr float k_broken_out = 0.6F;

// The share of the way from one place to another at which it passes nearest to a third.
auto nearest_share(PlanarPoint from, PlanarPoint to, PlanarPoint place) -> float {
  auto const leg = to - from;
  float const length_squared = planar_dot(leg, leg);
  return length_squared > 1.0e-9F
             ? std::clamp(planar_dot(place - from, leg) / length_squared, 0.0F, 1.0F)
             : 0.0F;
}

} // namespace

void Route::lay(PlanarPoint from, PlanarPoint to, FirstLeg first_leg) {
  m_corners.assign(1U, {.at = from});
  m_travelled = 0.0F;
  m_first_leg = first_leg;
  go_on_to(to);
}

void Route::go_on_to(PlanarPoint next) {
  m_corners.push_back({.at = next, .along = length() + planar_length(next - end())});
}

void Route::clear() {
  // Its memory stays for the next one.
  m_corners.clear();
  m_travelled = 0.0F;
  m_first_leg = FirstLeg::Open;
}

auto Route::corners_ahead() const -> std::span<const Corner> {
  auto const ahead = std::ranges::upper_bound(
      m_corners, m_travelled + k_at_a_corner, {}, &Corner::along);
  auto const passed = static_cast<std::size_t>(ahead - m_corners.begin());
  return corners().last(is_laid() ? std::max<std::size_t>(1U, m_corners.size() - passed)
                                  : 0U);
}

auto Route::is_breaking_out() const -> bool {
  return m_first_leg == FirstLeg::BreaksOut && is_laid() &&
         m_travelled + k_broken_out < m_corners[1].along;
}

auto Route::project(PlanarPoint place, float window) const -> Projection {
  constexpr float k_same_place = 1.0e-4F;
  float const furthest = std::min(length(), m_travelled + std::max(0.0F, window));
  Projection best{.along = m_travelled,
                  .aside = planar_length(place - point_at(m_travelled))};
  float best_squared = best.aside * best.aside;
  for (std::size_t next = 1; next < m_corners.size(); ++next) {
    auto const& [from, begins] = m_corners[next - 1U];
    auto const& [to, ends] = m_corners[next];
    if (ends < m_travelled || begins > furthest) {
      continue;
    }
    float const share = nearest_share(from, to, place);
    auto const off = place - (from + ((to - from) * share));
    float const off_squared = planar_dot(off, off);
    float const along =
        std::clamp(begins + ((ends - begins) * share), m_travelled, furthest);
    // Of two places as near as each other it has reached the one further on.
    if (off_squared + k_same_place < best_squared ||
        (off_squared <= best_squared + k_same_place && along > best.along)) {
      best_squared = off_squared;
      best.along = along;
    }
  }
  best.aside = std::sqrt(best_squared);
  return best;
}

void Route::advance_to(float along) {
  m_travelled = std::clamp(along, m_travelled, length());
}

auto Route::point_at(float along) const -> PlanarPoint {
  if (!is_laid()) {
    return {};
  }
  auto const next = std::ranges::lower_bound(m_corners, along, {}, &Corner::along);
  if (next == m_corners.begin()) {
    return next->at;
  }
  if (next == m_corners.end()) {
    return end();
  }
  auto const& before = *(next - 1);
  float const leg = next->along - before.along;
  float const share = leg > 1.0e-6F ? (along - before.along) / leg : 0.0F;
  return before.at + ((next->at - before.at) * share);
}

auto Route::tangent_at(float along) const -> PlanarPoint {
  for (std::size_t next = 1; next < m_corners.size(); ++next) {
    auto const leg = m_corners[next].at - m_corners[next - 1U].at;
    float const length = planar_length(leg);
    bool const lies_here =
        along <= m_corners[next].along || next + 1U == m_corners.size();
    if (lies_here && length > 1.0e-6F) {
      return leg * (1.0F / length);
    }
  }
  return {};
}

auto Route::next_corner_after(float along) const -> float {
  auto const next =
      std::ranges::upper_bound(m_corners, along + k_at_a_corner, {}, &Corner::along);
  return next != m_corners.end() ? next->along : length();
}

} // namespace Engine::Core
