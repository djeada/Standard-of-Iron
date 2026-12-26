#include "traversal_manifest.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

#include "animation/pose_curve.h"
#include "animation/pose_interpolation.h"
#include "animation/rig/pose_fk.h"
#include "animation/traversal/ground.h"
#include "animation/traversal/mount.h"
#include "animation/traversal/wall.h"

namespace Animation {
namespace {

using PoseFk::limb_segments;
using PoseFk::LimbAim;
using PoseFk::Mat3;
using PoseFk::multiply;
using PoseFk::radians;
using PoseFk::rot_x;
using PoseFk::rot_y;
using PoseFk::rot_z;
using PoseFk::sub;
using PoseFk::transform;
using PoseInterpolation::lerp;
using PoseInterpolation::smoothstep;
using namespace Traversal;

struct RootMotion {
  PoseVec3 path{};
  float turn{0.0F};
};

auto vault(float phase) -> RootMotion {
  PoseCurveSample<PathKey> const at{k_vault_path, phase};
  float const z = k_vault_from + ((k_vault_to - k_vault_from) * phase);
  return {{0.0F, at(&PathKey::up), z}};
}

auto tumble(float phase) -> RootMotion {
  return {{0.0F, 0.0F, k_tumble_length * phase}};
}

auto wall_run(float phase) -> RootMotion {
  PoseCurveSample<PathKey> const at{k_wall_run_path, phase};
  float const y = k_hang_height - (k_wall_run_rise * (1.0F - phase));
  return {{0.0F, y, at(&PathKey::forward)}};
}

auto climb(float phase) -> RootMotion {
  return {{0.0F, k_hang_height + (k_climb_rise * phase), -k_wall_distance}};
}

auto mantle(float phase) -> RootMotion {
  PoseCurveSample<PathKey> const at{k_mantle_path, phase};
  return {{0.0F, at(&PathKey::up), at(&PathKey::forward)}};
}

auto mount(float phase) -> RootMotion {
  PoseCurveSample<PathKey> const at{k_mount_path, phase};
  return {{at(&PathKey::forward), at(&PathKey::up), 0.0F}, at(&PathKey::turn)};
}

struct Track {
  std::span<const Key> keys{};
  std::span<const Hold> holds{};
  RootMotion (*path)(float){nullptr};
  bool mirror{false};

