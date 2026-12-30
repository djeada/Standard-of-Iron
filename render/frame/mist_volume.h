#pragma once

#include <QVector3D>

#include <algorithm>

namespace Render {

struct MistVolume {
  enum class Kind : int {
    WaterMist = 0,
    Miasma = 1
  };

  QVector3D start;
  QVector3D end;
  float radius = 4.0F;
  float strength = 0.5F;
  Kind kind = Kind::WaterMist;
  // How far it rises. Without one it rises as far as is usual for its kind.
  float ceiling = 0.0F;

  auto operator==(const MistVolume&) const -> bool = default;
};

// How a bank ends: `fringe` metres past its radius, give or take half of `ragged`.
struct MistRim {
  float ceiling;
  float fringe;
  float ragged;
};

// A miasma bank thins out over a share of its own radius, not a fixed few metres: a
// sixteen-metre cloud that stopped within 3.6 m read as a white disc with a hard rim on
// open grass. Its edge also frays further than a river's.
[[nodiscard]] inline auto rim_of(const MistVolume& mist) -> MistRim {
  constexpr float k_fringe = 3.6F;
  if (mist.kind == MistVolume::Kind::WaterMist) {
    return {.ceiling = mist.ceiling > 0.0F ? mist.ceiling : 1.7F,
            .fringe = k_fringe,
            .ragged = 3.2F};
  }
  const float fringe = std::max(k_fringe, 0.55F * mist.radius);
  return {.ceiling = mist.ceiling > 0.0F ? mist.ceiling : 2.8F,
          .fringe = fringe,
          .ragged = 2.2F * fringe};
}

inline constexpr int k_max_mist_volumes = 24;

struct GroundFogSettings {
  float floor_y = 0.0F;
  float ceiling_y = 0.0F;
  float strength = 0.0F;
};

} // namespace Render
