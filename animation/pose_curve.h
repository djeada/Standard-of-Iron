#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <functional>
#include <span>

namespace Animation {

[[nodiscard]] constexpr auto pose_arc(float amount) noexcept -> float {
  return 4.0F * amount * (1.0F - amount);
}

struct StepSample {
  float travel;
  float lift;
};

// Feed in eased progress, increasing on the way out and decreasing on return.
// Lift the sole before moving it forward and finish the stride as it lands.
[[nodiscard]] constexpr auto plant_step(float progress) noexcept -> StepSample {
  float const t = std::clamp(progress, 0.0F, 1.0F);
  return {t * t * (3.0F - 2.0F * t), pose_arc(t)};
}

// All channels of a pose share the same interval and Hermite basis. The keys
// must outlive the sampler and have strictly increasing phases.
template <typename Key>
class PoseCurveSample {
public:
  PoseCurveSample(std::span<const Key> keys, float phase)
      : keys_(keys) {
    assert(keys.size() >= 2);
    phase = std::clamp(phase, keys.front().phase, keys.back().phase);
    while (end_ + 1 < keys.size() && phase > keys[end_].phase) {
      ++end_;
    }
    width_ = keys[end_].phase - keys[end_ - 1].phase;
    float const t = (phase - keys[end_ - 1].phase) / width_;
    float const t2 = t * t;
    float const t3 = t2 * t;
    start_value_ = 2.0F * t3 - 3.0F * t2 + 1.0F;
    start_slope_ = (t3 - 2.0F * t2 + t) * width_;
    end_value_ = -2.0F * t3 + 3.0F * t2;
    end_slope_ = (t3 - t2) * width_;
  }

  template <typename Channel>
  [[nodiscard]] auto operator()(Channel&& channel) const -> float {
    auto value = [&](std::size_t i) {
      return std::invoke(channel, keys_[i]);
    };
    float const start = value(end_ - 1);
    float const end = value(end_);
    float const slope = (end - start) / width_;
    float left = 0.0F;
    if (end_ > 1) {
      float const before = keys_[end_ - 1].phase - keys_[end_ - 2].phase;
      left = tangent((start - value(end_ - 2)) / before, slope, before, width_);
    }
    float right = 0.0F;
    if (end_ + 1 < keys_.size()) {
      float const after = keys_[end_ + 1].phase - keys_[end_].phase;
      right = tangent(slope, (value(end_ + 1) - end) / after, width_, after);
    }
    return start_value_ * start + start_slope_ * left + end_value_ * end +
           end_slope_ * right;
  }

private:
  // Keep the curve flat at extrema, including transitions into a held pose.
  static auto tangent(float a, float b, float before, float after) -> float {
    if (a * b <= 0.0F) {
      return 0.0F;
    }
    float const w1 = 2.0F * after + before;
    float const w2 = after + 2.0F * before;
    return (w1 + w2) / (w1 / a + w2 / b);
  }

  std::span<const Key> keys_;
  std::size_t end_{1};
  float width_;
  float start_value_;
  float start_slope_;
  float end_value_;
  float end_slope_;
};

template <typename Key, std::size_t N, typename Channel>
[[nodiscard]] auto sample_pose_channel(const std::array<Key, N>& keys,
                                       float phase,
                                       Channel channel) -> float {
  static_assert(N >= 2);
  return PoseCurveSample<Key>{keys, phase}(channel);
}

} // namespace Animation
