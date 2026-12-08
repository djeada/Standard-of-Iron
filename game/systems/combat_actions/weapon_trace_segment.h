#pragma once

#include <QVector3D>

#include <cstdint>

namespace Game::Systems::CombatActions {

struct WeaponTraceTimeSpan {
  float previous_normalized_time{0.0F};
  float current_normalized_time{0.0F};
};

enum class WeaponTraceSegmentSource : std::uint8_t {
  None = 0,
  AuthoredPose,
  BakedSocket,
};

struct WeaponTraceSegment {
  bool valid{false};
  WeaponTraceSegmentSource source{WeaponTraceSegmentSource::None};
  QVector3D previous_base{0.0F, 0.0F, 0.0F};
  QVector3D previous_tip{0.0F, 0.0F, 0.0F};
  QVector3D current_base{0.0F, 0.0F, 0.0F};
  QVector3D current_tip{0.0F, 0.0F, 0.0F};
  // The hand holding the weapon, which is the hand that is drawn holding it.
  QVector3D previous_grip{0.0F, 0.0F, 0.0F};
  QVector3D current_grip{0.0F, 0.0F, 0.0F};
  float radius{0.0F};
};

} // namespace Game::Systems::CombatActions
