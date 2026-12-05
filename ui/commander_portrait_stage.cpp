#include "commander_portrait_stage.h"

#include <QVector4D>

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
#include "render/creature/humanoid/asset/humanoid_face_mesh.h"
#include "render/creature/humanoid/schema/skeleton_schema.h"
#include "render/creature/pipeline/creature_bone_probe.h"
#include "render/creature/runtime_bake_guard.h"
#include "render/frame/palette.h"
#include "render/geom/primitives.h"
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
constexpr QVector3D k_default_skin{0.78F, 0.62F, 0.49F};

constexpr float k_blink_seconds = 0.22F;
constexpr float k_blink_gap_min = 2.4F;
constexpr float k_blink_gap_span = 3.4F;
constexpr float k_double_blink_chance = 0.22F;
constexpr float k_gaze_hold_min = 0.9F;
constexpr float k_gaze_hold_span = 2.4F;
constexpr float k_gaze_centre_chance = 0.55F;
constexpr float k_gaze_tau = 0.07F;
constexpr float k_mouth_attack_tau = 0.030F;
constexpr float k_mouth_release_tau = 0.060F;
constexpr float k_round_tau = 0.090F;
constexpr float k_brow_tau = 0.24F;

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

auto hash01(std::uint32_t n) -> float {
  n ^= n >> 16U;
  n *= 0x7feb352dU;
  n ^= n >> 15U;
  n *= 0x846ca68bU;
  n ^= n >> 16U;
  return static_cast<float>(n & 0xffffffU) / 16777216.0F;
}

auto ease_toward(float current, float target, float delta, float tau) -> float {
  if (delta <= 0.0F) {
    return current;
  }
  const float alpha = 1.0F - std::exp(-delta / std::max(tau, 1.0e-4F));
  return current + (target - current) * alpha;
}

