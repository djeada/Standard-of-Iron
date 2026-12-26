#pragma once

#include <QVector3D>

#include "camera_easing.h"
#include "game/commander/commander_presentation_trace.h"

namespace Game::Systems {
struct CameraObstructionField;
}

namespace App::Core {

struct CommanderCameraInputs;

// The boom and the lens move in world metres. Keep these springs together so
// that a preview can advance a copy without changing the next real frame.
class CommanderCameraClearance {
public:
  static constexpr float k_body_radius = 0.28F;

  struct Course {
    QVector3D velocity{};
    float turn{0.0F};
  };

  [[nodiscard]] static auto
  swing_room(const Game::Systems::CameraObstructionField& obstruction,
             const QVector3D& pivot,
             const QVector3D& eye) -> float;

  // Resolve the desired eye, recording the clearance measurements and returning
  // the extra rise from shortening the boom. The rig controls the viewing angle.
  [[nodiscard]] auto resolve(const Game::Systems::CameraObstructionField& obstruction,
                             const CommanderCameraInputs& inputs,
                             const Course& course,
                             bool first_frame,
                             Game::Commander::CommanderCameraTrace& frame) -> float;

private:
  Spring<float> m_eye_lift{};
  Spring<float> m_ceiling_drop{};
  Spring<float> m_boom_share{};
};

} // namespace App::Core
