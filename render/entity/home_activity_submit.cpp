#include "render/entity/home_activity_submit.h"

#include <QQuaternion>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "animation/clip_manifest.h"
#include "animation/showcase_pose_manifest.h"
#include "game/core/component_gameplay.h"
#include "game/core/ownership_constants.h"
#include "game/core/world.h"
#include "game/map/terrain_service.h"
#include "render/creature/archetype_registry.h"
#include "render/entity/ambient_people.h"
#include "render/entity/ambient_visibility.h"
#include "render/entity/building_render_common.h"
#include "render/entity/building_state.h"
#include "render/entity/building_upgrade.h"
#include "render/entity/civilian_actor.h"
#include "render/entity/home_props.h"
#include "render/entity/registry.h"
#include "render/equipment/humanoid_equipment_archetype.h"
#include "render/frame/graphics_settings.h"

namespace Render::GL {

namespace {

constexpr auto mix = ambient_hash;
constexpr float k_pi = 3.14159265F;
constexpr float k_tau = 6.2831853F;

auto roll(std::uint32_t seed, std::uint32_t salt) -> float {
  return static_cast<float>(mix(seed ^ (salt * 0x9e3779b9U)) & 0xffffU) / 65536.0F;
}

auto smoothstep(float edge0, float edge1, float x) -> float {
  const float t = std::clamp((x - edge0) / std::max(edge1 - edge0, 1e-5F), 0.0F, 1.0F);
  return t * t * (3.0F - (2.0F * t));
}

auto wrap(float value, float period) -> float {
  float phase = std::fmod(value, period);
  if (phase < 0.0F) {
    phase += period;
  }
  return phase;
}

auto spill_walk_metres(float t) -> float {
  if (t < Spill::k_emerge_end) {
    return Spill::k_walk_out_metres * (t / Spill::k_emerge_end);
  }
  if (t < Spill::k_return_end) {
    return Spill::k_walk_out_metres;
  }
  const float back =
      (t - Spill::k_return_end) / (Spill::k_sequence_end - Spill::k_return_end);
  return Spill::k_walk_out_metres * (1.0F - std::clamp(back, 0.0F, 1.0F));
}

auto yaw_of(const QVector3D& direction) -> float {
  return std::atan2(direction.x(), direction.z()) * 180.0F / k_pi;
}

struct DoorFrame {
  QVector3D doorstep;
  QVector3D outward;
  QVector3D lateral;
};

auto door_frame(const DrawContext& ctx,
                const HomeSmokeAnchor& anchor,
                const QVector3D& doorstep) -> DoorFrame {
  auto outward = ctx.model.mapVector(anchor.outward);
  outward.setY(0.0F);
  if (outward.lengthSquared() < 1e-4F) {
    outward = QVector3D(0.0F, 0.0F, 1.0F);
  }
  outward.normalize();
  return DoorFrame{.doorstep = doorstep,
                   .outward = outward,
                   .lateral = QVector3D(outward.z(), 0.0F, -outward.x())};
}

auto ground(const DrawContext& ctx, QVector3D point, float out) -> QVector3D {
  point.setY(doorstep_ground_height(
      ctx.world_view.terrain(), point, ctx.model.column(3).y(), out));
  return point;
}

struct ResidentPose {
  QVector3D position;
  float yaw{0.0F};
  std::uint16_t clip{Animation::k_humanoid_idle_clip};
  float phase{0.0F};
  bool held{false};
  bool drawn{false};
  std::uint16_t blend_clip{0xFFFFU};
  float blend_phase{0.0F};
  float blend_weight{0.0F};
};

constexpr float k_resident_turn_seconds = 0.6F;
constexpr float k_resident_blend_seconds = 0.35F;

auto resident_smooth(float t) -> float {
  const float c = std::clamp(t, 0.0F, 1.0F);
  return c * c * (3.0F - 2.0F * c);
}

auto resident_turn(float from, float to, float t) -> float {
  return from + std::remainder(to - from, 360.0F) * resident_smooth(t);
}

void blend_from(ResidentPose& pose, std::uint16_t clip, float phase, float elapsed) {
  if (elapsed < 0.0F || elapsed >= k_resident_blend_seconds || clip == pose.clip) {
    return;
  }
  pose.blend_clip = clip;
  pose.blend_phase = phase - std::floor(phase);
  pose.blend_weight = 1.0F - resident_smooth(elapsed / k_resident_blend_seconds);
}

void gesture(ResidentPose& pose, std::uint16_t clip, float elapsed, float duration) {
  const float edge = std::min(elapsed, duration - elapsed);
  if (edge > 0.0F) {
    pose.blend_clip = clip;
    pose.blend_phase = elapsed / duration;
    pose.blend_weight = resident_smooth(edge / k_resident_blend_seconds);
  }
}

void converse(ResidentPose& pose, const DoorstepVisit& visit, int resident) {
  using Move = Animation::HumanoidShowcaseMove;
  // Both residents use the same clock, starting after the second one turns.
  const float approach =
      visit.step_seconds() + visit.companion_delay + k_resident_turn_seconds;
  const float together = visit.t - approach;
  const float available = visit.duration - 2.0F * approach;
  if (together <= 0.0F || together >= available) {
    return;
  }
  const float seconds = 4.1F + 1.6F * roll(visit.seed, 11U);
  const int turn = static_cast<int>(together / seconds);
  const bool speaks = (turn % 2) == resident;
  const float choice = roll(visit.seed, 12U + static_cast<std::uint32_t>(turn));
  const auto move = speaks ? (choice < 0.75F ? Move::GestureTalk : Move::GestureOpen)
                           : (choice < 0.65F ? Move::GestureNod : Move::GestureShrug);
  const float start = static_cast<float>(turn) * seconds + (speaks ? 0.0F : 1.5F);
  const float duration = Animation::humanoid_showcase_move_duration(move);
  if (start + duration <= available) {
    gesture(pose,
            Animation::humanoid_showcase_clip(static_cast<std::uint8_t>(move)),
            together - start,
            duration);
  }
}

auto resident_pose(const DrawContext& ctx,
                   const DoorFrame& frame,
                   const DoorstepVisit& visit,
                   int r,
                   std::uint32_t seed) -> ResidentPose {
  ResidentPose pose;
  const float delay = r == 0 ? 0.0F : visit.companion_delay;
  const float t = visit.t - delay;
  const float duration = visit.duration - (2.0F * delay);
  if (t < 0.0F || t >= duration) {
    return pose;
  }
  const float step = visit.step_seconds();

  const float lateral =
      visit.residents > 1 ? visit.lateral + (r == 0 ? -0.55F : 0.55F) : visit.lateral;
  const float time = ctx.animation_time;
  const float breath_rate = 1.0F / (7.0F + (2.0F * roll(seed, 15U)));
  const float idle_phase = roll(seed, 12U);
  const float first_step = roll(seed ^ visit.seed, 18U);

  auto along = [&](float out, float across) {
    return frame.doorstep + (frame.outward * out) + (frame.lateral * across);
  };

  auto path = [&](float s) {
    return along(visit.out_metres * s, lateral * (0.25F + (0.75F * s)));
  };
  const QVector3D settle = path(1.0F);
  const QVector3D stride = settle - path(0.0F);
  const QVector3D heading = stride.normalized();
  const float cycles = stride.length() / Spill::k_walk_metres_per_cycle;

  pose.drawn = true;
  if (t < step) {
    const float s = t / step;
    pose.position = path(s);
    pose.yaw = yaw_of(heading);
    pose.clip = Animation::k_humanoid_walk_clip;

    pose.phase = first_step + cycles * s;
    pose.position = ground(ctx, pose.position, visit.out_metres * s);
    return pose;
  }
  const float busy_end = duration - (2.0F * step);
  const float busy = std::min(t - step, busy_end);
  pose.position = ground(ctx, settle, visit.out_metres);

  const float turn = (roll(seed, 13U) - 0.5F) * 60.0F;
  pose.yaw = yaw_of(frame.outward) + turn;
  const float breathing = (time * breath_rate) + idle_phase;
  pose.phase = breathing;
  const float arrival_phase = first_step + cycles;
  switch (visit.activity) {
  case DoorstepActivity::Stand: {
    // One fidget in an otherwise quiet pause, with room to finish before leaving.
    const float seconds = 3.2F;
    const float start = 0.6F + roll(visit.seed, 15U) * (busy_end - seconds - 1.2F);
    gesture(pose,
            roll(visit.seed, 16U) < 0.5F ? Animation::k_humanoid_idle_tap_clip
                                         : Animation::k_humanoid_idle_weave_clip,
            busy - start,
            seconds);
    break;
  }
  case DoorstepActivity::LookAround: {
    // Turn once, settling back to the departure heading before walking home.
    const float progress = std::clamp(busy / std::max(busy_end, 0.01F), 0.0F, 1.0F);
    const float glance = std::sin(k_pi * progress);
    pose.yaw += (roll(seed, 15U) < 0.5F ? -24.0F : 24.0F) * glance * glance;
    const auto& mood = ctx.home_activity->mood;
    if (const auto& general = mood.general()) {
      pose.yaw = resident_turn(pose.yaw,
                               yaw_of(*general - pose.position),
                               mood.notice(pose.position) * glance);
    }
    break;
  }
  case DoorstepActivity::Rest:
    gesture(
        pose, Animation::k_humanoid_idle_stretch_clip, busy - 0.45F * busy_end, 3.0F);
    break;
  case DoorstepActivity::Sit: {
    pose.yaw = yaw_of(frame.outward) + (turn * 0.5F);
    if (busy < Doorstep::k_sit_down_seconds) {
      pose.clip = Animation::k_humanoid_showcase_rest_sit_down_clip;
      pose.phase = busy / Doorstep::k_sit_down_seconds;
      pose.held = true;
    } else if (busy >= busy_end - Doorstep::k_sit_down_seconds) {

      pose.clip = Animation::k_humanoid_showcase_rest_sit_down_clip;
      pose.phase = (busy_end - busy) / Doorstep::k_sit_down_seconds;
      pose.held = true;
    } else {
      pose.clip = Animation::k_humanoid_showcase_rest_sit_clip;
      pose.phase = breathing;
    }
    break;
  }
  case DoorstepActivity::Errand: {

    const float leg = visit.errand_metres / visit.walk_speed;
    const float pause = std::max(0.0F, busy_end - (2.0F * leg));
    const float side = roll(visit.seed, 14U) < 0.5F ? -1.0F : 1.0F;
    const QVector3D far_end = settle + (frame.lateral * (side * visit.errand_metres));
    float walked = 0.0F;
    bool walking = true;
    bool back = false;
    if (busy < leg) {
      walked = visit.errand_metres * (busy / leg);
    } else if (busy < leg + pause) {
      walked = visit.errand_metres;
      walking = false;
    } else {
      walked = visit.errand_metres * (1.0F - ((busy - leg - pause) / leg));
      back = true;
    }
    walked = std::clamp(walked, 0.0F, visit.errand_metres);
    pose.position =
        ground(ctx, settle + (frame.lateral * (side * walked)), visit.out_metres);
    const float out_yaw = yaw_of((far_end - settle).normalized());
    const float pause_yaw = yaw_of(frame.outward) + (side * 40.0F);
    if (walking) {
      pose.clip = Animation::k_humanoid_walk_clip;
      const float covered =
          back ? visit.errand_metres + (visit.errand_metres - walked) : walked;
      pose.phase = arrival_phase + covered / Spill::k_walk_metres_per_cycle;
      if (back) {
        const float since = busy - leg - pause;
        pose.yaw =
            resident_turn(pause_yaw, out_yaw + 180.0F, since / k_resident_turn_seconds);
        blend_from(pose, Animation::k_humanoid_idle_clip, breathing, since);
      } else {
        pose.yaw = out_yaw;
      }
    } else {
      const float since = busy - leg;
      pose.yaw = resident_turn(out_yaw, pause_yaw, since / k_resident_turn_seconds);
      blend_from(pose,
                 Animation::k_humanoid_walk_clip,
                 arrival_phase + visit.errand_metres / Spill::k_walk_metres_per_cycle,
                 since);
    }
    break;
  }
  case DoorstepActivity::Talk: {

    const QVector3D other =
        along(visit.out_metres, visit.lateral + (r == 0 ? 0.55F : -0.55F));
    pose.yaw = yaw_of((other - settle).normalized());
    converse(pose, visit, r);
    break;
  }
  case DoorstepActivity::Count:
    break;
  }
  if (t >= duration - step) {
    // Leave from the actual pose and facing, including a conversation or the
    // last stride of a longer errand.
    const float back = t - (duration - step);
    const float s = 1.0F - (back / step);
    pose.position = ground(ctx, path(s), visit.out_metres * s);
    pose.yaw =
        resident_turn(pose.yaw, yaw_of(-heading), back / k_resident_turn_seconds);
    const auto previous = pose.clip;
    const float phase = pose.phase;
    pose.clip = Animation::k_humanoid_walk_clip;
    pose.phase = (previous == pose.clip ? phase : first_step) + cycles * (1.0F - s);
    pose.held = false;
    blend_from(pose, previous, phase, back);
  } else {
    pose.yaw = resident_turn(yaw_of(heading), pose.yaw, busy / k_resident_turn_seconds);
    blend_from(pose, Animation::k_humanoid_walk_clip, arrival_phase, busy);
  }
  return pose;
}

constexpr float k_resident_fall_stagger = 0.7F;
constexpr float k_resident_fall_seconds = 1.1F;
constexpr float k_resident_body_linger = 16.0F;
constexpr float k_resident_body_sink_seconds = 3.0F;
constexpr float k_resident_body_sink_depth = 0.55F;

void submit_doorstep_residents(const DrawContext& ctx,
                               ISubmitter& out,
                               bool carthage,
                               const HomeSmokeAnchor& anchor,
                               std::uint64_t id,
                               const QVector3D& doorstep,
                               float fallen_for = -1.0F,
                               float visibility = 1.0F) {
  auto* activity = ctx.home_activity;
  if (activity == nullptr) {
    return;
  }
  const auto visit = activity->doorstep_plan(id, ctx.animation_time);
  if (!visit.active()) {
    return;
  }
  visibility =
      std::min(visibility, activity->people.share(ctx.distance_sq, visit.residents));
  if (visibility <= 0.0F) {
    return;
  }
  const auto& rig = nation_civilian_rig(carthage);
  if (!rig.valid()) {
    return;
  }
  const auto frame = door_frame(ctx, anchor, doorstep);
  begin_civilian_actors();
  int submitted = 0;
  for (int r = 0; r < visit.residents; ++r) {
    const auto seed = mix((household_seed(id) * 2246822519U) +
                          (static_cast<std::uint32_t>(r) * 7919U));
    auto pose = resident_pose(ctx, frame, visit, r, seed);
    if (!pose.drawn) {
      continue;
    }
    const float down_for = fallen_for - (roll(seed, 31U) * k_resident_fall_stagger);
    if (fallen_for >= 0.0F && down_for >= 0.0F) {
      static constexpr std::array<std::uint16_t, 3> k_falls{
          Animation::k_humanoid_die_infantry_clip,
          Animation::k_humanoid_die_infantry_side_clip,
          Animation::k_humanoid_die_infantry_face_clip};
      pose.clip = k_falls[seed % k_falls.size()];
      pose.phase = std::clamp(down_for / k_resident_fall_seconds, 0.0F, 1.0F);
      pose.held = true;
      pose.blend_clip = 0xFFFFU;
      pose.blend_weight = 0.0F;
      pose.position.setY(pose.position.y() -
                         (k_resident_body_sink_depth *
                          resident_smooth((down_for - k_resident_body_linger) /
                                          k_resident_body_sink_seconds)));
    }
    QMatrix4x4 world;
    world.translate(pose.position);
    world.rotate(pose.yaw, 0, 1, 0);
    add_civilian_actor(ctx,
                       rig,
                       CivilianActor{
                           .archetype = rig.idle,
                           .clip = pose.clip,
                           .phase = pose.held ? std::clamp(pose.phase, 0.0F, 1.0F)
                                              : pose.phase - std::floor(pose.phase),
                           .world = world,
                           .owner_id = static_cast<std::uint32_t>(id),
                           .instance = static_cast<std::uint16_t>(2 + r),
                           .seed = seed,
                           .distant = false,
                           .blend_clip = pose.blend_clip,
                           .blend_phase = pose.blend_phase,
                           .blend_weight = pose.blend_weight,
                       });
    ++submitted;
  }
  if (submitted > 0) {
    submit_civilian_actors(out, visibility);
  }
}

void submit_cloth(const DrawContext& ctx,
                  ISubmitter& out,
                  const HomeSmokeAnchor& anchor,
                  std::uint64_t id,
                  float parting) {
  const auto seed = mix(household_seed(id) ^ 0x2545f491U);
  const float time = ctx.animation_time;
  const float breeze = k_tau * roll(seed, 1U);
  const float strength = 0.6F + (0.7F * roll(seed, 2U));
  const float gust_rate = 0.09F + (0.07F * roll(seed, 3U));
  const float flutter_rate = 0.45F + (0.18F * roll(seed, 4U));
  const auto& strip = cloth_strip_archetype(anchor.cloth_indigo);
  const auto& tail = cloth_strip_tail_archetype(anchor.cloth_indigo);
  for (int i = 0; i < k_cloth_strips; ++i) {
    const float fi = static_cast<float>(i);
    const float across = ((fi / (k_cloth_strips - 1)) - 0.5F) * anchor.cloth_span;

    const float gust =
        0.5F + (0.5F * std::sin((time * gust_rate * k_tau) + breeze - (fi * 0.10F)));
    const float lift = strength * (0.9F + (3.4F * gust * gust));
    const float wave = std::sin((time * flutter_rate * k_tau) + breeze + (fi * 0.22F));

    const float lag =
        std::sin((time * flutter_rate * k_tau) + breeze + (fi * 0.22F) - 0.75F);
    const float upper = wave * lift;
    const float lower = (lag * lift * 1.35F) + (upper * 0.35F);

    const float side = (fi - ((k_cloth_strips - 1) * 0.5F)) < 0.0F ? -1.0F : 1.0F;
    const float part =
        parting * side *
        (24.0F + (16.0F * (1.0F - std::abs(across) /
                                      std::max(anchor.cloth_span * 0.5F, 1e-3F))));

    auto model = ctx.model;
    model.translate(anchor.cloth_top + QVector3D(across, 0.0F, 0.0F));
    model.rotate(part, 0.0F, 0.0F, 1.0F);
    model.rotate(upper, 1.0F, 0.0F, 0.15F);
    submit_render_instance(out,
                           RenderInstance{.archetype = &strip,
                                          .world = model,
                                          .alpha_multiplier = ctx.alpha_multiplier});
    model.translate(0.0F, -k_cloth_link_length, 0.0F);
    model.rotate(part * 0.4F, 0.0F, 0.0F, 1.0F);
    model.rotate(lower - upper, 1.0F, 0.0F, 0.15F);
    submit_render_instance(out,
                           RenderInstance{.archetype = &tail,
                                          .world = model,
                                          .alpha_multiplier = ctx.alpha_multiplier});
  }
}

void submit_shutters(const DrawContext& ctx,
                     ISubmitter& out,
                     bool carthage,
                     const HomeSmokeAnchor& anchor,
                     std::uint64_t id) {
  auto* activity = ctx.home_activity;
  const auto& leaf = shutter_leaf_archetype(carthage);
  int window = 0;
  for (const float side : {-1.0F, 1.0F}) {
    for (const float along : {-1.0F, 1.0F}) {
      const float angle = activity->shutter_angle(id, window++);
      const QVector3D centre(
          side * anchor.window.x(), anchor.window.y(), along * anchor.window.z());
      for (const float edge : {-1.0F, 1.0F}) {

        auto model = ctx.model;
        model.translate(centre + QVector3D(0.0F, 0.0F, edge * anchor.shutter_width));
        model.rotate(edge > 0.0F ? 180.0F : 0.0F, 0.0F, 1.0F, 0.0F);
        model.rotate(side * -edge * angle, 0.0F, 1.0F, 0.0F);
        model.scale(1.0F, anchor.shutter_height, anchor.shutter_width);
        submit_render_instance(
            out,
            RenderInstance{.archetype = &leaf,
                           .world = model,
                           .alpha_multiplier = ctx.alpha_multiplier});
      }
    }
  }
}

void submit_laundry(const DrawContext& ctx,
                    ISubmitter& out,
                    bool carthage,
                    const HomeSmokeAnchor& anchor,
                    std::uint64_t id) {
  auto* activity = ctx.home_activity;
  const auto seed = mix(household_seed(id) ^ 0x68e31da4U);
  if (roll(seed, 1U) >= (carthage ? 0.48F : 0.36F)) {
    return;
  }
  const QVector3D run = anchor.line_b - anchor.line_a;
  const float length = run.length();
  if (length < 1e-3F) {
    return;
  }
  const QVector3D axis = run / length;
  const auto turn = QQuaternion::rotationTo(QVector3D(1.0F, 0.0F, 0.0F), axis);
  {
    auto model = ctx.model;
    model.translate(anchor.line_a);
    model.rotate(turn);
    model.scale(length, 1.0F, 1.0F);
    submit_render_instance(out,
                           RenderInstance{.archetype = &washing_line_archetype(),
                                          .world = model,
                                          .alpha_multiplier = ctx.alpha_multiplier});
  }
  if (anchor.line_pole) {
    auto model = ctx.model;
    model.translate(
        QVector3D(anchor.line_b.x(), anchor.line_b.y() - 0.42F, anchor.line_b.z()));
    model.scale(1.0F, 0.46F, 1.0F);
    submit_render_instance(out,
                           RenderInstance{.archetype = &washing_pole_archetype(),
                                          .world = model,
                                          .alpha_multiplier = ctx.alpha_multiplier});
  }
  const int pieces =
      1 + (static_cast<int>(roll(seed, 2U) * 3.0F) % std::max(1, anchor.max_laundry));
  const float time = ctx.animation_time;
  const float breeze = k_tau * roll(seed, 3U);
  const float gust_rate = 0.10F + (0.07F * roll(seed, 4U));
  for (int i = 0; i < pieces; ++i) {
    const auto piece = mix(seed + (static_cast<std::uint32_t>(i) * 977U));

    const float threshold = 0.25F + (0.45F * roll(piece, 1U));
    const float alpha =
        1.0F - smoothstep(threshold, threshold + 0.20F, activity->night());
    if (alpha < 0.03F) {
      continue;
    }
    const float width =
        (carthage ? 0.16F : 0.11F) + ((carthage ? 0.14F : 0.05F) * roll(piece, 2U));
    const float height = 0.20F + (0.16F * roll(piece, 3U));
    const float slot = (static_cast<float>(i) + 0.5F) / static_cast<float>(pieces);
    const float at = std::clamp(slot + ((roll(piece, 4U) - 0.5F) * 0.3F /
                                        static_cast<float>(pieces)),
                                0.08F,
                                0.92F) *
                     length;
    const int colour =
        static_cast<int>(roll(piece, 5U) * static_cast<float>(k_laundry_colours));
    const float gust =
        0.5F + (0.5F * std::sin((time * gust_rate * k_tau) + breeze - (slot * 1.8F)));
    const float sway = std::sin((time * 0.44F * k_tau * std::sqrt(0.28F / height)) +
                                breeze + (slot * 2.4F)) *
                       (1.5F + (4.5F * gust));
    auto model = ctx.model;
    model.translate(anchor.line_a + (axis * at));
    model.rotate(turn);
    model.rotate(sway, 1.0F, 0.0F, 0.0F);
    model.scale(width, height, 1.0F);
    submit_render_instance(
        out,
        RenderInstance{.archetype = &laundry_piece_archetype(colour),
                       .world = model,
                       .alpha_multiplier = ctx.alpha_multiplier * alpha});
  }
}

void submit_hens(const DrawContext& ctx,
                 ISubmitter& out,
                 const HomeSmokeAnchor& anchor,
                 std::uint64_t id) {
  const auto seed = mix(household_seed(id) ^ 0x6a09e667U);
  if (roll(seed, 1U) < 0.30F) {
    return;
  }
  const int count = 2 + static_cast<int>(roll(seed, 2U) * 2.99F);
  const float front = anchor.doorstep.z();
  const float time = ctx.animation_time;

  auto yard_point = [&](std::uint32_t hen_seed, std::int64_t leg) {
    const auto leg_seed =
        mix(hen_seed ^ static_cast<std::uint32_t>(leg * 0x27d4eb2dLL));
    const bool side = roll(hen_seed, 3U) > 0.6F;
    if (side) {
      return QVector3D(front + 0.10F + roll(leg_seed, 1U) * 0.16F,
                       0.012F,
                       -0.80F + roll(leg_seed, 2U) * 1.60F);
    }
    return QVector3D(-0.95F + roll(leg_seed, 1U) * 1.90F,
                     0.012F,
                     front + 0.06F + roll(leg_seed, 2U) * 0.26F);
  };
  auto to_world = [&](const QVector3D& local) {
    auto placed = ctx.model;
    placed.translate(local);
    return placed.column(3).toVector3D();
  };

  for (int hen = 0; hen < count; ++hen) {
    const auto hen_seed = mix(seed + static_cast<std::uint32_t>(hen) * 0x9e3779b9U);
    const float leg_seconds = 4.5F + roll(hen_seed, 4U) * 3.5F;
    const float clock = (time + roll(hen_seed, 5U) * 97.0F) / leg_seconds;
    const auto leg = static_cast<std::int64_t>(std::floor(clock));
    const float u = clock - std::floor(clock);
    constexpr float k_trot_share = 0.22F;

    const QVector3D from = to_world(yard_point(hen_seed, leg));
    const QVector3D to = to_world(yard_point(hen_seed, leg + 1));
    QVector3D heading = to - from;
    heading.setY(0.0F);
    const float yaw = heading.lengthSquared() > 1e-6F
                          ? std::atan2(heading.x(), heading.z()) * 180.0F / k_pi
                          : 0.0F;

    QVector3D position = to;
    float body_bob = 0.0F;
    float head_drop = 0.0F;
    float head_turn = 0.0F;
    if (u < k_trot_share) {
      const float s = smoothstep(0.0F, 1.0F, u / k_trot_share);
      position = from + (to - from) * s;
      body_bob = std::abs(std::sin(u / k_trot_share * k_pi * 7.0F)) * 0.010F;
    } else {
      const float pecking = (u - k_trot_share) * leg_seconds;
      const float cycle = wrap(pecking + roll(hen_seed, 6U), 1.9F);
      if (cycle < 1.1F) {
        const float jab = wrap(cycle, 0.37F) / 0.37F;
        head_drop =
            jab < 0.35F ? jab / 0.35F : std::max(0.0F, 1.0F - (jab - 0.35F) / 0.4F);
      } else {
        head_turn =
            std::sin((cycle - 1.1F) * 7.0F + roll(hen_seed, 7U) * k_tau) * 40.0F;
      }
    }

    if (ctx.world_view.has_terrain()) {
      position.setY(ctx.world_view.terrain()->resolve_surface_world_y(
          position.x(), position.z(), 0.0F, position.y()));
    }
    const int breed = static_cast<int>(roll(hen_seed, 8U) * (k_hen_breeds - 0.01F));
    QMatrix4x4 body;
    body.translate(position + QVector3D(0.0F, body_bob, 0.0F));
    body.rotate(yaw, 0.0F, 1.0F, 0.0F);
    submit_render_instance(out,
                           RenderInstance{.archetype = &hen_body_archetype(breed),
                                          .world = body,
                                          .alpha_multiplier = ctx.alpha_multiplier});

    QMatrix4x4 head = body;
    const QVector3D neck_up(0.0F, 0.146F, 0.070F);
    const QVector3D neck_down(0.0F, 0.046F, 0.118F);
    head.translate(neck_up + (neck_down - neck_up) * head_drop);
    head.rotate(head_turn, 0.0F, 1.0F, 0.0F);
    head.rotate(72.0F * head_drop, 1.0F, 0.0F, 0.0F);
    submit_render_instance(out,
                           RenderInstance{.archetype = &hen_head_archetype(breed),
                                          .world = head,
                                          .alpha_multiplier = ctx.alpha_multiplier});
  }
}

} // namespace

auto resolve_home_activity_plan(const DrawContext& ctx,
                                bool carthage) -> HomeActivityPlan {
  return resolve_home_activity_plan(ctx, home_smoke_anchor(carthage));
}

auto resolve_home_activity_plan(const DrawContext& ctx,
                                const HomeSmokeAnchor& anchor) -> HomeActivityPlan {
  HomeActivityPlan plan;
  auto* activity = ctx.home_activity;
  if (activity == nullptr || ctx.entity == nullptr || ctx.template_prewarm ||
      activity->max_plumes == 0) {
    return plan;
  }
  const auto id = ctx.entity->get_id();
  if (!activity->inhabited(id)) {

    if (!anchor.valid() || resolve_building_state(ctx) != BuildingState::Destroyed) {
      return plan;
    }
    const float fallen_for = building_state_transition_age(
        static_cast<std::uint32_t>(id), ctx.animation_time);
    if (fallen_for < 0.0F || fallen_for > k_resident_fall_stagger +
                                              k_resident_body_linger +
                                              k_resident_body_sink_seconds) {
      return plan;
    }
    plan.mode = HomeActivityPlan::Mode::FallenResidents;
    plan.fallen_for = fallen_for;
    return plan;
  }
  if (!anchor.valid()) {
    return plan;
  }
  const float scale = ctx.model.column(1).toVector3D().length();
  const float pixels = ctx.screen_metrics.projected_radius_px_from_distance_sq(
      ctx.distance_sq, scale * 0.5F);
  if ((pixels >= 0 && pixels < 9) ||
      ctx.distance_sq > k_home_activity_far * k_home_activity_far) {
    return plan;
  }
  plan.mode = HomeActivityPlan::Mode::Live;
  plan.scale = scale;
  plan.pixels = pixels;
  plan.distance = std::sqrt(std::max(ctx.distance_sq, 0.0F));
  return plan;
}

void submit_home_activity(const DrawContext& ctx, ISubmitter& out, bool carthage) {
  submit_home_activity(ctx, out, carthage, resolve_home_activity_plan(ctx, carthage));
}

void submit_home_activity(const DrawContext& ctx,
                          ISubmitter& out,
                          bool carthage,
                          const HomeActivityPlan& plan) {
  submit_home_activity(ctx, out, carthage, plan, home_smoke_anchor(carthage));
}

void submit_home_activity(const DrawContext& ctx,
                          ISubmitter& out,
                          bool carthage,
                          const HomeActivityPlan& plan,
                          const HomeSmokeAnchor& source,
                          bool tenement) {
  if (plan.mode == HomeActivityPlan::Mode::None) {
    return;
  }
  auto* activity = ctx.home_activity;
  const auto id = ctx.entity->get_id();
  auto anchor = source;
  if (plan.mode == HomeActivityPlan::Mode::FallenResidents) {
    const float fallen_for = plan.fallen_for;
    DrawContext struck = ctx;
    struck.animation_time = ctx.animation_time - fallen_for;
    auto placed = ctx.model;
    placed.translate(anchor.doorstep);
    submit_doorstep_residents(
        struck, out, carthage, anchor, id, placed.column(3).toVector3D(), fallen_for);
    return;
  }
  if (const auto* unit = ctx.entity->get_component<Engine::Core::UnitComponent>();
      unit != nullptr && unit->building_upgraded) {
    raise_home_anchors(ctx, {.carthage = carthage, .tenement = tenement}, anchor);
  }
  const float scale = plan.scale;
  const float pixels = plan.pixels;
  constexpr float k_far = k_home_activity_far;
  const float distance = plan.distance;

  auto to_world = [&](const QVector3D& local) {
    auto placed = ctx.model;
    placed.translate(local);
    return placed.column(3).toVector3D();
  };
  auto visible = [&](const QVector3D& point, float radius) {
    if (ctx.submission_visibility == nullptr) {
      return false;
    }
    const auto* fog = ctx.submission_visibility->snapshot();
    const auto mode = ctx.submission_fog_mode == SubmissionFogMode::Ignore
                          ? SubmissionFogMode::Ignore
                          : SubmissionFogMode::VisibleOnly;
    if (mode != SubmissionFogMode::Ignore && fog != nullptr && fog->initialized &&
        !fog->is_visible_world(point.x(), point.z())) {
      return false;
    }
    return ctx.submission_visibility
        ->evaluate_sphere_with_margin(point, radius, mode, FogExtent::Anchor)
        .accepted();
  };

  const float intensity = activity->hearth_intensity(id, ctx.animation_time);
  if (intensity > 0.0F) {
    const auto vent = to_world(anchor.vent);
    const auto character = hearth_character(id);
    if (visible(vent, anchor.plume_radius * character.size * scale)) {

      const float puff =
          1.0F - character.puff_depth +
          (character.puff_depth *
           (0.5F + (0.5F * std::sin((ctx.animation_time * character.puff_rate * k_tau) +
                                    character.puff_phase))));

      const float far_fade = 1.0F - smoothstep(k_far * 0.72F, k_far, distance);

      const QVector3D cool = anchor.smoke_tint * QVector3D(0.94F, 0.97F, 1.03F);
      const QVector3D warm = anchor.smoke_tint * QVector3D(1.10F, 1.00F, 0.86F);

      const float dusk = 1.0F - (0.62F * activity->night());
      const QVector3D tint = (cool + ((warm - cool) * character.warmth)) * dusk;
      const float night_thin = 1.0F - (0.35F * activity->night());

      out.hearth_smoke(
          vent,
          tint,
          anchor.plume_radius * character.size * scale,
          std::clamp(intensity * character.density * puff * far_fade * night_thin *
                         activity->smoke.share(ctx.distance_sq) *
                         smoothstep(9.0F, 13.0F, pixels < 0.0F ? 13.0F : pixels),
                     0.0F,
                     1.0F),
          (ctx.animation_time * character.speed) + character.time_offset);
    }
  }

  // Awning, washing line and hens spread round the whole house, so they stay for as
  // long as any of it is on screen.
  const bool detailed =
      (pixels < 0 || pixels >= 14) && visible(ctx.model.column(3).toVector3D(), 4.8F);
  if (detailed) {
    DrawContext detail = ctx;
    detail.alpha_multiplier *=
        ambient_visibility(ctx.distance_sq, k_far, pixels, 14.0F);
    if (anchor.cloth_span > 0.0F) {
      const float parting = anchor.cloth_at_door
                                ? activity->curtain_parting(id, ctx.animation_time)
                                : 0.0F;
      submit_cloth(detail, out, anchor, id, parting);
    }
    if (anchor.shutter_width > 0.0F) {
      submit_shutters(detail, out, carthage, anchor, id);
    }
    if (anchor.max_laundry > 0) {
      submit_laundry(detail, out, carthage, anchor, id);
    }
    if (activity->hens && anchor.hens) {
      submit_hens(detail, out, anchor, id);
    }
  }
  const float house_gain = ambient_visibility(ctx.distance_sq, k_far, pixels, 9.0F);
  if (activity->night() > 0.02F) {
    const auto lamp = activity->lamp_state(id, ctx.animation_time);
    const auto lamp_at = to_world(anchor.lamp);
    if (lamp.strength > 0.01F && visible(lamp_at, 1.0F)) {
      Render::LocalLight light;
      light.position = lamp_at + QVector3D(0.0F, 0.45F, 0.0F);
      light.color = lamp.color;
      light.radius = 3.8F;
      light.intensity = 0.72F * lamp.strength * house_gain;
      out.local_light(light);
    }
  }

  if (!activity->actors_allowed || (pixels >= 0 && pixels < 22)) {
    return;
  }
  const auto& rig = nation_civilian_rig(carthage);
  const auto bowl = home_bowl_archetype(carthage);
  if (!rig.valid() || bowl == Render::Creature::k_invalid_archetype) {
    return;
  }
  const auto doorstep = to_world(anchor.doorstep);
  // Errands extend several metres beyond the door. Test the route envelope
  // against the frustum, then fade each actor at its actual lens position.
  if (!visible(doorstep, 4.8F)) {
    return;
  }
  const float actor_visibility =
      ambient_visibility(ctx.distance_sq, k_far, pixels, 22.0F);
  const float t = activity->gag(id, ctx.animation_time);
  if (t < 0.0F || t >= Spill::k_sequence_end) {

    submit_doorstep_residents(
        ctx, out, carthage, anchor, id, doorstep, -1.0F, actor_visibility);
    return;
  }

  const auto frame = door_frame(ctx, anchor, doorstep);
  const auto& outward = frame.outward;
  const float walked = spill_walk_metres(t);
  const auto position = ground(ctx, doorstep + (outward * walked), walked);

  const float yaw = yaw_of(outward);
  const float turn = resident_smooth(
      (t - (Spill::k_return_end - k_resident_turn_seconds)) / k_resident_turn_seconds);
  QMatrix4x4 world;
  world.translate(position);
  world.rotate(yaw + 180.0F * turn, 0, 1, 0);

  auto archetype = bowl;
  std::uint16_t clip = Animation::k_humanoid_walk_clip;
  float phase = walked / Spill::k_walk_metres_per_cycle;
  bool held = false;
  if (t < Spill::k_emerge_end) {

  } else if (t < Spill::k_trip_end) {

    clip = Animation::k_humanoid_react_stagger_clip;
    phase = (t - Spill::k_emerge_end) / (Spill::k_trip_end - Spill::k_emerge_end);
    held = true;
  } else if (t < Spill::k_sprawl_end) {

    archetype = rig.idle;
    clip = Animation::k_humanoid_dead_infantry_face_clip;
    phase = 0.0F;
    held = true;
  } else if (t < Spill::k_rise_end) {

    archetype = rig.idle;
    clip = Animation::k_humanoid_die_infantry_face_clip;
    phase =
        1.0F - ((t - Spill::k_sprawl_end) / (Spill::k_rise_end - Spill::k_sprawl_end));
    held = true;
  } else if (t < Spill::k_stare_end) {

    archetype = rig.idle;
    clip = Animation::k_humanoid_idle_clip;
    phase = (t - Spill::k_rise_end) * 0.4F;
  } else if (t < Spill::k_return_end) {
    archetype = rig.idle;
    clip = Animation::k_humanoid_idle_clip;
    phase = (t - Spill::k_rise_end) * 0.4F;
  } else {
    archetype = rig.idle;
    phase = (Spill::k_walk_out_metres - walked) / Spill::k_walk_metres_per_cycle;
  }

  begin_civilian_actors();
  add_civilian_actor(
      ctx,
      rig,
      CivilianActor{
          .archetype = archetype,
          .clip = clip,
          .phase = held ? std::clamp(phase, 0.0F, 1.0F) : phase - std::floor(phase),
          .world = world,
          .owner_id = static_cast<std::uint32_t>(id),
          .instance = 1U,
          .seed = mix(static_cast<std::uint32_t>(id) * 2654435761U),
          .distant = false,
      });
  submit_civilian_actors(out, actor_visibility);

  if (t >= Spill::k_trip_end) {

    auto puddle = doorstep + (outward * (Spill::k_walk_out_metres + 0.55F));
    puddle = ground(ctx, puddle, Spill::k_walk_out_metres + 0.55F);
    puddle.setY(puddle.y() + 0.01F);
    QMatrix4x4 spill;
    spill.translate(puddle);
    spill.rotate(yaw, 0, 1, 0);
    const float fade =
        1.0F - std::clamp((t - Spill::k_trip_end) /
                              (Spill::k_sequence_end - Spill::k_trip_end),
                          0.0F,
                          1.0F);
    submit_render_instance(
        out,
        RenderInstance{.archetype = &soup_puddle_archetype(),
                       .world = spill,
                       .alpha_multiplier = (0.30F + 0.55F * fade) * actor_visibility});
  }
}

} // namespace Render::GL
