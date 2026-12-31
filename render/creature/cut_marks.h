#pragma once

#include <QVector4D>

#include <algorithm>
#include <cmath>

#include "game/core/component_combat.h"

namespace Render::Creature {

// One cut as a whole number that a float holds exactly: 4 bits for how far the edge
// was drawn, 5 for its slant, 7 for its height and 7 for its bearing. Nought is no cut.
// assets/shaders/include/body_cuts.glsl takes it apart again.
inline constexpr float k_highest_cut_metres = 2.2F;

[[nodiscard]] inline auto
packed_cut(const Engine::Core::CutMarksPresentationComponent::Cut& cut) -> float {
  auto const share_of = [](float value, float steps) {
    return std::floor(std::clamp(value, 0.0F, 1.0F) * steps + 0.5F);
  };
  auto const turn = [](float degrees, float round) {
    float const share = degrees / round;
    return share - std::floor(share);
  };
  float const drawn = 1.0F + share_of(cut.drawn, 14.0F);
  float const slant =
      std::fmod(share_of(turn(cut.slant_degrees, 180.0F), 32.0F), 32.0F);
  float const height = share_of(cut.height / k_highest_cut_metres, 127.0F);
  float const bearing =
      std::fmod(share_of(turn(cut.bearing_degrees, 360.0F), 128.0F), 128.0F);
  return drawn + (16.0F * (slant + (32.0F * (height + (128.0F * bearing)))));
}

[[nodiscard]] inline auto
packed_cuts(const Engine::Core::CutMarksPresentationComponent* marks) -> QVector4D {
  QVector4D packed;
  if (marks == nullptr) {
    return packed;
  }
  auto const shown = marks->shown();
  for (std::size_t i = 0; i < shown.size(); ++i) {
    packed[static_cast<int>(i)] = packed_cut(shown[i]);
  }
  return packed;
}

} // namespace Render::Creature
