#include "showcase_pose_manifest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

#include "rig/pose_fk.h"
#include "showcase/keyframes.h"
#include "showcase/spectator_keyframes.h"

namespace Animation {

namespace {

using PoseFk::identity;
using PoseFk::limb_segments;
using PoseFk::LimbSegments;
using PoseFk::Mat3;
using PoseFk::multiply;
using PoseFk::radians;
using PoseFk::ramp;
using PoseFk::rot_x;
using PoseFk::rot_y;
using PoseFk::rot_z;
using PoseFk::smoothstep;
using PoseFk::sub;
using PoseFk::transform;
using Showcase::Angles;
using Showcase::Key;
using Move = HumanoidShowcaseMove;

struct Travel {
  float start{0.0F};
  float duration{0.0F};
  float x{0.0F};
  float z{0.0F};
};

struct MoveSpec {
  Move move{Move::None};
  std::string_view name{"showcase_none"};
  float seconds{1.0F};
  std::span<const Key> keys{};
  float release{-1.0F};
  Travel travel{};
};

// One row per public move, in enum order. The first row handles invalid IDs.
constexpr auto k_moves = std::to_array<MoveSpec>({
    {},
    {Move::Jump, "showcase_jump", 1.6F, Showcase::k_jump_keys},
    {Move::FrontFlip,
     "showcase_front_flip",
     1.7F,
     Showcase::k_front_flip_keys,
     -1.0F,
     {.start = 0.18F, .duration = 0.66F, .z = 1.55F}},
    {Move::Handstand, "showcase_handstand", 3.4F, Showcase::k_handstand_keys},
    {Move::SideAerial,
     "showcase_side_aerial",
     1.9F,
     Showcase::k_side_aerial_keys,
     -1.0F,
     {.start = 0.10F, .duration = 0.78F, .x = -2.62F}},
    {Move::SwordFlourish,
     "showcase_sword_flourish",
     2.6F,
     Showcase::k_sword_flourish_keys,
     k_showcase_sword_flourish_markers.contact},
    {Move::SpearThrow,
     "showcase_spear_throw",
     2.2F,
     Showcase::k_spear_throw_keys,
     k_showcase_spear_throw_markers.contact,
     {.start = 0.30F, .duration = 0.34F, .z = 0.52F}},
    {Move::RestSit, "showcase_rest_sit", 6.0F, Showcase::k_rest_sit_keys},
    {Move::RestSitKnees,
     "showcase_rest_sit_knees",
     7.0F,
     Showcase::k_rest_sit_knees_keys},
    {Move::RestKneel, "showcase_rest_kneel", 5.0F, Showcase::k_rest_kneel_keys},
    {Move::RestSitDown, "showcase_rest_sit_down", 1.6F, Showcase::k_rest_sit_down_keys},
    {Move::RestSitKneesDown,
     "showcase_rest_sit_knees_down",
     1.7F,
     Showcase::k_rest_sit_knees_down_keys},
    {Move::TauntDismissive,
     "showcase_taunt_dismissive",
     4.8F,
     Showcase::k_taunt_dismissive_keys},
    {Move::TauntCynical,
     "showcase_taunt_cynical",
     6.4F,
     Showcase::k_taunt_cynical_keys},
    {Move::GestureTalk, "showcase_gesture_talk", 2.6F, Showcase::k_gesture_talk_keys},
    {Move::GesturePoint,
     "showcase_gesture_point",
     2.2F,
     Showcase::k_gesture_point_keys},
    {Move::GestureShrug,
     "showcase_gesture_shrug",
     1.8F,
     Showcase::k_gesture_shrug_keys},
    {Move::GestureNod, "showcase_gesture_nod", 1.4F, Showcase::k_gesture_nod_keys},
    {Move::GestureCrossed,
     "showcase_gesture_crossed",
     4.0F,
     Showcase::k_gesture_crossed_keys},
    {Move::GestureSalute,
     "showcase_gesture_salute",
     2.0F,
     Showcase::k_gesture_salute_keys},
    {Move::GestureChin, "showcase_gesture_chin", 4.0F, Showcase::k_gesture_chin_keys},
    {Move::GestureOpen, "showcase_gesture_open", 2.0F, Showcase::k_gesture_open_keys},
    {Move::GestureRead, "showcase_gesture_read", 3.2F, Showcase::k_gesture_read_keys},
    {Move::GesturePresent,
     "showcase_gesture_present",
     2.2F,
     Showcase::k_gesture_present_keys},
    {Move::GestureRecoil,
     "showcase_gesture_recoil",
     2.6F,
     Showcase::k_gesture_recoil_keys},
    {Move::Row, "showcase_row", 1.6F, Showcase::k_row_keys},
    {Move::RowRest, "showcase_row_rest", 5.0F, Showcase::k_row_rest_keys},
    {Move::SpectateWatch,
     "showcase_spectate_watch",
     6.4F,
     Showcase::k_spectate_watch_keys},
    {Move::SpectateTalk,
     "showcase_spectate_talk",
     4.6F,
     Showcase::k_spectate_talk_keys},
    {Move::SpectateClap,
     "showcase_spectate_clap",
     1.4F,
     Showcase::k_spectate_clap_keys},
    {Move::SpectateJeer,
     "showcase_spectate_jeer",
     3.2F,
     Showcase::k_spectate_jeer_keys},
    {Move::SpectateRise,
     "showcase_spectate_rise",
     0.8F,
     Showcase::k_spectate_rise_keys},
    {Move::SpectateCheer,
     "showcase_spectate_cheer",
     1.0F,
     Showcase::k_spectate_cheer_keys},
    {Move::SpectateFist,
     "showcase_spectate_fist",
     1.3F,
     Showcase::k_spectate_fist_keys},
});

static_assert(k_moves.size() == k_humanoid_showcase_move_count);
static_assert(static_cast<std::size_t>(Move::TauntDismissive) ==
              1U + k_humanoid_showcase_clip_count);
static_assert(static_cast<std::size_t>(Move::GestureTalk) ==
              1U + k_humanoid_showcase_clip_count + k_humanoid_taunt_clip_count);
static_assert(k_moves.size() ==
              1U + k_humanoid_showcase_clip_count + k_humanoid_taunt_clip_count +
                  k_humanoid_gesture_clip_count + k_humanoid_row_clip_count +
                  k_humanoid_spectate_clip_count);
static_assert([] {
  for (std::size_t i = 1; i < k_moves.size(); ++i) {
    auto const& spec = k_moves[i];
    auto const keys = spec.keys;
    if (static_cast<std::size_t>(spec.move) != i ||
        !spec.name.starts_with("showcase_") || spec.seconds <= 0.0F ||
        keys.size() < 3 || keys.front().t != 0.0F || keys.back().t != 1.0F) {
      return false;
    }
    for (std::size_t j = 1; j < keys.size(); ++j) {
      if (keys[j].t <= keys[j - 1].t) {
        return false;
      }
    }
  }
  return true;
}());

[[nodiscard]] auto spec_for(Move move) noexcept -> const MoveSpec& {
  auto const i = static_cast<std::size_t>(move);
  return i < k_moves.size() ? k_moves[i] : k_moves.front();
}

// Both interpolators use the same named channels. No flattened pose or
// parallel index table needs updating when a new channel is added.
template <typename Blend, typename... Keys>
auto interpolate(float phase, Blend blend, const Keys&... keys) noexcept -> Key {
  auto const angles = [&](const auto&... a) -> Angles {
    return {blend(a.pitch...), blend(a.roll...), blend(a.yaw...)};
  };
  auto const aim = [&](const auto&... a) -> PoseFk::LimbAim {
    return {blend(a.pitch...), blend(a.splay...), blend(a.yaw...), blend(a.bend...)};
  };
  return {
      .t = phase,
      .root = {blend(keys.root.x...), blend(keys.root.y...), blend(keys.root.z...)},
      .body = angles(keys.body...),
      .spine = angles(keys.spine...),
      .head_pitch = blend(keys.head_pitch...),
      .blade = {blend(keys.blade.pitch...),
                blend(keys.blade.yaw...),
                blend(keys.blade.amount...)},
      .arms = {aim(keys.arms.left...), aim(keys.arms.right...)},
      .legs = {aim(keys.legs.left...), aim(keys.legs.right...)},
  };
}

[[nodiscard]] auto
sample_key(std::span<const Key> keys, float phase, bool periodic) noexcept -> Key {
  phase = std::clamp(phase, 0.0F, 1.0F);
  if (!periodic && std::isnan(phase)) {
    return keys.back();
  }
  if (!periodic && phase <= keys.front().t) {
    return keys.front();
  }
  std::size_t const n = keys.size();
  std::size_t i = 0;
  while (i + 2 < n && phase > keys[i + 1].t) {
    ++i;
  }
  auto const& a = keys[i];
  auto const& b = keys[i + 1];
  float const span = std::max(1.0e-5F, b.t - a.t);
  float const u = std::clamp((phase - a.t) / span, 0.0F, 1.0F);
  if (!periodic) {
    auto const linear = [t = smoothstep(u)](float x, float y) {
      return x + ((y - x) * t);
    };
    return interpolate(phase, linear, a, b);
  }

  // Periodic Hermite tangents straddle the join. Skip the repeated end key.
  auto const& before = i == 0 ? keys[n - 2] : keys[i - 1];
  auto const& after = i + 2 >= n ? keys[1] : keys[i + 2];
  float const t_before = i == 0 ? before.t - 1.0F : before.t;
  float const t_after = i + 2 >= n ? after.t + 1.0F : after.t;
  float const span_before = std::max(1.0e-5F, a.t - t_before);
  float const span_after = std::max(1.0e-5F, t_after - b.t);
  float const u2 = u * u;
  float const u3 = u2 * u;
  float const h00 = 2.0F * u3 - 3.0F * u2 + 1.0F;
  float const h10 = u3 - 2.0F * u2 + u;
  float const h01 = -2.0F * u3 + 3.0F * u2;
  float const h11 = u3 - u2;

  auto const cubic = [&](float p, float x, float y, float next) {
    float const slope = (y - x) / span;
    float const m_a = 0.5F * (slope + (x - p) / span_before);
    float const m_b = 0.5F * (slope + (next - y) / span_after);
    return h00 * x + h10 * span * m_a + h01 * y + h11 * span * m_b;
  };
  return interpolate(phase, cubic, before, a, b, after);
}

auto rotation(Angles angles) noexcept -> Mat3 {
  return multiply(rot_x(radians(angles.pitch)),
                  multiply(rot_z(radians(angles.roll)), rot_y(radians(angles.yaw))));
}

} // namespace

auto humanoid_showcase_move_name(HumanoidShowcaseMove move) noexcept
    -> std::string_view {
  return spec_for(move).name;
}

auto humanoid_showcase_move_from_name(std::string_view name) noexcept
    -> HumanoidShowcaseMove {
  constexpr std::string_view prefix = "showcase_";
  if (name.starts_with(prefix)) {
    name.remove_prefix(prefix.size());
  }
  for (auto const& spec : k_moves) {
    if (name == spec.name.substr(prefix.size())) {
      return spec.move;
    }
  }
  return Move::None;
}

auto humanoid_showcase_move_duration(HumanoidShowcaseMove move) noexcept -> float {
  return spec_for(move).seconds;
}

auto humanoid_showcase_move_frames(HumanoidShowcaseMove move) noexcept
    -> std::uint32_t {
  constexpr float k_bake_fps = 30.0F;
  return static_cast<std::uint32_t>(
      std::lround(humanoid_showcase_move_duration(move) * k_bake_fps));
}

auto humanoid_showcase_root_travel(HumanoidShowcaseMove move,
                                   float phase) noexcept -> PoseVec3 {
  auto const& travel = spec_for(move).travel;
  if (travel.duration == 0.0F) {
    return {};
  }
  float const t = ramp(std::clamp(phase, 0.0F, 1.0F), travel.start, travel.duration);
  return {travel.x * t, 0.0F, travel.z * t};
}

auto humanoid_showcase_release_phase(HumanoidShowcaseMove move) noexcept -> float {
  return spec_for(move).release;
}

auto resolve_humanoid_showcase_pose(const HumanoidShowcasePoseInputs& inputs) noexcept
    -> HumanoidShowcasePoseSample {
  auto const keys = spec_for(inputs.move).keys;
  if (keys.empty()) {
    return {};
  }
  Key const key = sample_key(keys,
                             inputs.phase,
                             humanoid_showcase_move_is_taunt(inputs.move) ||
                                 humanoid_showcase_move_is_gesture(inputs.move) ||
                                 humanoid_showcase_move_is_rowing(inputs.move) ||
                                 humanoid_showcase_move_is_spectating(inputs.move));
  HumanoidShowcaseRig const& rig = inputs.rig;

  Mat3 const spine = rotation(key.spine);

  PoseVec3 const pelvis{0.0F, rig.pelvis_y, 0.0F};
  PoseVec3 const neck = add(pelvis, transform(spine, {0.0F, rig.neck_rise, 0.0F}));
  PoseVec3 const shoulder_center =
      add(pelvis, transform(spine, {0.0F, rig.shoulder_rise, 0.0F}));
  PoseVec3 const shoulder_l =
      add(shoulder_center, transform(spine, {-rig.shoulder_half_width, 0.0F, 0.0F}));
  PoseVec3 const shoulder_r =
      add(shoulder_center, transform(spine, {rig.shoulder_half_width, 0.0F, 0.0F}));
  PoseVec3 const head = add(neck,
                            transform(multiply(spine, rot_x(radians(key.head_pitch))),
                                      {0.0F, rig.head_rise, 0.0F}));

  LimbSegments const arm_l = limb_segments(key.arms.left, -1.0F, 1.0F, spine);
  LimbSegments const arm_r = limb_segments(key.arms.right, 1.0F, 1.0F, spine);
  PoseVec3 const elbow_l = add(shoulder_l, scaled(arm_l.upper, rig.upper_arm_len));
  PoseVec3 const hand_l = add(elbow_l, scaled(arm_l.lower, rig.fore_arm_len));
  PoseVec3 const elbow_r = add(shoulder_r, scaled(arm_r.upper, rig.upper_arm_len));
  PoseVec3 const hand_r = add(elbow_r, scaled(arm_r.lower, rig.fore_arm_len));

  Mat3 const upright = identity();
  PoseVec3 const hip_l = add(pelvis, {-rig.hip_half_width, -rig.hip_drop, 0.0F});
  PoseVec3 const hip_r = add(pelvis, {rig.hip_half_width, -rig.hip_drop, 0.0F});
  LimbSegments const leg_l = limb_segments(key.legs.left, -1.0F, -1.0F, upright);
  LimbSegments const leg_r = limb_segments(key.legs.right, 1.0F, -1.0F, upright);
  PoseVec3 const knee_l = add(hip_l, scaled(leg_l.upper, rig.upper_leg_len));
  PoseVec3 const foot_l = add(knee_l, scaled(leg_l.lower, rig.lower_leg_len));
  PoseVec3 const knee_r = add(hip_r, scaled(leg_r.upper, rig.upper_leg_len));
  PoseVec3 const foot_r = add(knee_r, scaled(leg_r.lower, rig.lower_leg_len));

  Mat3 const body = rotation(key.body);
  float const height = std::max(0.1F, inputs.height_scale);

  auto place = [&](PoseVec3 p) {
    return scaled(add(transform(body, sub(p, pelvis)), key.root), height);
  };

  HumanoidShowcasePoseSample sample{};
  sample.active = true;
  sample.pelvis = place(pelvis);
  sample.neck_base = place(neck);
  sample.head = place(head);
  sample.shoulder_l = place(shoulder_l);
  sample.shoulder_r = place(shoulder_r);
  sample.elbow_l = place(elbow_l);
  sample.elbow_r = place(elbow_r);
  sample.hand_l = place(hand_l);
  sample.hand_r = place(hand_r);
  sample.knee_l = place(knee_l);
  sample.knee_r = place(knee_r);
  sample.foot_l = place(foot_l);
  sample.foot_r = place(foot_r);

  if (key.blade.amount > 0.01F) {
    PoseVec3 const raw = transform(
        multiply(rot_y(radians(key.blade.yaw)), rot_x(-radians(key.blade.pitch))),
        {0.0F, 1.0F, 0.0F});
    sample.grip_axis_r = transform(body, transform(spine, raw));
    sample.has_grip_axis = true;
  }
  return sample;
}

} // namespace Animation
