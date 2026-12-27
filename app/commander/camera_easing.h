#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numeric>
#include <optional>

// How the lens moves: on a spring to where it should be, and out of the way of
// what is coming.
namespace App::Core {

template <typename Value>
void critically_damped_step(
    Value& value, Value& velocity, const Value& target, float omega, float dt) {
  float const step = omega * std::max(dt, 0.0F);
  float const decay =
      1.0F / (1.0F + step + (0.48F * step * step) + (0.235F * step * step * step));
  Value const change = value - target;
  Value const pull = (velocity + (omega * change)) * std::max(dt, 0.0F);
  velocity = (velocity - (omega * pull)) * decay;
  value = target + ((change + pull) * decay);
}

// A value pulled to where it should be by a critically damped spring: it gets
// there as fast as it can without ever going past.
template <typename Value>
struct Spring {
  Value value{};
  Value velocity{};

  void pull(const Value& target, float omega, float dt) {
    critically_damped_step(value, velocity, target, omega, dt);
  }
};

// Narrows the place between `there` and `not_there` where `holds` turns false,
// and returns the last one found where it still holds.
template <typename Holds>
auto last_that_holds(float there, float not_there, Holds&& holds) -> float {
  constexpr int k_halvings = 5;
  for (int step = 0; step < k_halvings; ++step) {
    float const middle = std::midpoint(there, not_there);
    (holds(middle) ? there : not_there) = middle;
  }
  return there;
}

// What a value will have to be, and how soon.
struct Due {
  float value{0.0F};
  float seconds{0.0F};
};

inline constexpr int k_foresight_looks = 5;
inline constexpr float k_foresight_seconds = 0.60F;
using Foresight = std::array<Due, k_foresight_looks + 1>;

// What is asked for `now`, and what `value_at` will ask for in the moments ahead. A
// sudden change is due when it comes and not at the next look.
template <typename ValueAt>
auto foresee(float now, ValueAt&& value_at) -> Foresight {
  // What is there already is met in this time, as far as it can wait at all.
  constexpr float k_already_there = 0.20F;
  constexpr float k_stride =
      k_foresight_seconds / static_cast<float>(k_foresight_looks);
  Foresight ahead;
  ahead.front() = {.value = now, .seconds = k_already_there};
  float before = now;
  for (int look = 1; look <= k_foresight_looks; ++look) {
    float const from = k_stride * static_cast<float>(look - 1);
    float const until = k_stride * static_cast<float>(look);
    float const value = value_at(until);
    float const close_enough = std::max(0.02F, 0.1F * std::abs(value - before));
    bool const changed = std::abs(value - before) > close_enough;
    ahead[static_cast<std::size_t>(look)] = {
        .value = value,
        .seconds = changed ? last_that_holds(from,
                                             until,
                                             [&](float at) {
                                               return std::abs(value_at(at) - value) >
                                                      close_enough;
                                             })
                           : until};
    before = value;
  }
  return ahead;
}

// Which way a value has to give when what lies ahead asks for it.
enum class Gives {
  Up,
  Down,
};

// Takes `eased` the gentlest way there is to be at rest at each thing `ahead` by its
// time. It is never more than `slack` short of what is asked now, and goes back at
// leisure.
inline void keep_ahead(
    Spring<float>& eased, Gives gives, float slack, const Foresight& ahead, float dt) {
  constexpr float k_stop_omega = 12.0F;
  constexpr float k_way_back_omega = 5.0F;
  // Any sooner would be a cut.
  float const soonest = 3.0F * dt;
  float const way = gives == Gives::Up ? 1.0F : -1.0F;
  float furthest = ahead.front().value;
  std::optional<float> effort;
  for (auto const& due : ahead) {
    furthest = way * due.value > way * furthest ? due.value : furthest;
    float const left = way * (due.value - eased.value);
    if (left > 0.0F) {
      float const seconds = std::max(due.seconds, soonest);
      float const needed =
          ((6.0F * left / seconds) - (4.0F * way * eased.velocity)) / seconds;
      effort = std::max(effort.value_or(needed), needed);
    }
  }
  if (effort) {
    // As fast as that takes, but able to stop where the last of them wants it.
    eased.velocity = way * std::min((way * eased.velocity) + (*effort * dt),
                                    way * (furthest - eased.value) / soonest);
    eased.value += eased.velocity * dt;
  } else {
    bool const still_giving = way * eased.velocity > 0.0F;
    eased.pull(furthest, still_giving ? k_stop_omega : k_way_back_omega, dt);
  }
  float const least = ahead.front().value - (way * slack);
  if (way * eased.value < way * least) {
    eased = {.value = least};
  }
}

} // namespace App::Core
