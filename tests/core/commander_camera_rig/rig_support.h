#pragma once

#include <cmath>
#include <limits>

#include "animation/rig/humanoid_proportions.h"
#include "app/commander/commander_camera_rig.h"
#include "core/component_commander.h"
#include "scene/camera.h"

namespace TestSupport::CommanderCamera {

using App::Core::CommanderCameraInputs;
using App::Core::CommanderCameraRig;
using Engine::Core::FightContext;
using Game::Commander::CommanderFramingState;

// How large commanders are drawn (render_scale in their troop files). The shot is
// laid out in his own metres, so the tests measure in those.
inline constexpr float k_commander_scale = 0.62F;
inline constexpr float k_commander_height =
    Render::GL::HumanProportions::TOTAL_HEIGHT * k_commander_scale;

inline auto default_inputs() -> CommanderCameraInputs {
  CommanderCameraInputs inputs;
  inputs.dt = 1.0F / 60.0F;
  inputs.commander_scale = k_commander_scale;
  inputs.fight_context = FightContext::None;
  return inputs;
}

inline void settle(CommanderCameraRig& rig,
                   Render::GL::Camera& camera,
                   const CommanderCameraInputs& inputs,
                   int steps = 240) {
  for (int i = 0; i < steps; ++i) {
    rig.update(camera, inputs);
  }
}

[[nodiscard]] inline auto
screen_fraction_y(const Game::Commander::CommanderCameraTrace& trace,
                  const QVector3D& world,
                  float aspect) -> float {
  QVector3D const forward = (trace.target_resolved - trace.eye_resolved).normalized();
  QVector3D const right =
      QVector3D::crossProduct(forward, QVector3D(0.0F, 1.0F, 0.0F)).normalized();
  QVector3D const up = QVector3D::crossProduct(right, forward);
  QVector3D const offset = world - trace.eye_resolved;
  float const depth = QVector3D::dotProduct(offset, forward);
  if (depth <= 1.0e-4F) {
    return std::numeric_limits<float>::quiet_NaN();
  }
  float const half = std::tan(trace.fov * 0.5F * 0.017453292519943295F);
  static_cast<void>(aspect);
  float const ndc_y = (QVector3D::dotProduct(offset, up) / depth) / half;
  return 0.5F - (ndc_y * 0.5F);
}

} // namespace TestSupport::CommanderCamera
