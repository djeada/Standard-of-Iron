#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "game/map/terrain_service.h"
#include "game/map/visibility_service.h"
#include "render/ground/building_ground.h"

namespace Render::Ground {

// A tomb can mark permanently blighted ground without creating a recruiting
// shrine. Ordinary tombs use the default prop radius and can still be purified.
[[nodiscard]] inline auto graveyard_blight(const Game::Map::TerrainService& terrain)
    -> std::vector<ShrineCorruptionCircle> {
  std::vector<ShrineCorruptionCircle> result;
  using Game::Map::WorldProp;
  for (const auto& prop : terrain.authored_world_props()) {
    if (prop.type != WorldProp::Type::Mausoleum || prop.radius <= WorldProp{}.radius) {
      continue;
    }
    const auto [x, z] = terrain.world_prop_world_xz(prop);
    result.push_back(
        {.x = x,
         .z = z,
         .radius = prop.radius,
         .seed = terrain.biome_settings().seed ^ static_cast<std::uint32_t>(prop.id)});
  }
  return result;
}

[[nodiscard]] inline auto
corruption_smoothstep(float edge0, float edge1, float x) noexcept -> float {
  if (std::abs(edge1 - edge0) <= 1e-5F) {
    return x >= edge1 ? 1.0F : 0.0F;
  }
  const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

[[nodiscard]] inline auto
corruption_border_wobble(float wx, float wz, std::uint32_t seed) noexcept -> float {
  const float phase = static_cast<float>(seed & 0x3FFU) * 0.017F;
  const float w1 = std::sin(wx * 0.34F + wz * 0.27F + phase);
  const float w2 = std::cos(wx * 0.19F - wz * 0.41F - phase * 1.7F);
  return (w1 * 0.65F + w2 * 0.35F) * 1.35F;
}

[[nodiscard]] inline auto evaluate_live_shrine_corruption(
    float wx,
    float wz,
    std::span<const ShrineCorruptionCircle> circles,
    std::span<const ShrinePulseWave> pulses) noexcept -> float {
  float live_value = 0.0F;
  for (const auto& circle : circles) {
    const float d = std::hypot(wx - circle.x, wz - circle.z);
    if (d > circle.radius + 3.0F) {
      continue;
    }
    const float wobble = corruption_border_wobble(wx, wz, circle.seed);
    float c = 1.0F - corruption_smoothstep(
                         circle.radius - 3.4F, circle.radius + 0.9F, d + wobble);
    for (const auto& pulse : pulses) {
      if (pulse.purifying) {
        continue;
      }
      if (std::hypot(pulse.x - circle.x, pulse.z - circle.z) <= 1.0F) {
        const float wave_r = pulse.progress * (circle.radius + 2.5F);
        c *= 1.0F - corruption_smoothstep(wave_r - 1.6F, wave_r + 2.2F, d);
      }
    }
    live_value = std::max(live_value, c);
  }

  for (const auto& pulse : pulses) {
    if (!pulse.purifying) {
      continue;
    }
    const float d = std::hypot(wx - pulse.x, wz - pulse.z);
    if (d > pulse.radius + 3.0F) {
      continue;
    }
    const float wobble = corruption_border_wobble(wx, wz, pulse.seed);
    const float prior =
        1.0F -
        corruption_smoothstep(pulse.radius - 3.4F, pulse.radius + 0.9F, d + wobble);
    const float wave_r = pulse.progress * (pulse.radius + 3.4F);
    // The altar goes dark on capture. The wave then cleanses the ground
    // around it, even if the victory camera holds on the first frame.
    const float outside_altar = corruption_smoothstep(2.6F, 4.0F, d);
    const float unhealed_outside_wave =
        outside_altar * corruption_smoothstep(wave_r - 2.2F, wave_r + 1.4F, d);
    live_value = std::max(live_value, prior * unhealed_outside_wave);
  }

  return std::clamp(live_value, 0.0F, 1.0F);
}

inline auto update_perceived_corruption_grid(
    int width,
    int height,
    float tile_size,
    std::span<const ShrineCorruptionCircle> circles,
    std::span<const ShrinePulseWave> pulses,
    const Game::Map::VisibilityService* visibility,
    bool fog_filter_enabled,
    std::vector<float>& perceived,
    std::span<const ShrineCorruptionCircle> graveyards = {}) -> bool {
  if (width <= 0 || height <= 0) {
    return false;
  }
  const std::size_t count =
      static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  bool changed = false;
  if (perceived.size() != count) {
    perceived.assign(count, 0.0F);
    changed = true;
  }

  const bool use_fog =
      fog_filter_enabled && visibility != nullptr && visibility->is_initialized();
  const auto snap = use_fog ? visibility->snapshot_ptr() : nullptr;

  if (circles.empty() && pulses.empty() && graveyards.empty()) {
    for (int z = 0; z < height; ++z) {
      const float wz =
          (static_cast<float>(z) - (static_cast<float>(height) * 0.5F - 0.5F)) *
          tile_size;
      for (int x = 0; x < width; ++x) {
        const std::size_t idx =
            static_cast<std::size_t>(z) * static_cast<std::size_t>(width) +
            static_cast<std::size_t>(x);
        if (perceived[idx] <= 1e-4F) {
          continue;
        }
        const float wx =
            (static_cast<float>(x) - (static_cast<float>(width) * 0.5F - 0.5F)) *
            tile_size;
        if (snap == nullptr || snap->is_visible_world(wx, wz)) {
          perceived[idx] = 0.0F;
          changed = true;
        }
      }
    }
    return changed;
  }

  for (int z = 0; z < height; ++z) {
    const float wz =
        (static_cast<float>(z) - (static_cast<float>(height) * 0.5F - 0.5F)) *
        tile_size;
    for (int x = 0; x < width; ++x) {
      const float wx =
          (static_cast<float>(x) - (static_cast<float>(width) * 0.5F - 0.5F)) *
          tile_size;
      const bool visible = snap == nullptr || snap->is_visible_world(wx, wz);
      if (!visible && (graveyards.empty() || !snap->is_explored_world(wx, wz))) {
        continue;
      }
      const std::size_t idx =
          static_cast<std::size_t>(z) * static_cast<std::size_t>(width) +
          static_cast<std::size_t>(x);
      // Scouted terrain shows its permanent blight. Only direct sight can
      // reveal a new shrine or the cleansing of an old one.
      float target = visible ? evaluate_live_shrine_corruption(wx, wz, circles, pulses)
                             : perceived[idx];
      if (!graveyards.empty()) {
        target =
            std::max(target, evaluate_live_shrine_corruption(wx, wz, graveyards, {}));
      }
      if (std::abs(perceived[idx] - target) > 1e-3F) {
        perceived[idx] = target;
        changed = true;
      }
    }
  }
  return changed;
}

} // namespace Render::Ground