auto raised_cosine(float u) -> float {
  if (u <= 0.0F || u >= 1.0F) {
    return 0.0F;
  }
  return 0.5F - 0.5F * std::cos(k_two_pi * u);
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

// --- The talking face ------------------------------------------------------
//
// The head the game bakes already carries its eyes, lids and mouth as flat
// features on the skin. Speech and blinking are drawn the same way: shallow
// ellipsoids sunk into the skin at the baked features, so only a thin cap
// stands proud and its rim is the feature's outline. Nothing floats and
// nothing is stretched, because every piece starts from the surface point the
// face mesh itself was laid on.

constexpr float k_cap_depth = 0.0080F;
constexpr float k_jaw_skin_radius = 0.095F;
constexpr float k_brow_skin_radius = 0.165F;

constexpr float k_lip_proud = 0.0021F;
constexpr float k_mouth_proud = 0.0029F;
constexpr float k_teeth_proud = 0.0037F;
constexpr float k_lid_proud = 0.0041F;
constexpr float k_lash_proud = 0.0049F;

constexpr QVector3D k_mouth_closed{0.42F, 0.15F, 0.11F};
constexpr QVector3D k_mouth_interior{0.115F, 0.035F, 0.030F};
constexpr QVector3D k_lip_tint{0.52F, 0.20F, 0.16F};
constexpr QVector3D k_teeth{0.90F, 0.86F, 0.77F};
constexpr QVector3D k_tongue{0.60F, 0.21F, 0.19F};
constexpr QVector3D k_lash{0.17F, 0.095F, 0.060F};
constexpr float k_lid_shade = 0.80F;

auto smooth01(float edge0, float edge1, float value) -> float {
  const float t = std::clamp((value - edge0) / (edge1 - edge0), 0.0F, 1.0F);
  return t * t * (3.0F - 2.0F * t);
}

// The ellipsoid radius that leaves an outline of `outline` on skin curving
// away with `skin_radius`, when its cap stands `proud` of the skin.
auto cap_radius(float outline, float proud, float skin_radius) -> float {
  const float rise = proud + (outline * outline) / (2.0F * skin_radius);
  const float sunk = std::clamp(1.0F - rise / k_cap_depth, 0.0F, 0.98F);
  return outline / std::sqrt(1.0F - sunk * sunk);
}

struct FaceCap {
  QVector2D centre;
  QVector2D outline;
  float proud = 0.0F;
  float skin_radius = k_jaw_skin_radius;
  float roll_degrees = 0.0F;
};

auto face_cap_model(const QMatrix4x4& head_world, const FaceCap& cap) -> QMatrix4x4 {
  const auto point = Render::Humanoid::humanoid_face_point(cap.centre);
  const QVector3D forward = point.normal;
  QVector3D right = QVector3D::crossProduct(QVector3D(0.0F, 1.0F, 0.0F), forward);
  if (right.lengthSquared() < 1.0e-6F) {
    right = QVector3D(1.0F, 0.0F, 0.0F);
  }
  right.normalize();
  const QVector3D up = QVector3D::crossProduct(forward, right);

  QMatrix4x4 frame;
  frame.setColumn(0, QVector4D(right, 0.0F));
  frame.setColumn(1, QVector4D(up, 0.0F));
  frame.setColumn(2, QVector4D(forward, 0.0F));
  frame.setColumn(
      3, QVector4D(point.position - forward * (k_cap_depth - cap.proud), 1.0F));

  QMatrix4x4 model = head_world * frame;
  if (std::abs(cap.roll_degrees) > 1.0e-4F) {
    model.rotate(cap.roll_degrees, 0.0F, 0.0F, 1.0F);
  }
  model.scale(cap_radius(cap.outline.x(), cap.proud, cap.skin_radius),
              cap_radius(cap.outline.y(), cap.proud, cap.skin_radius),
              k_cap_depth);
  return model;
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

void CommanderPortraitActor::reset() {
  *this = CommanderPortraitActor{};
}

void CommanderPortraitActor::advance(float delta, bool talking) {
  delta = std::max(0.0F, delta);
  m_time += delta;
  advance_blink();
  advance_gaze(delta);
  advance_speech(delta, talking);
}

void CommanderPortraitActor::advance_blink() {
  if (m_blink_started_at < 0.0F && m_time >= m_next_blink_at) {
    m_blink_started_at = m_time;
    ++m_blink_index;
    m_double_blink = hash01(m_blink_index * 7U + 3U) < k_double_blink_chance;
  }
  float close = 0.0F;
  if (m_blink_started_at >= 0.0F) {
    const float u = (m_time - m_blink_started_at) / k_blink_seconds;
    close = raised_cosine(u);
    const float second_start = 1.35F;
    if (m_double_blink) {
      close = std::max(close, raised_cosine(u - second_start) * 0.85F);
    }
    const float end = m_double_blink ? second_start + 1.0F : 1.0F;
    if (u >= end) {
      m_blink_started_at = -1.0F;
      m_next_blink_at = m_time + k_blink_gap_min +
                        k_blink_gap_span * hash01(m_blink_index * 13U + 1U);
    }
  }
  m_expression.lid_close = close;
}

void CommanderPortraitActor::advance_gaze(float delta) {
  if (m_time >= m_next_gaze_at) {
    ++m_gaze_index;
    if (hash01(m_gaze_index * 5U + 2U) < k_gaze_centre_chance) {
      m_gaze_target = QVector2D(0.0F, 0.0F);
    } else {
      m_gaze_target = QVector2D((hash01(m_gaze_index * 3U) * 2.0F - 1.0F),
                                (hash01(m_gaze_index * 3U + 1U) * 2.0F - 1.0F) * 0.6F);
    }
    m_next_gaze_at =
        m_time + k_gaze_hold_min + k_gaze_hold_span * hash01(m_gaze_index * 11U + 4U);
  }
  m_expression.gaze.setX(
      ease_toward(m_expression.gaze.x(), m_gaze_target.x(), delta, k_gaze_tau));
  m_expression.gaze.setY(
      ease_toward(m_expression.gaze.y(), m_gaze_target.y(), delta, k_gaze_tau));
}

void CommanderPortraitActor::advance_speech(float delta, bool talking) {
  float target = 0.0F;
  float brow_target = 0.0F;
  if (talking) {
    m_speech_time += delta;
    const float t = m_speech_time;
    // Syllables at a speaking rate that drifts, grouped into words with short
    // closures between them, so the mouth never settles into a metronome.
    const float wobble = 1.1F * std::sin(k_two_pi * 0.43F * t + 0.7F);
    const float syllable_phase = 3.6F * t + wobble / k_two_pi;
    const float syllable = 0.5F - 0.5F * std::cos(k_two_pi * syllable_phase);
    const float word =
        0.30F + 0.70F * (0.5F + 0.5F * std::sin(k_two_pi * 0.85F * t + 2.1F));
    const float pause = std::sin(k_two_pi * 0.31F * t + 0.4F) > 0.93F ? 0.0F : 1.0F;
    target = pause * (0.05F + 0.95F * std::pow(syllable, 1.4F) * word);
    brow_target = pause * (0.20F + 0.55F * word);
    const auto index = static_cast<std::uint32_t>(std::floor(syllable_phase));
    if (index != m_syllable_index) {
      m_syllable_index = index;
      const float pick = hash01(index * 17U + 5U);
      m_round_target = pick < 0.30F ? 1.0F : (pick < 0.55F ? 0.5F : 0.0F);
    }
  } else {
    m_speech_time = 0.0F;
    m_round_target = 0.0F;
  }
  const float tau =
      target > m_expression.mouth_open ? k_mouth_attack_tau : k_mouth_release_tau;
  m_expression.mouth_open = ease_toward(m_expression.mouth_open, target, delta, tau);
  m_expression.mouth_round =
      ease_toward(m_expression.mouth_round, m_round_target, delta, k_round_tau);
  m_expression.brow_lift =
      ease_toward(m_expression.brow_lift, brow_target, delta, k_brow_tau);
}

struct CommanderPortraitStage::FaceMeshes {};

void CommanderPortraitStage::submit_face(const QMatrix4x4& head_world) {
  auto* sphere = Render::GL::get_unit_sphere();
  if (m_renderer == nullptr || sphere == nullptr) {
    return;
  }
  const auto& tune = commander_portrait_tuning();
  if (!tune.animate_face) {
    return;
  }
  const auto layout = Render::Humanoid::humanoid_face_layout();
  const auto& face = m_actor.expression();
  auto cap = [&](const FaceCap& shape, const QVector3D& colour) {
    m_renderer->mesh(sphere, face_cap_model(head_world, shape), colour);
  };

  // Mouth. The upper lip holds still and the jaw drops, so the opening grows
  // downward from the baked mouth; rounded vowels purse it narrower.
  const float open = std::clamp(face.mouth_open, 0.0F, 1.0F);
  if (open > 0.02F) {
    const float round = std::clamp(face.mouth_round, 0.0F, 1.0F) * open;
    const float half_width =
        layout.mouth_extent.x() * (1.10F + 0.16F * open - 0.30F * round);
    const float half_height =
        layout.mouth_extent.y() * 1.05F + open * (0.0105F + 0.0035F * round);
    const QVector2D centre =
        layout.mouth_centre +
        QVector2D(0.0F, -(half_height - layout.mouth_extent.y()) * 0.82F);
    const QVector3D lip = (m_skin * 0.55F) + (k_lip_tint * 0.45F);
    cap({.centre = centre + QVector2D(0.0F, -0.0010F),
         .outline = {half_width + 0.0030F, half_height + 0.0026F},
         .proud = k_lip_proud},
        lip);
    const float dark = smooth01(0.10F, 0.45F, open);
    cap({.centre = centre,
         .outline = {half_width, half_height},
         .proud = k_mouth_proud},
        (k_mouth_closed * (1.0F - dark)) + (k_mouth_interior * dark));
    const float teeth = smooth01(0.28F, 0.55F, open);
    if (teeth > 0.0F) {
      cap({.centre = centre + QVector2D(0.0F, half_height * 0.56F),
           .outline = {half_width * 0.66F, half_height * 0.24F * teeth},
           .proud = k_teeth_proud},
          k_teeth);
    }
    const float tongue = smooth01(0.45F, 0.80F, open);
    if (tongue > 0.0F) {
      cap({.centre = centre + QVector2D(0.0F, -half_height * 0.52F),
           .outline = {half_width * 0.56F, half_height * 0.34F * tongue},
           .proud = k_teeth_proud},
          k_tongue);
    }
  }

  // Lids. A blink is the skin of the lid coming down over the eye with the
  // lash line riding its lower edge, then going back up.
  const float close = std::clamp(face.lid_close, 0.0F, 1.0F);
  if (close > 0.04F) {
    for (float const side : {-1.0F, 1.0F}) {
      const QVector2D eye(side * layout.eye_centre.x(), layout.eye_centre.y());
      const float top = layout.eye_extent.y() * 1.02F;
      const float bottom = layout.eye_extent.y() * (1.0F - 2.08F * close);
      const float half_width = layout.eye_extent.x() * 1.16F;
      cap({.centre = eye + QVector2D(0.0F, (top + bottom) * 0.5F),
           .outline = {half_width, std::max(0.0012F, (top - bottom) * 0.5F)},
           .proud = k_lid_proud,
           .skin_radius = k_brow_skin_radius},
          m_skin * k_lid_shade);
      cap({.centre = eye + QVector2D(0.0F, bottom + 0.0006F),
           .outline = {half_width * 0.98F, 0.0021F},
           .proud = k_lash_proud,
           .skin_radius = k_brow_skin_radius,
           .roll_degrees = -side * 3.0F},
          k_lash);
    }
  }
}

CommanderPortraitStage::CommanderPortraitStage()
    : m_focus(0.0F, k_default_focus_height, 0.0F)
    , m_focus_target(m_focus)
    , m_skin(k_default_skin) {
  CommanderPortraitScenes::instance().add_reference();
}

CommanderPortraitStage::~CommanderPortraitStage() {
  m_face.reset();
  CommanderPortraitScenes::instance().release_reference();
}

void CommanderPortraitStage::rest() {
  m_actor.reset();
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
    m_skin = resolve_skin();
  }
  return true;
}

auto CommanderPortraitStage::resolve_skin() const -> QVector3D {
  if (m_world == nullptr) {
    return k_default_skin;
  }
  auto* entity = m_world->get_entity(m_entity);
  if (entity == nullptr) {
    return k_default_skin;
  }
  std::uint32_t seed = static_cast<std::uint32_t>(entity->get_id()) * 0x9E3779B9U;
  if (auto* unit = entity->get_component<Engine::Core::UnitComponent>()) {
    seed ^= static_cast<std::uint32_t>(unit->owner_id) * 0x85EBCA6BU;
  }
  return Render::GL::make_humanoid_palette(QVector3D(0.5F, 0.5F, 0.5F), seed).skin;
}

void CommanderPortraitStage::apply_pose(bool talking) {
  if (m_world == nullptr || (!m_pose_dirty && talking == m_gesturing)) {
    return;
  }
  auto* entity = m_world->get_entity(m_entity);
  if (entity == nullptr) {
    return;
  }
  auto* routine = entity->get_component<Engine::Core::ShowcaseRoutineComponent>();
  if (routine == nullptr) {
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
  const bool finish_current = !first_pose && !talking && routine->active &&
                              routine->index < routine->steps.size();
  if (finish_current) {
    steps.push_back(routine->steps[routine->index]);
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

  routine->steps = std::move(steps);
  routine->index = 0;
  if (!finish_current) {
    routine->elapsed = 0.0F;
    routine->phase = 0.0F;
  }
  routine->finished = false;
  routine->active = true;
  routine->loop = true;
  routine->loop_from = loop_from;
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
  apply_pose(frame.talking);

  const float delta = std::max(0.0F, frame.delta);
  if (delta > 0.0F) {
    m_world->update(delta);
  }
  m_actor.advance(delta, frame.talking);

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

    bool found_head = false;
    if (head_probe.resolved) {
      submit_face(head_probe.world);
      if (!m_focus_locked) {
        QVector3D const head =
            head_probe.world.map(QVector3D(0.0F, k_head_radius * 0.06F, 0.0F));
        m_focus_target = QVector3D(head.x(), head.y() - tune.focus_drop, head.z());
        m_focus_locked = true;
        found_head = true;
      }
    }
    m_renderer->end_frame();
    return found_head;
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
