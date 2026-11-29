#pragma once

#include <QVector3D>

#include <cstdint>

namespace Render::GL {

struct HumanoidPalette {
  QVector3D cloth;
  QVector3D skin;
  QVector3D leather;
  QVector3D leather_dark;
  QVector3D wood;
  QVector3D metal;
  QVector3D team_cloth;
};

auto make_skin_tone(std::uint32_t seed, float depth_bias = 0.0F) -> QVector3D;

auto make_humanoid_palette(const QVector3D& team_tint,
                           uint32_t seed) -> HumanoidPalette;

} // namespace Render::GL
