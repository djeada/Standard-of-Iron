#pragma once

#include <QVector3D>

#include <algorithm>
#include <cmath>

#include "render/entity/building_archetype_desc.h"
#include "render/entity/building_ornaments.h"

namespace Render::GL::Fortification {

// Keep the full footprint of the pier, so a wall meeting it never sees
// daylight. Wider gate towers break the vertical joint on alternate courses.
inline void add_stone_shaft(BuildingArchetypeDesc& desc,
                            float x,
                            float half,
                            float bottom,
                            float top,
                            const QVector3D& stone) {
  const int courses = std::max(1, static_cast<int>(std::lround((top - bottom) / .56F)));
  const float rise = (top - bottom) / static_cast<float>(courses);
  for (int i = 0; i < courses; ++i) {
    const float y = bottom + (static_cast<float>(i) + .5F) * rise;
    const auto block = [&](float left, float right, int salt) {
      desc.add_box({x + (left + right) * .5F, y, 0},
                   {(right - left) * .5F, rise * .5F, half},
                   weathered(stone, i * 7 + salt, .065F),
                   k_building_state_mask_intact);
    };
    if (half < .60F) {
      block(-half, half, 1);
    } else {
      const float joint = (i % 2 == 0 ? .29F : -.29F) * half;
      block(-half, joint, 1);
      block(joint, half, 2);
    }
  }
}

} // namespace Render::GL::Fortification