  [[nodiscard]] auto motion(float phase) const -> RootMotion {
    if (path == nullptr) {
      return {};
    }
    auto root = path(phase);
    if (mirror) {
      root.path.x = -root.path.x;
      root.turn = -root.turn;
    }
    return root;
  }
};

constexpr auto track_for(TraversalMove move) -> Track {
  switch (move) {
  case TraversalMove::Hop:
    return {k_hop};
  case TraversalMove::Leap:
    return {k_leap};
  case TraversalMove::Fall:
    return {k_fall};
  case TraversalMove::Land:
    return {k_land, k_land_holds};
  case TraversalMove::Tumble:
    return {k_tumble, k_tumble_holds, tumble};
  case TraversalMove::Vault:
    return {k_vault, k_vault_holds, vault};
  case TraversalMove::WallRun:
    return {k_wall_run, k_wall_run_holds, wall_run};
  case TraversalMove::Climb:
    return {k_climb, k_climb_holds, climb};
  case TraversalMove::Mantle:
    return {k_mantle, k_mantle_holds, mantle};
  case TraversalMove::MountLeft:
    return {k_mount, k_mount_left_holds, mount};
  case TraversalMove::MountRight:
    return {k_mount, k_mount_right_holds, mount, true};
  case TraversalMove::None:
  case TraversalMove::Count:
    break;
  }
  return {};
}

constexpr auto k_limb_count = static_cast<std::size_t>(Limb::FootR) + 1U;

// Interpolation needs increasing phases. The grip search also relies on
// chronological holds for each limb, even when they span two cycles.
static_assert([] {
  for (int i = 1; i < static_cast<int>(TraversalMove::Count); ++i) {
    auto const track = track_for(static_cast<TraversalMove>(i));
    auto const keys = track.keys;
    if (keys.size() < 2) {
      return false;
    }
    for (std::size_t j = 1; j < keys.size(); ++j) {
      if (keys[j].phase <= keys[j - 1].phase) {
        return false;
      }
    }
    std::array<float, k_limb_count> last_end{};
    last_end.fill(std::numeric_limits<float>::lowest());
    for (auto const& hold : track.holds) {
      auto& previous_end = last_end[static_cast<std::size_t>(hold.limb)];
      if (hold.from > hold.to || previous_end > hold.from) {
        return false;
      }
      previous_end = hold.to;
    }
  }
  return true;
}());

auto sample(const Track& track, float phase) -> Key {
  PoseCurveSample<Key> const at{track.keys, phase};
  auto const aim = [&](LimbAim Key::*limb) {
    return LimbAim{at([&](const Key& k) { return (k.*limb).pitch; }),
                   at([&](const Key& k) { return (k.*limb).splay; }),
                   at([&](const Key& k) { return (k.*limb).yaw; }),
                   at([&](const Key& k) { return (k.*limb).bend; })};
  };
  Key const key{.phase = phase,
                .hips = {at([](const Key& k) { return k.hips.x; }),
                         at([](const Key& k) { return k.hips.y; }),
                         at([](const Key& k) { return k.hips.z; })},
                .tip = at(&Key::tip),
                .roll = at(&Key::roll),
                .turn = at(&Key::turn),
                .pitch = at(&Key::pitch),
                .lean = at(&Key::lean),
                .twist = at(&Key::twist),
                .look = at(&Key::look),
                .arm_l = aim(&Key::arm_l),
                .arm_r = aim(&Key::arm_r),
                .leg_l = aim(&Key::leg_l),
                .leg_r = aim(&Key::leg_r),
                .toe_l = at(&Key::toe_l),
                .toe_r = at(&Key::toe_r)};
  return track.mirror ? mirrored(key, phase) : key;
}

// Where a limb is drawn to by what it holds, and how firmly.
struct Grip {
  PoseVec3 at{};
  float toe{0.0F};
  float weight{0.0F};
};

struct Neighbours {
  const Hold* last{nullptr};
  const Hold* next{nullptr};
};

auto nearby_holds(std::span<const Hold> holds, float phase) {
  std::array<Neighbours, k_limb_count> result{};
  for (auto const& hold : holds) {
    auto& pair = result[static_cast<std::size_t>(hold.limb)];
    if (hold.from <= phase) {
      pair.last = &hold;
    } else if (pair.next == nullptr) {
      pair.next = &hold;
    }
  }
  return result;
}

auto grip_of(Neighbours pair, bool on_wall, float phase) -> Grip {
  auto const [last, next] = pair;
  // A free limb homes in on its hold, and lets go of it, over this much of a move.
  constexpr float k_homing = 0.14F;
  // From hold to hold it swings clear of the stone.
  constexpr float k_clearance = 0.15F;
  if (last != nullptr && phase <= last->to) {
    return {last->at, last->toe, 1.0F};
  }
  if (last != nullptr && next != nullptr && on_wall) {
    float const t = (phase - last->to) / (next->from - last->to);
    float const s = smoothstep(t);
    auto at = lerp(last->at, next->at, s);
    at.z -= k_clearance * std::sin(std::numbers::pi_v<float> * t);
    return {at, last->toe + ((next->toe - last->toe) * s), 1.0F};
  }
  float const left =
      last != nullptr ? 1.0F - smoothstep((phase - last->to) / k_homing) : 0.0F;
  float const near =
      next != nullptr ? 1.0F - smoothstep((next->from - phase) / k_homing) : 0.0F;
  if (left >= near) {
    return last != nullptr ? Grip{last->at, last->toe, left} : Grip{};
  }
  return {next->at, next->toe, near};
}

// Bends a limb so that it ends at `end`, with the joint on the side where the
// key pose has it. What is out of reach is pointed at.
void reach(PoseVec3 root, PoseVec3& joint, PoseVec3& end, float upper, float lower) {
  auto const length = [](PoseVec3 v) {
    return std::sqrt((v.x * v.x) + (v.y * v.y) + (v.z * v.z));
  };
  auto const dot = [](PoseVec3 a, PoseVec3 b) {
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
  };
  auto const span = sub(end, root);
  float const wanted = std::max(length(span), 1.0e-4F);
  auto const along = scaled(span, 1.0F / wanted);
  float const far =
      std::clamp(wanted, std::abs(upper - lower) + 1.0e-3F, (upper + lower) * 0.999F);
  end = add(root, scaled(along, far));
  auto const out = sub(joint, root);
  auto side = sub(out, scaled(along, dot(out, along)));
  float const sideways = length(side);
  side =
      sideways > 1.0e-4F ? scaled(side, 1.0F / sideways) : PoseVec3{0.0F, 0.0F, 1.0F};
  float const foot = ((upper * upper) - (lower * lower) + (far * far)) / (2.0F * far);
  float const height = std::sqrt(std::max(0.0F, (upper * upper) - (foot * foot)));
  joint = add(add(root, scaled(along, foot)), scaled(side, height));
}

} // namespace

auto traversal_holds(TraversalMove move) noexcept -> std::span<const TraversalHold> {
  return track_for(move).holds;
}

auto traversal_path(TraversalMove move, float phase) noexcept -> PoseVec3 {
  return track_for(move).motion(phase).path;
}

auto traversal_turn(TraversalMove move, float phase) noexcept -> float {
  return track_for(move).motion(phase).turn;
}

auto resolve_traversal_pose(TraversalMove move,
                            float phase) noexcept -> HumanoidJoints {
  auto const track = track_for(move);
  if (track.keys.empty()) {
    return {};
  }
  auto const key = sample(track, phase);
  constexpr PoseFk::HumanoidRigMetrics rig{};
  Mat3 const body =
      multiply(rot_y(radians(key.turn)),
               multiply(rot_x(radians(key.tip)), rot_z(radians(key.roll))));
  Mat3 const chest =
      multiply(body,
               multiply(rot_x(radians(key.pitch)),
                        multiply(rot_z(radians(key.lean)), rot_y(radians(key.twist)))));

  HumanoidJoints joints;
  auto const up_the_trunk = [&](float x, float y) {
    return add(key.hips, transform(chest, {x, y, 0.0F}));
  };
  joints.pelvis = key.hips;
  joints.neck_base = up_the_trunk(0.0F, rig.neck_rise);
  joints.shoulder_l = up_the_trunk(-rig.shoulder_half_width, rig.shoulder_rise);
  joints.shoulder_r = up_the_trunk(rig.shoulder_half_width, rig.shoulder_rise);
  joints.head = add(joints.neck_base,
                    transform(multiply(chest, rot_x(radians(key.look))),
                              {0.0F, rig.head_rise, 0.0F}));

  auto const [path, turn] = track.motion(phase);
  Mat3 const to_him = rot_y(radians(-turn));
  auto const neighbours = nearby_holds(track.holds, phase);
  bool const on_wall = traversal_is_on_wall(move);
  auto const draw_to_hold = [&](Limb limb,
                                PoseVec3 root,
                                PoseVec3& joint,
                                PoseVec3& end,
                                float upper,
                                float lower) {
    auto const grip =
        grip_of(neighbours[static_cast<std::size_t>(limb)], on_wall, phase);
    if (grip.weight > 0.0F) {
      end = lerp(end, transform(to_him, sub(grip.at, path)), grip.weight);
      reach(root, joint, end, upper, lower);
    }
    return grip;
  };
  auto const arm = [&](Limb limb,
                       float side,
                       const LimbAim& aim,
                       PoseVec3 shoulder,
                       PoseVec3& elbow,
                       PoseVec3& hand) {
    auto const bones = limb_segments(aim, side, 1.0F, chest);
    elbow = add(shoulder, scaled(bones.upper, rig.upper_arm_len));
    hand = add(elbow, scaled(bones.lower, rig.fore_arm_len));
    (void)draw_to_hold(
        limb, shoulder, elbow, hand, rig.upper_arm_len, rig.fore_arm_len);
  };
  auto const leg = [&](Limb limb,
                       float side,
                       const LimbAim& aim,
                       float toe,
                       PoseVec3& knee,
                       PoseVec3& foot) {
    auto const hip = add(
        key.hips, transform(body, {side * rig.hip_half_width, -rig.hip_drop, 0.0F}));
    auto const bones = limb_segments(aim, side, -1.0F, body);
    knee = add(hip, scaled(bones.upper, rig.upper_leg_len));
    foot = add(knee, scaled(bones.lower, rig.lower_leg_len));
    auto const grip =
        draw_to_hold(limb, hip, knee, foot, rig.upper_leg_len, rig.lower_leg_len);
    // A free foot keeps its angle to the shin, a planted one to what it is on.
    auto const shin = sub(foot, knee);
    float const free = std::atan2(shin.z, -shin.y) + radians(toe);
    return free + ((radians(grip.toe) - free) * grip.weight);
  };
  arm(Limb::HandL, -1.0F, key.arm_l, joints.shoulder_l, joints.elbow_l, joints.hand_l);
  arm(Limb::HandR, 1.0F, key.arm_r, joints.shoulder_r, joints.elbow_r, joints.hand_r);
  joints.foot_pitch_l =
      leg(Limb::FootL, -1.0F, key.leg_l, key.toe_l, joints.knee_l, joints.foot_l);
  joints.foot_pitch_r =
      leg(Limb::FootR, 1.0F, key.leg_r, key.toe_r, joints.knee_r, joints.foot_r);
  return joints;
}

} // namespace Animation
