#pragma once

#include <QVector3D>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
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

struct LocalLightingBlock {
  static constexpr std::size_t k_vec4_floats = 4;
  static constexpr std::size_t k_float_count =
      (k_max_local_lights * k_vec4_floats * 2) + k_vec4_floats;

  using Packed = std::array<float, k_float_count>;

  static constexpr std::size_t k_position_radius_offset = 0;
  static constexpr std::size_t k_color_intensity_offset =
      k_max_local_lights * k_vec4_floats;
  static constexpr std::size_t k_meta_offset = k_max_local_lights * k_vec4_floats * 2;
};

[[nodiscard]] inline auto
pack_local_lights_std140(const std::array<LocalLight, k_max_local_lights>& lights)
    -> LocalLightingBlock::Packed {
  LocalLightingBlock::Packed packed{};
  std::size_t active_count = 0;

  for (const auto& light : lights) {
    if (light.intensity <= 0.0F || light.radius <= 0.0F) {
      continue;
    }
    const std::size_t slot = active_count * LocalLightingBlock::k_vec4_floats;
    const std::size_t position_offset =
        LocalLightingBlock::k_position_radius_offset + slot;
    packed[position_offset + 0] = light.position.x();
    packed[position_offset + 1] = light.position.y();
    packed[position_offset + 2] = light.position.z();
    packed[position_offset + 3] = light.radius;

    const std::size_t color_offset =
        LocalLightingBlock::k_color_intensity_offset + slot;
    packed[color_offset + 0] = light.color.x();
    packed[color_offset + 1] = light.color.y();
    packed[color_offset + 2] = light.color.z();
    packed[color_offset + 3] = light.intensity;
    ++active_count;
  }

  packed[LocalLightingBlock::k_meta_offset] = static_cast<float>(active_count);
  return packed;
}

inline constexpr float k_local_light_fade_seconds = 0.35F;
inline constexpr float k_local_light_match_distance = 0.75F;

class LocalLightFader {
public:
  [[nodiscard]] auto update(const std::vector<LocalLight>& candidates,
                            const QVector3D& camera_position,
                            float elapsed_seconds,
                            std::size_t budget = k_max_local_lights)
      -> std::array<LocalLight, k_max_local_lights> {
    // A new map (or a replay seek) has no previous light field. Repainting
    // an existing instant, on the other hand, must not advance any fades.
    const bool initialize = !m_has_previous_time || elapsed_seconds < m_previous_time;
    if (initialize) {
      m_slots = {};
    }
    const float delta = elapsed_seconds - m_previous_time;
    m_previous_time = elapsed_seconds;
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
  bool m_has_previous_time = false;
};

} // namespace Render
