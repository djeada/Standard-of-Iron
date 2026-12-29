#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numbers>
#include <vector>

namespace App::Core::Tactics {

// Each bearing is one engaged squad, measured clockwise from world +Z.
// A pair can threaten a pincer, but can never close the ring on its own.
enum class Pressure : std::uint8_t { Front, Pincer, Surrounded };

inline auto pressure(std::vector<float>& bearings) -> Pressure {
  if (bearings.size() < 2) {
    return Pressure::Front;
  }
  std::sort(bearings.begin(), bearings.end());
  float widest_gap = 360.0F - (bearings.back() - bearings.front());
  for (std::size_t i = 1; i < bearings.size(); ++i) {
    widest_gap = std::max(widest_gap, bearings[i] - bearings[i - 1]);
  }
  if (bearings.size() >= 3 && widest_gap <= 165.0F) {
    return Pressure::Surrounded;
  }
  return widest_gap <= 250.0F ? Pressure::Pincer : Pressure::Front;
}

inline auto bearing(float dx, float dz) -> float {
  return std::atan2(dx, dz) * (180.0F / std::numbers::pi_v<float>);
}

inline auto flank(float approach, float facing) -> bool {
  return std::abs(std::remainder(approach - facing, 360.0F)) >= 70.0F;
}

enum class Signal : std::uint8_t {
  None,
  Wavering,
  Flanked,
  Encircled,
  Routed,
  Closing,
  Trapped,
  Routing
};

struct Notice {
  Signal signal = Signal::None;
  int opponent = -1;
};

// Latch state per formation. A second squad in the same melee must not
// repeat the same announcement. Urgent warnings can interrupt a success.
class Announcer {
public:
  void advance(float dt) {
    m_elapsed += std::max(dt, 0.0F);
    m_next = {};
    m_seen.clear();
  }

  void observe(std::uint64_t id, Signal signal, int opponent) {
    if (signal == Signal::None || signal == Signal::Wavering) {
      return;
    }
    m_seen[id] = signal;
    if (auto it = m_previous.find(id);
        it != m_previous.end() && it->second >= signal) {
      return;
    }
    if (signal <= m_next.signal ||
        (m_elapsed < m_busy_until && signal <= m_last) ||
        (m_cooldowns.contains(signal) && m_elapsed < m_cooldowns.at(signal))) {
      return;
    }
    m_next = {signal, opponent};
  }

  auto finish() -> Notice {
    m_previous.swap(m_seen);
    if (m_next.signal != Signal::None) {
      m_last = m_next.signal;
      m_busy_until = m_elapsed + 4.0F;
      m_cooldowns[m_last] = m_elapsed + 15.0F;
    }
    return m_next;
  }

private:
  float m_elapsed = 0.0F;
  float m_busy_until = 0.0F;
  Signal m_last = Signal::None;
  Notice m_next;
  std::map<std::uint64_t, Signal> m_previous;
  std::map<std::uint64_t, Signal> m_seen;
  std::map<Signal, float> m_cooldowns;
};

} // namespace App::Core::Tactics
