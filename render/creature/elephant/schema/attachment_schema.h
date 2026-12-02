#pragma once

#include <QVector3D>

namespace Render::GL {

struct HowdahAttachmentFrame {
  QVector3D howdah_center;
  QVector3D seat_position;
  QVector3D seat_forward;
  QVector3D seat_right;
  QVector3D seat_up;
  QVector3D ground_offset;
};

} // namespace Render::GL
