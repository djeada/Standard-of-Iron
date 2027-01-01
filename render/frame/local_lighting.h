#pragma once

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <vector>

namespace Render {

inline constexpr std::size_t k_max_local_lights = 16;
inline constexpr std::size_t k_low_local_lights = 4;

struct LocalLight {
  QVector3D position;
  QVector3D color{1.0F, 0.72F, 0.42F};
  float radius = 6.0F;
  float intensity = 1.0F;
  bool casts_shadow = false;
};

[[nodiscard]] inline auto select_local_lights(const std::vector<LocalLight>& lights,
                                              const QVector3D& camera_position)
    -> std::array<LocalLight, k_max_local_lights> {

  struct Ranked {
    LocalLight light;
    float score = -1.0F;
  };

  std::array<Ranked, k_max_local_lights> ranked{};
  std::size_t filled = 0;

  for (const auto& source : lights) {
    LocalLight light = source;
    light.radius = std::max(light.radius, 0.01F);
    light.intensity = std::max(light.intensity, 0.0F);

    const float distance_squared =
        std::max((light.position - camera_position).lengthSquared(), 1.0F);
    const float score =
        light.intensity * light.radius * light.radius / distance_squared;

    if (filled == ranked.size() && score <= ranked[filled - 1].score) {
      continue;
    }

    std::size_t slot = filled;
    while (slot > 0 && score > ranked[slot - 1].score) {
      --slot;
    }
    if (slot >= ranked.size()) {
      continue;
    }

    const std::size_t last = std::min(filled, ranked.size() - 1);
    for (std::size_t i = last; i > slot; --i) {
      ranked[i] = ranked[i - 1];
    }
    ranked[slot] = Ranked{light, score};
    filled = std::min(filled + 1, ranked.size());
  }

  std::array<LocalLight, k_max_local_lights> result{};
  for (std::size_t i = 0; i < ranked.size(); ++i) {
    if (i < filled) {
      result[i] = ranked[i].light;
      continue;
    }
    result[i].radius = 0.0F;
    result[i].intensity = 0.0F;
  }
  return result;
}

// What the shaders are told, laid out as local_lighting.glsl declares it.
struct LocalLightingBlock {
  static constexpr std::size_t k_squares = 32;
  using Texel = std::array<float, 4>;

