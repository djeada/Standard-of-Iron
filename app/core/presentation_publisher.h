#pragma once

#include <QVector3D>

#include <memory>
#include <optional>

#include "app/core/battlefield_look.h"
#include "app/core/motion_track.h"
#include "app/world/focus_tracker.h"
#include "app/world/targeting_presentation.h"

class HoverTracker;

namespace App::Session {
class EnvironmentRuntime;
}

namespace App::ViewModels {
class ActivityViewModel;
class CommanderViewModel;
} // namespace App::ViewModels

namespace App::Core {

struct ClientContext;
class OrderFeedbackPresenter;
struct PresentationFrame;

// The simulation side of BattlefieldPresenter. Only acquire() is called by
// the render thread. A frame's overlays and motion are published together.
class PresentationPublisher {
public:
  explicit PresentationPublisher(const ClientContext& client);

  void begin_tick(MotionTrack::Clock::time_point at) { m_tick_time = at; }
  void finish_tick();
  void record_motion(const ViewModels::CommanderViewModel& commander);

  [[nodiscard]] auto look() -> BattlefieldLook& { return m_look; }
  [[nodiscard]] auto motion() const -> const PacedMotion& { return m_motion; }

  // `led_commander` is the one the player leads in person, or nobody.
  void refresh_focus(ViewModels::ActivityViewModel& activity,
                     Engine::Core::EntityID led_commander);
  void update_targets(float dt,
                      ViewModels::ActivityViewModel& activity,
                      Engine::Core::EntityID led_commander,
                      const Session::EnvironmentRuntime& environment,
                      const HoverTracker* hover);

  void publish(const ViewModels::CommanderViewModel& commander,
               bool free_camera,
               const OrderFeedbackPresenter& orders,
               const HoverTracker* hover,
               const std::optional<QVector3D>& objective);
  [[nodiscard]] auto acquire() const -> std::shared_ptr<const PresentationFrame>;

  void reset_interaction() { m_targeting.reset_interaction(); }
  void clear();

private:
  [[nodiscard]] auto
  focus_inputs(ViewModels::ActivityViewModel& activity,
               Engine::Core::EntityID led_commander) const -> World::FocusInputs;

  const ClientContext& m_client;
  BattlefieldLook m_look;
  PacedMotion m_motion;
  PresentationDelay m_delay;
  std::optional<MotionTrack::Clock::time_point> m_tick_time;
  const Render::GL::Camera* m_recorded_camera = nullptr;
  World::TargetingPresentation m_targeting;
  World::FocusTracker m_focus;
  std::shared_ptr<const PresentationFrame> m_latest;
};

} // namespace App::Core
