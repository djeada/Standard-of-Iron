#include "render/frame/seen_effects.h"

#include <algorithm>
#include <iterator>
#include <ranges>

#include "render/frame/camera_visibility.h"

namespace Render::GL {

auto mist_in_view(const std::vector<MistVolume>& banks,
                  const CameraVisibility& camera) -> std::vector<MistVolume> {
  // A bank is level, and fills whatever lies lower beside it.
  constexpr float k_lower_ground = 8.0F;
  std::vector<MistVolume> seen;
  std::ranges::copy_if(banks, std::back_inserter(seen), [&](const MistVolume& bank) {
    const MistRim rim = rim_of(bank);
    const float reach = bank.radius + rim.fringe + 0.5F * rim.ragged;
    return camera.is_band_visible(bank.start, bank.end, reach + k_lower_ground);
  });
  return seen;
}

void put_out_unseen(std::span<LocalLight> lights, const CameraVisibility& camera) {
  // Where a curse darkens the land, a flame holds back the dark a little further than
  // it shines (lantern_light() in post_composite.frag).
  constexpr float k_gloom_reach = 1.5F;
  constexpr float k_gloom_margin = 3.0F;
  for (LocalLight& light : lights) {
    if (!camera.is_position_visible(light.position,
                                    k_gloom_reach * light.radius + k_gloom_margin)) {
      light.intensity = 0.0F;
    }
  }
}

} // namespace Render::GL
