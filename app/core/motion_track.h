#pragma once

#include <QVector3D>

#include <array>
#include <chrono>
#include <cstddef>
#include <optional>

#include "game/core/entity_id.h"

namespace App::Core {

struct PresentedCommanderPose {
  Engine::Core::EntityID entity_id{0};
  QVector3D position{0.0F, 0.0F, 0.0F};
  float yaw{0.0F};
  float lift{0.0F};
};

// Everything on screen that moves without a break, at one moment: the camera, the
// commander it may be following, and the clock the animations run on.
struct PresentedMotion {
  QVector3D eye;
  QVector3D target;
  float fov_degrees{45.0F};
  float animation_time{0.0F};
  std::optional<PresentedCommanderPose> commander;
};

// The last few simulation ticks of that motion.
//
// The simulation steps at a fixed rate and frames are drawn at another. A frame that
// shows the newest tick moves the view by no step, by one or by two, and the picture
// shudders however fast it is drawn. A frame that asks this track where the view stood
// at the frame's own moment moves by exactly the time that passed.
class MotionTrack {
public:
  using Clock = std::chrono::steady_clock;

  static constexpr std::size_t k_samples = 8;
  // How long a late tick may be covered by carrying the last movement on.
  static constexpr std::chrono::milliseconds k_max_coast{17};

  // A cut, or a leap no camera could fly, forgets what came before: the new view is
  // shown at once and nothing is drawn halfway between two places.
  void record(Clock::time_point at, const PresentedMotion& motion, bool cut = false);
  void clear() noexcept { m_count = 0; }

  [[nodiscard]] auto empty() const noexcept -> bool { return m_count == 0; }
  [[nodiscard]] auto latest() const -> const PresentedMotion&;
  [[nodiscard]] auto latest_time() const -> Clock::time_point;
  [[nodiscard]] auto at(Clock::time_point moment) const -> PresentedMotion;

private:
  struct Sample {
    Clock::time_point at;
    PresentedMotion motion;
  };

  [[nodiscard]] auto sample(std::size_t age) const -> const Sample&;
  [[nodiscard]] static auto jumped(const PresentedMotion& from,
                                   const PresentedMotion& to) -> bool;
  [[nodiscard]] static auto blend(const PresentedMotion& from,
                                  const PresentedMotion& to,
                                  float amount) -> PresentedMotion;

  std::array<Sample, k_samples> m_samples{};
  std::size_t m_newest{0};
  std::size_t m_count{0};
};

// How far behind the present a frame has to look so that the tick it needs has
// arrived: one tick period, plus what a tick has lately taken to compute.
class PresentationDelay {
public:
  using Duration = MotionTrack::Clock::duration;

  explicit PresentationDelay(Duration tick_period)
      : m_tick_period(tick_period) {}

  void observe_tick_cost(Duration cost);
  [[nodiscard]] auto value() const -> Duration;

private:
  Duration m_tick_period;
  Duration m_tick_cost{Duration::zero()};
  // The most expensive one since then, and how many there were.
  Duration m_recent_peak{Duration::zero()};
  int m_ticks_below{0};
};

// The track, and how far behind the present to read it. Without a delay the newest tick
// is shown: that is for a caller that steps the clock itself, as a film does.
struct PacedMotion {
  MotionTrack track;
  std::optional<MotionTrack::Clock::duration> delay;

  [[nodiscard]] auto
  shown_at(MotionTrack::Clock::time_point now) const -> PresentedMotion {
    if (track.empty()) {
      return {};
    }
    return delay.has_value() ? track.at(now - *delay) : track.latest();
  }
};

} // namespace App::Core
