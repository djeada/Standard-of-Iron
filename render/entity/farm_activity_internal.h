#pragma once

#include <cmath>
#include <cstdint>

#include "render/entity/civilian_actor.h"
#include "render/entity/farm_activity.h"

namespace Render::GL::farm_activity_detail {

inline constexpr float k_tend_cycle_seconds = 2.6F;
inline constexpr float k_reap_cycle_seconds = 2.2F;
inline constexpr float k_kneel_cycle_seconds = 3.0F;
inline constexpr float k_idle_cycle_seconds = 8.0F;
inline constexpr float k_soil_y = 0.035F;

inline constexpr float k_lane_jitter = 0.03F;

[[nodiscard]] inline auto salt(std::uint32_t seed, std::uint32_t tag) -> std::uint32_t {
  return ambient_hash(seed ^ (tag * 0x9E3779B9U));
}

[[nodiscard]] inline auto unit(std::uint32_t hash) -> float {
  return static_cast<float>(hash & 0xFFFFU) / 65536.0F;
}

[[nodiscard]] inline auto field_seed(std::uint64_t id) -> std::uint32_t {
  return ambient_hash(static_cast<std::uint32_t>(id) ^
                      static_cast<std::uint32_t>(id >> 32U));
}

[[nodiscard]] inline auto fract(float value) -> float {
  return value - std::floor(value);
}

struct GathererPlan {
  float bundle{0.0F};
  float lift{0.0F};
  float drop{0.0F};
  float walk_speed{0.0F};
  float offset_fraction{0.0F};
  float bundle_z{0.0F};
  bool hatted{true};
};

[[nodiscard]] auto gatherer_plan(std::uint64_t field_id) -> GathererPlan;
[[nodiscard]] auto sample_gatherer(const GathererPlan& plan,
                                   float trip_metres,
                                   float time) -> FarmGathererBeat;

} // namespace Render::GL::farm_activity_detail
