#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "render/frame/draw_commands.h"
#include "render/geom/texture_image.h"

namespace Render::GL {

// Whether nobody has scouted any of the land within `reach` of a place, to either side
// of it, so that all of it is drawn in greys. Reads the green of the mask, as
// visibility_mask.glsl does.
[[nodiscard]] inline auto lies_unscouted(const VisibilityMaskResources& visibility,
                                         float world_x,
                                         float world_z,
                                         float reach = 0.0F) -> bool {
  const TextureImage* const mask = visibility.enabled ? visibility.texture : nullptr;
  if (mask == nullptr || mask->empty() || !(visibility.tile_size > 0.0F)) {
    return false;
  }
  const auto cell_of = [&](float world, int cells) {
    return static_cast<int>(
        std::floor(world / visibility.tile_size + 0.5F * static_cast<float>(cells)));
  };
  const int width = mask->width();
  const int height = mask->height();
  const std::size_t stride = TextureImage::bytes_per_texel(mask->format());
  const auto unscouted = [&](int x, int z) {
    const std::size_t texel =
        static_cast<std::size_t>(z) * static_cast<std::size_t>(width) +
        static_cast<std::size_t>(x);
    return x >= 0 && x < width && z >= 0 && z < height &&
           mask->data()[texel * stride + 1U] == std::byte{0};
  };
  if (reach <= 0.0F) {
    return unscouted(cell_of(world_x, width), cell_of(world_z, height));
  }
  // The mask is blurred by a cell, so that every third one is enough. What lies beyond
  // the map does not count.
  constexpr int k_step = 3;
  const int last_x = std::min(cell_of(world_x + reach, width), width - 1);
  const int last_z = std::min(cell_of(world_z + reach, height), height - 1);
  for (int z = std::max(cell_of(world_z - reach, height), 0);; z += k_step) {
    for (int x = std::max(cell_of(world_x - reach, width), 0);; x += k_step) {
      if (!unscouted(std::min(x, last_x), std::min(z, last_z))) {
        return false;
      }
      if (x >= last_x) {
        break;
      }
    }
    if (z >= last_z) {
      break;
    }
  }
  return true;
}

} // namespace Render::GL
