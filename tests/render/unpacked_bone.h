#pragma once

#include <QMatrix4x4>
#include <QQuaternion>
#include <QVector3D>

#include <cstdint>

#include "render/geom/packed_pose.h"

namespace TestPose {

// A bone the way creature_data.glsl reads it.
inline auto unpacked(const Render::GL::PoseTexel* bone) -> QMatrix4x4 {
  const auto share = [](std::uint16_t stored) {
    return static_cast<float>(stored) / 65535.0F;
  };
  const auto part = [&](std::uint16_t stored) {
    return share(stored) * 2.0F - 1.0F;
  };
  const Render::GL::PoseTexel& turn = bone[0];
  const Render::GL::PoseTexel& move = bone[1];
  const float longest = share(move[3]) * Render::GL::k_longest_move;
  QMatrix4x4 result;
  result.translate(QVector3D(part(move[0]), part(move[1]), part(move[2])) * longest);
  result.rotate(
      QQuaternion(part(turn[3]), part(turn[0]), part(turn[1]), part(turn[2])));
  return result;
}

} // namespace TestPose
