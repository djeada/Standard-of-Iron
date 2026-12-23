#pragma once

#include <QVector3D>

namespace Render {

// The air a blade went through from one instant to a later one, and how much
// light is left there at each of the two: none at 0.
struct BladeSlice {
  QVector3D from_base;
  QVector3D from_tip;
  QVector3D to_base;
  QVector3D to_tip;
  float from_light{0.0F};
  float to_light{0.0F};
};

} // namespace Render
