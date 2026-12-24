#include "app/core/battlefield_presenter.h"

#include "app/core/presentation_frame.h"
#include "render/ground/fog_renderer.h"
#include "render/ground/rain_renderer.h"
#include "render/scene/scene_renderer.h"

namespace App::Core {

void BattlefieldPresenter::bind(const Stage& stage) {
  m_stage = stage;
  m_selected_ids.clear();
  if (m_stage.renderer != nullptr) {
    m_stage.renderer->set_camera(&m_camera);
  }
}

void BattlefieldPresenter::present(const PresentationFrame& frame,
                                   const Target& target) {
  if (m_stage.renderer == nullptr) {
    return;
  }
  const PresentedMotion motion = frame.motion.shown_at(target.moment);
  present_look(frame.look, motion);
  present_view(frame, motion, target);
}

void BattlefieldPresenter::present_view(const PresentationFrame& frame,
                                        const PresentedMotion& motion,
                                        const Target& target) {
  auto& renderer = *m_stage.renderer;
  // Before the camera, which it would give the shape of the pixels: those are rounded,
  // and the mouse is looked up in the shape of the window.
  if (target.pixel_width > 0 && target.pixel_height > 0) {
    renderer.set_viewport(target.pixel_width, target.pixel_height);
  }
  if (frame.has_camera) {
    m_camera = frame.camera;
    m_camera.set_perspective(motion.fov_degrees,
                             m_camera.get_aspect(),
                             m_camera.get_near(),
                             m_camera.get_far());
    m_camera.place(motion.eye, motion.target);
  }
  renderer.set_camera(&m_camera);

  if (m_selected_ids != frame.selected_ids) {
    m_selected_ids = frame.selected_ids;
    renderer.set_selected_entities(m_selected_ids);
  }
  renderer.set_hovered_entity_id(frame.hovered_entity_id);
  renderer.set_local_owner_id(frame.local_owner_id);
  renderer.set_order_marker_spectator_mode(frame.spectator_mode);
  if (motion.commander.has_value()) {
    renderer.set_presented_commander_pose(motion.commander->entity_id,
                                          motion.commander->position,
                                          motion.commander->yaw,
                                          motion.commander->lift);
  } else {
    renderer.clear_presented_commander_pose();
  }
}

void BattlefieldPresenter::present_look(const BattlefieldLook& look,
                                        const PresentedMotion& motion) {
  using WorldRenderMode = Render::GL::Renderer::WorldRenderMode;
  auto& renderer = *m_stage.renderer;

  renderer.advance_animation_to(motion.animation_time);
  renderer.set_world_render_mode(look.commander_view ? WorldRenderMode::Rpg
                                                     : WorldRenderMode::Rts);
  renderer.set_rpg_camera_focus(look.followed_commander);
  if (look.lighting.has_value()) {
    renderer.set_environment_lighting(*look.lighting);
  }

  if (m_stage.fog != nullptr) {
    m_stage.fog->set_soft_reveal_enabled(look.commander_view);
    m_stage.fog->present(look.fog_of_war);
  }

  if (m_stage.rain != nullptr && look.weather.has_value()) {
    auto& rain = *m_stage.rain;
    rain.set_enabled(look.weather->enabled);
    rain.set_intensity(look.weather->intensity);
    rain.set_weather_type(look.weather->type);
    rain.set_wind_strength(look.weather->wind_strength);
    rain.set_wind_direction_deg(look.weather->wind_direction_deg);
    rain.set_camera_position(motion.eye);
  }
}

} // namespace App::Core
