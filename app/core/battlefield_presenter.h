#pragma once

#include <vector>

#include "app/core/motion_track.h"
#include "game/core/entity_id.h"
#include "scene/camera.h"

namespace Render::GL {
class FogRenderer;
class RainRenderer;
class Renderer;
} // namespace Render::GL

namespace App::Core {

struct BattlefieldLook;
struct PresentationFrame;

// The render thread's side of the hand-over: takes a PresentationFrame and sets up the
// renderer for one picture from it. Nothing else may change the renderer while a match
// is being drawn.
class BattlefieldPresenter {
public:
  struct Stage {
    Render::GL::Renderer* renderer{nullptr};
    Render::GL::FogRenderer* fog{nullptr};
    Render::GL::RainRenderer* rain{nullptr};
  };

  struct Target {
    int pixel_width{0};
    int pixel_height{0};
    MotionTrack::Clock::time_point moment;
  };

  void bind(const Stage& stage);
  void present(const PresentationFrame& frame, const Target& target);

  [[nodiscard]] auto camera() const -> const Render::GL::Camera& { return m_camera; }

private:
  void present_view(const PresentationFrame& frame,
                    const PresentedMotion& motion,
                    const Target& target);
  void present_look(const BattlefieldLook& look, const PresentedMotion& motion);

  Stage m_stage;
  Render::GL::Camera m_camera;
  std::vector<Engine::Core::EntityID> m_selected_ids;
};

} // namespace App::Core
