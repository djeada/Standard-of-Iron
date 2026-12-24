#include "commander_portrait_stage.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

#include "animation/rig/humanoid_proportions.h"
#include "animation/showcase_pose_manifest.h"
#include "commander_portrait_scenes.h"
#include "commander_portrait_tuning.h"
#include "game/core/component.h"
#include "game/core/entity.h"
#include "game/core/world.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/pipeline/creature_bone_probe.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/profiling/frame_profile.h"
#include "render/scene/scene_renderer.h"
#include "scene/camera.h"
#include "scene/environment_lighting.h"

namespace UI {

auto commander_portrait_tuning() -> CommanderPortraitTuning& {
  static CommanderPortraitTuning tuning;
  return tuning;
}

namespace {

constexpr float k_default_focus_height = 1.31F;
constexpr float k_focus_tau = 0.30F;
constexpr float k_portrait_seed_tick_seconds = 1.0F / 60.0F;
constexpr float k_gesture_rest_seconds = 0.35F;
constexpr float k_two_pi = 2.0F * std::numbers::pi_v<float>;
constexpr float k_head_radius = Render::GL::HumanProportions::HEAD_RADIUS;

constexpr float k_mouth_attack_tau = 0.030F;
constexpr float k_mouth_release_tau = 0.060F;

struct PortraitLook {
  QVector3D key_light;
  QVector3D backdrop;
};

auto look_for(const QString& troop_type, const QString& nation) -> PortraitLook {
  if (troop_type == QStringLiteral("roman_veteran_consul")) {
    return {.key_light = {1.0F, 0.86F, 0.56F}, .backdrop = {0.20F, 0.13F, 0.05F}};
  }
  if (troop_type == QStringLiteral("roman_legion_organizer")) {
    return {.key_light = {0.86F, 0.88F, 0.95F}, .backdrop = {0.07F, 0.09F, 0.15F}};
  }
  if (troop_type == QStringLiteral("roman_field_commander")) {
    return {.key_light = {1.0F, 0.74F, 0.52F}, .backdrop = {0.17F, 0.06F, 0.04F}};
  }
  if (troop_type == QStringLiteral("carthage_sword_commander")) {
    return {.key_light = {1.0F, 0.66F, 0.42F}, .backdrop = {0.16F, 0.05F, 0.10F}};
  }
  if (troop_type == QStringLiteral("carthage_spear_commander")) {
    return {.key_light = {0.92F, 0.90F, 0.74F}, .backdrop = {0.05F, 0.12F, 0.11F}};
  }
  if (troop_type == QStringLiteral("carthage_bow_commander")) {
    return {.key_light = {0.95F, 0.80F, 0.92F}, .backdrop = {0.10F, 0.06F, 0.17F}};
  }
  (void)nation;
  return {.key_light = {1.0F, 0.82F, 0.58F}, .backdrop = {0.055F, 0.048F, 0.042F}};
}

auto ease_toward(float current, float target, float delta, float tau) -> float {
  if (delta <= 0.0F) {
    return current;
  }
  const float alpha = 1.0F - std::exp(-delta / std::max(tau, 1.0e-4F));
  return current + (target - current) * alpha;
}

auto portrait_lighting(const PortraitLook& look) -> Render::EnvironmentLightingState {
  const auto& tune = commander_portrait_tuning();
  Render::EnvironmentLightingState lighting;
  lighting.primary_direction = tune.light_direction;
  lighting.primary_color =
      QVector3D(1.0F, 1.0F, 1.0F) +
      ((look.key_light - QVector3D(1.0F, 1.0F, 1.0F)) * tune.key_tint);
  lighting.primary_intensity = tune.light_intensity;
  lighting.sky_color = look.backdrop * tune.backdrop_gain;
  lighting.ground_bounce_color = QVector3D(0.12F, 0.08F, 0.05F);
  lighting.ambient_intensity = tune.ambient_intensity;
  // The sky pass paints the backdrop from these two, so they are the studio
  // wall behind him, not weather.
  lighting.fog_color = look.backdrop * tune.backdrop_gain;
  lighting.fog_density = 0.0F;
  lighting.shadow_tint = QVector3D(0.10F, 0.09F, 0.10F);
  lighting.shadow_strength = tune.shadow_strength;
  lighting.shadow_softness = tune.shadow_softness;
  return lighting;
}

// What his hands and shoulders do while the line is spoken. Each list is
// played in order and then repeats; a line outlasts one gesture, so the body
// keeps moving for as long as the mouth does.
using Move = Animation::HumanoidShowcaseMove;

// How he stands while he is on screen and not speaking.
auto stance_for_pose(const QString& pose) -> Move {
  return pose == QStringLiteral("dismissive") ? Move::TauntDismissive
                                              : Move::TauntCynical;
}

auto gestures_for_pose(const QString& pose) -> std::span<const Move> {
  // Only moves that keep hands, blade and shield clear of his face.
  static constexpr Move k_cynical[] = {
      Move::GestureTalk, Move::GestureNod, Move::GestureOpen, Move::GestureShrug};
  static constexpr Move k_dismissive[] = {
      Move::GestureShrug, Move::GestureTalk, Move::GestureNod, Move::GestureOpen};
  if (pose == QStringLiteral("dismissive")) {
    return k_dismissive;
  }
  return k_cynical;
}

} // namespace

auto CommanderSpeech::advance(float delta, bool talking) -> float {
  float target = 0.0F;
  if (talking) {
    m_seconds += delta;
    const float t = m_seconds;
    // Syllables at a speaking rate that drifts, grouped into words with short
    // closures between them, so the mouth never settles into a metronome.
    const float wobble = 1.1F * std::sin(k_two_pi * 0.43F * t + 0.7F);
    const float syllable = 0.5F - 0.5F * std::cos(k_two_pi * 3.6F * t + wobble);
    const float word =
        0.30F + 0.70F * (0.5F + 0.5F * std::sin(k_two_pi * 0.85F * t + 2.1F));
    const bool pause = std::sin(k_two_pi * 0.31F * t + 0.4F) > 0.93F;
    target = pause ? 0.0F : 0.05F + 0.95F * std::pow(syllable, 1.4F) * word;
  } else {
    m_seconds = 0.0F;
  }
  m_open = ease_toward(m_open,
                       target,
                       delta,
                       target > m_open ? k_mouth_attack_tau : k_mouth_release_tau);
  return m_open;
}

CommanderPortraitStage::CommanderPortraitStage()
    : m_focus(0.0F, k_default_focus_height, 0.0F)
    , m_focus_target(m_focus) {
  CommanderPortraitScenes::instance().add_reference();
}

CommanderPortraitStage::~CommanderPortraitStage() {
  CommanderPortraitScenes::instance().release_reference();
}

void CommanderPortraitStage::rest() {
  m_speech = {};
}

auto CommanderPortraitStage::ensure_scene(const Frame& frame) -> bool {
  if (m_renderer_failed) {
    return false;
  }
  if (frame.troop_type != m_troop_type) {
    m_troop_type = frame.troop_type;
    m_entity = 0;
    m_world = nullptr;
    m_focus_settled = false;
    m_focus_locked = false;
  }
  if (frame.pose != m_pose) {
    m_pose = frame.pose;
    m_pose_dirty = true;
  }

  auto& scenes = CommanderPortraitScenes::instance();
  m_renderer = scenes.renderer();
  m_camera = scenes.camera();
  if (m_renderer == nullptr || m_camera == nullptr) {
    m_renderer_failed = true;
    return false;
  }

  if (m_world == nullptr) {
    const auto scene = scenes.acquire(m_troop_type);
    if (scene.world == nullptr) {
      return false;
    }
    m_world = scene.world;
    m_entity = scene.entity;
    m_pose_dirty = true;
  }
  return true;
}

void CommanderPortraitStage::apply_pose(Engine::Core::ShowcaseRoutineComponent& routine,
                                        bool talking) {
  if (!m_pose_dirty && talking == m_gesturing) {
    return;
  }

  using Step = Engine::Core::ShowcaseRoutineComponent::Step;
  auto step_of = [](Move move, float hold_after) {
    return Step{.move = static_cast<std::uint8_t>(move),
                .duration = 0.0F,
                .hold_after = hold_after};
  };

  const bool first_pose = m_pose_dirty;
  std::vector<Step> steps;
  // Every move begins and ends in the same stance, so a move is only ever
  // swapped at its end: when he falls silent he finishes the gesture he is
  // making and then settles into the stance, instead of snapping to it.
  const bool finish_current =
      !first_pose && !talking && routine.active && routine.index < routine.steps.size();
  if (finish_current) {
    steps.push_back(routine.steps[routine.index]);
  }
  const auto loop_from = static_cast<std::uint32_t>(steps.size());
  if (talking) {
    const int forced = commander_portrait_tuning().forced_move;
    if (forced > 0 && forced < static_cast<int>(Move::Count)) {
      steps.push_back(step_of(static_cast<Move>(forced), 0.0F));
    } else {
      for (const Move move : gestures_for_pose(m_pose)) {
        steps.push_back(step_of(move, k_gesture_rest_seconds));
      }
    }
  } else {
    steps.push_back(step_of(stance_for_pose(m_pose), 0.0F));
  }

  routine.steps = std::move(steps);
  routine.index = 0;
  if (!finish_current) {
    routine.elapsed = 0.0F;
    routine.phase = 0.0F;
  }
  routine.finished = false;
  routine.active = true;
  routine.loop = true;
  routine.loop_from = loop_from;
  m_pose_dirty = false;
  m_gesturing = talking;

  if (first_pose) {
    m_focus_locked = false;
    m_world->update(k_portrait_seed_tick_seconds);
  }
}

auto CommanderPortraitStage::advance_focus(float delta) -> QVector3D {
  if (!m_focus_settled) {
    m_focus = m_focus_target;
    m_focus_settled = true;
    return m_focus;
  }
  float const alpha = delta > 0.0F ? 1.0F - std::exp(-delta / k_focus_tau) : 0.0F;
  m_focus += (m_focus_target - m_focus) * alpha;
  return m_focus;
}

auto CommanderPortraitStage::render(const Frame& frame) -> bool {
  Render::Creature::RuntimeBakeAllowScope const allow_bakes;
  Render::Profiling::FrameProfile portrait_profile;
  Render::Profiling::ScopedFrameProfileRedirect const own_profile(portrait_profile);

  if (!ensure_scene(frame)) {
    return false;
  }
  auto* entity = m_world->get_entity(m_entity);
  auto* routine = entity != nullptr
                      ? entity->get_component<Engine::Core::ShowcaseRoutineComponent>()
                      : nullptr;
  if (routine == nullptr) {
    return false;
  }

  const float delta = std::max(0.0F, frame.delta);
  routine->mouth_open = m_speech.advance(delta, frame.talking);
  apply_pose(*routine, frame.talking);
  if (delta > 0.0F) {
    m_world->update(delta);
  }

  const auto& tune = commander_portrait_tuning();
  const float aspect = frame.target.height() > 0
                           ? static_cast<float>(frame.target.width()) /
                                 static_cast<float>(frame.target.height())
                           : 1.0F;
  const PortraitLook look = look_for(m_troop_type, frame.nation);

  // Draws the frame; true when this draw is the one that found his head.
  auto draw = [&](float step) -> bool {
    const QVector3D focus = advance_focus(step);
    m_camera->look_at(focus +
                          (tune.camera_direction.normalized() * tune.camera_distance),
                      focus,
                      QVector3D(0.0F, 1.0F, 0.0F));
    m_camera->set_perspective(tune.field_of_view, aspect, 0.05F, 40.0F);

    m_renderer->set_camera(m_camera);
    m_renderer->set_viewport(frame.target.width(), frame.target.height());
    m_renderer->set_environment_lighting(portrait_lighting(look));
    m_renderer->set_clear_color(
        look.backdrop.x(), look.backdrop.y(), look.backdrop.z(), 1.0F);
    m_renderer->set_local_owner_id(1);
    m_renderer->set_force_full_creature_lod(true);
    m_renderer->update_animation_time(step);

    Render::Creature::Pipeline::BoneProbe head_probe{};
    head_probe.entity_id = static_cast<std::uint32_t>(m_entity);
    head_probe.instance_index = 0U;
    head_probe.bone_index =
        static_cast<std::uint16_t>(Render::Humanoid::HumanoidBone::Head);

    m_renderer->begin_frame();
    {
      Render::Creature::Pipeline::ScopedBoneProbe const probe_scope(&head_probe);
      m_renderer->render_world(m_world);
    }
    m_renderer->end_frame();

    if (m_focus_locked || !head_probe.resolved) {
      return false;
    }
    QVector3D const head =
        head_probe.world.map(QVector3D(0.0F, k_head_radius * 0.06F, 0.0F));
    m_focus_target = QVector3D(head.x(), head.y() - tune.focus_drop, head.z());
    m_focus_locked = true;
    return true;
  };

  // Where his head is is only known once he has been drawn. The frame that
  // finds it is drawn again from there, so he is never seen sliding into shot.
  if (draw(delta)) {
    m_focus = m_focus_target;
    draw(0.0F);
  }
  return true;
}

} // namespace UI