  std::array<Texel, k_max_local_lights> position_radius{};
  std::array<Texel, k_max_local_lights> color_intensity{};
  // Where the squares begin in x and z, how many there are to a metre, and how many
  // lights there are.
  Texel squares{};
  // Which of the lights reach into each square of the ground, a bit for each. Rows lie
  // along x and follow one another in z.
  std::array<std::array<std::uint16_t, k_squares>, k_squares> lights_near{};
};
static_assert(k_max_local_lights <= 16U, "a square has a bit for every light");

[[nodiscard]] inline auto pack_local_lights(
    const std::array<LocalLight, k_max_local_lights>& lights) -> LocalLightingBlock {
  LocalLightingBlock block{};
  std::size_t count = 0;
  float low_x = std::numeric_limits<float>::max();
  float low_z = low_x;
  float side = 0.0F;
  const auto for_each_lit = [&](const auto& visit) {
    for (const LocalLight& light : lights) {
      if (light.intensity > 0.0F && light.radius > 0.0F) {
        visit(light);
      }
    }
  };

  for_each_lit([&](const LocalLight& light) {
    block.position_radius[count] = {
        light.position.x(), light.position.y(), light.position.z(), light.radius};
    block.color_intensity[count] = {
        light.color.x(), light.color.y(), light.color.z(), light.intensity};
    ++count;
    low_x = std::min(low_x, light.position.x() - light.radius);
    low_z = std::min(low_z, light.position.z() - light.radius);
  });
  if (count == 0U) {
    return block;
  }
  for_each_lit([&](const LocalLight& light) {
    side = std::max({side,
                     light.position.x() + light.radius - low_x,
                     light.position.z() + light.radius - low_z});
  });

  constexpr auto k_squares = static_cast<int>(LocalLightingBlock::k_squares);
  const float per_metre = static_cast<float>(k_squares) / side;
  block.squares = {low_x, low_z, per_metre, static_cast<float>(count)};
  const auto square_of = [&](float metres) {
    return std::clamp(
        static_cast<int>(std::floor(metres * per_metre)), 0, k_squares - 1);
  };
  for (std::size_t i = 0; i < count; ++i) {
    const auto& [x, y, z, radius] = block.position_radius[i];
    const int first_x = square_of(x - radius - low_x);
    const int last_x = square_of(x + radius - low_x);
    const int last_z = square_of(z + radius - low_z);
    for (int row = square_of(z - radius - low_z); row <= last_z; ++row) {
      for (int column = first_x; column <= last_x; ++column) {
        block.lights_near[static_cast<std::size_t>(row)]
                         [static_cast<std::size_t>(column)] |=
            static_cast<std::uint16_t>(1U << i);
      }
    }
  }
  return block;
}

inline constexpr float k_local_light_fade_seconds = 0.35F;
inline constexpr float k_local_light_match_distance = 0.75F;

class LocalLightFader {
public:
  [[nodiscard]] auto update(const std::vector<LocalLight>& candidates,
                            const QVector3D& camera_position,
                            float animation_time,
                            std::size_t budget = k_max_local_lights,
                            std::optional<float> presentation_time = std::nullopt)
      -> std::array<LocalLight, k_max_local_lights> {
    // The camera keeps moving during a pause. A replay seek can rewind the
    // animation even while the presentation clock keeps moving forward.
    const float now = presentation_time.value_or(animation_time);
    const float delta = now - m_previous_time;
    // A still preview can show its first light without running either clock.
    const bool still_preview = !presentation_time && delta == 0.0F &&
                               std::ranges::none_of(m_slots, &Slot::occupied);
    const bool initialize = !m_has_previous_time ||
                            animation_time < m_previous_animation_time ||
                            delta < 0.0F || still_preview;
    if (initialize) {
      m_slots = {};
    }
    m_previous_time = now;
    m_previous_animation_time = animation_time;
    m_has_previous_time = true;

    // Rank and fade within the same budget the shader sees. Otherwise a
    // hidden light can already be at full strength when an earlier slot clears.
    budget = std::min(budget, m_slots.size());
    const auto ranked = select_local_lights(candidates, camera_position);
    const auto selected = std::span{ranked}.first(budget);
    const auto visible_slots = std::span{m_slots}.first(budget);
    // A lower quality tier must not leave live slots behind for a later upgrade.
    for (auto& hidden : std::span{m_slots}.subspan(budget)) {
      hidden = {};
    }
    std::array<bool, k_max_local_lights> claimed{};

    // Ranking follows the camera. Match the closest pairs first, so that a
    // fading source cannot steal a neighbouring flame's exact match.
    for (auto& slot : visible_slots) {
      slot.target = 0.0F;
    }
    for (std::size_t pair = 0; pair < budget; ++pair) {
      float nearest = k_local_light_match_distance * k_local_light_match_distance;
      Slot* match = nullptr;
      std::size_t source = 0;
      for (auto& slot : visible_slots) {
        if (!slot.occupied || slot.target != 0.0F) {
          continue;
        }
        for (std::size_t i = 0; i < selected.size(); ++i) {
          if (claimed[i] || selected[i].radius <= 0.0F ||
              selected[i].intensity <= 0.0F) {
            continue;
          }
          const float separation =
              (selected[i].position - slot.light.position).lengthSquared();
          if (separation < nearest || (match == nullptr && separation == nearest)) {
            nearest = separation;
            match = &slot;
            source = i;
          }
        }
      }
      if (match == nullptr) {
        break;
      }
      claimed[source] = true;
      match->light = selected[source];
      match->target = 1.0F;
    }

    for (std::size_t i = 0; i < selected.size(); ++i) {
      if (claimed[i] || selected[i].radius <= 0.0F || selected[i].intensity <= 0.0F) {
        continue;
      }
      for (auto& slot : visible_slots) {
        if (slot.occupied) {
          continue;
        }
        slot.occupied = true;
        slot.light = selected[i];
        slot.weight = 0.0F;
        slot.target = 1.0F;
        claimed[i] = true;
        break;
      }
    }

    const float step =
        initialize ? 1.0F : std::min(delta / k_local_light_fade_seconds, 1.0F);
    std::array<LocalLight, k_max_local_lights> result{};
    std::size_t emitted = 0;
    for (auto& slot : visible_slots) {
      if (!slot.occupied) {
        continue;
      }
      slot.weight = std::clamp(
          slot.weight + std::clamp(slot.target - slot.weight, -step, step), 0.0F, 1.0F);
      if (slot.weight <= 0.0F && slot.target <= 0.0F) {
        slot = Slot{};
        continue;
      }
      result[emitted] = slot.light;
      result[emitted].intensity = slot.light.intensity * slot.weight;
      ++emitted;
    }
    for (std::size_t i = emitted; i < result.size(); ++i) {
      result[i].radius = 0.0F;
      result[i].intensity = 0.0F;
    }
    return result;
  }

  void reset() noexcept {
    m_slots = {};
    m_previous_time = 0.0F;
    m_previous_animation_time = 0.0F;
    m_has_previous_time = false;
  }

private:
  struct Slot {
    LocalLight light;
    float weight = 0.0F;
    float target = 0.0F;
    bool occupied = false;
  };

  std::array<Slot, k_max_local_lights> m_slots{};
  float m_previous_time = 0.0F;
  float m_previous_animation_time = 0.0F;
  bool m_has_previous_time = false;
};

} // namespace Render
