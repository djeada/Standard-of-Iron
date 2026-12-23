#pragma once

#include <QVector3D>

#include <vector>

#include "formation_frame.h"

namespace Game::Formation::planning {

// The ground that is taken already.
class FootprintClaims {
public:
  FootprintClaims(const FrameAxes& axes, float gap);

  [[nodiscard]] auto
  is_free(const QVector3D& point, float half_width, float half_depth) const -> bool;

  void claim(const QVector3D& point, float half_width, float half_depth);

private:
  // Along the axes of the formation.
  struct Claim {
    float across{0.0F};
    float along{0.0F};
    float half_width{0.0F};
    float half_depth{0.0F};
  };

  std::vector<Claim> m_claims;
  FrameAxes m_axes;
  float m_gap{0.0F};
};

} // namespace Game::Formation::planning
