#include "rig.h"

#include <QQuaternion>

#include <algorithm>

#include "game/units/iron_dragon_geometry.h"

namespace Render::GL::IronDragon {
namespace {
namespace Dragon = Game::Units::IronDragonGeometry;
using Q = QQuaternion;

auto turn(float degrees, V axis) -> Q {
  return Q::fromAxisAndAngle(axis, degrees);
}
auto pitched(float degrees) -> Q {
  return turn(degrees, {1, 0, 0});
}
auto yawed(float degrees) -> Q {
  return turn(degrees, {0, 1, 0});
}
auto rolled(float degrees) -> Q {
  return turn(degrees, {0, 0, 1});
}

// Bones keep their own direction in the air and get their place from the one they hang
// on, so that a head can stay level on a body that heaves.
class Hanging {
public:
  void put(Bone bone, V pivot, V at, const Q& way) {
    auto& frame = m_rig.bones[static_cast<std::size_t>(bone)];
    frame.setToIdentity();
    frame.translate(at);
    frame.rotate(way);
    frame.translate(-pivot);
    m_ways[static_cast<std::size_t>(bone)] = way;
  }
  void hang(Bone bone, Bone from, V pivot, const Q& way) {
    put(bone, pivot, m_rig[from].map(pivot), way);
  }
  void bend(Bone bone, Bone from, V pivot, const Q& by) {
    hang(bone, from, pivot, way(from) * by);
  }
  [[nodiscard]] auto way(Bone bone) const -> const Q& {
    return m_ways[static_cast<std::size_t>(bone)];
  }
  [[nodiscard]] auto rig() -> Rig& { return m_rig; }

private:
  Rig m_rig;
  std::array<Q, k_bones> m_ways;
};

void pose_neck(Hanging& on, const Posture& p, float aim_down) {
  // The gaze is steady and the neck makes up for what the body does beneath it, more of
  // it the closer to the skull.
  constexpr std::array<float, k_neck_count> k_share{.08F, .22F, .42F, .64F, .84F};
  float const nod = p.nod + (aim_down - p.nod) * p.lock;
  Q const gaze = yawed(p.swivel) * pitched(nod) * rolled(p.tilt);
  Q const chest = on.way(Bone::Chest);
  Bone from = Bone::Chest;
  for (std::size_t i = 0; i < k_neck_count; ++i) {
    Bone const bone = Bone::Neck + i;
    on.hang(
        bone, from, k_neck[i], Q::slerp(chest, gaze, k_share[i]) * pitched(p.neck[i]));
    from = bone;
  }
  on.hang(Bone::Skull, from, k_nape, gaze);
  on.bend(Bone::Jaw, Bone::Skull, k_jaw_hinge, pitched(p.jaw));
}

void pose_tail(Hanging& on, const Posture& p) {
  Bone from = Bone::Hips;
  for (std::size_t i = 0; i < k_tail_count; ++i) {
    Bone const bone = Bone::Tail + i;
    on.bend(bone, from, tail_joint(i), yawed(p.sway[i]) * pitched(p.curl[i]));
    from = bone;
  }
}

void pose_legs(Hanging& on, const Posture& p) {
  for (std::size_t i = 0; i < k_legs.size(); ++i) {
    auto const& leg = k_legs[i];
    auto const& bent = p.legs[i];
    float const s = k_sides[i % 2];
    auto const bone = [i](LegBone part) {
      return leg_bone(i, part);
    };
    on.bend(bone(LegBone::Thigh),
            i < 2 ? Bone::Chest : Bone::Hips,
            leg.socket,
            rolled(s * bent.spread) * pitched(bent.hip));
    on.bend(bone(LegBone::Shank), bone(LegBone::Thigh), leg.knee, pitched(bent.knee));
    on.bend(bone(LegBone::Foot), bone(LegBone::Shank), leg.ankle, pitched(bent.ankle));
    on.bend(bone(LegBone::Toes), bone(LegBone::Foot), leg.toes, pitched(bent.toes));
  }
}

void pose_wings(Hanging& on, const Posture& p) {
  // As the wrist folds, the outer fingers close towards the first like a fan.
  constexpr std::array<float, k_finger_count> k_close{.06F, .42F, .78F, 1.06F};
  for (std::size_t i = 0; i < k_wings.size(); ++i) {
    auto const& w = k_wings[i];
    auto const& bent = p.wings[i];
    float const s = k_sides[i];
    Bone const arm = wing_bone(i, WingBone::Arm);
    Bone const forearm = wing_bone(i, WingBone::Forearm);
    Bone const hand = wing_bone(i, WingBone::Hand);
    on.bend(arm,
            Bone::Chest,
            w.shoulder,
            rolled(s * bent.stroke) * yawed(-s * bent.sweep) * pitched(bent.twist));
    on.bend(forearm, arm, w.elbow, yawed(-s * bent.elbow));
    on.bend(hand, forearm, w.wrist, yawed(s * bent.wrist) * pitched(bent.twist * .5F));
    for (std::size_t j = 0; j < k_finger_count; ++j) {
      auto const& finger = w.fingers[j];
      auto const across = [](V along) {
        return V::crossProduct(along, {0, 1, 0}).normalized();
      };
      Bone const inner = finger_bone(i, j, false);
      on.bend(inner,
              hand,
              w.wrist,
              yawed(-s * k_close[j] * bent.wrist) *
                  turn(bent.fingers[j] * .45F, across(finger.middle - w.wrist)));
      on.bend(finger_bone(i, j, true),
              inner,
              finger.middle,
              turn(bent.fingers[j], across(finger.tip - finger.middle)));
    }
  }
}
} // namespace

auto articulate(const Posture& p, float sink, float aim_down) -> Rig {
  Hanging on;
  V const middle{0, Dragon::k_flight_height + p.lift - 1.95F * sink, p.advance};
  Q const body = yawed(p.yaw) * pitched(p.pitch) * rolled(p.roll);
  on.put(Bone::Chest, {}, middle, body);
  on.bend(Bone::Hips, Bone::Chest, k_loin, pitched(p.arch) * rolled(-.35F * p.roll));
  pose_neck(on, p, aim_down);
  pose_tail(on, p);
  pose_legs(on, p);
  pose_wings(on, p);

  // The jaws pass through the release socket whatever the neck is doing. The whole
  // body follows through the lunge.
  Rig& rig = on.rig();
  V const socket{0, Dragon::k_mouth_height, Dragon::k_mouth_forward};
  QMatrix4x4 shift;
  shift.translate((socket - rig[Bone::Skull].map(k_throat)) * p.lock);
  for (auto& bone : rig.bones) {
    bone = shift * bone;
  }
  return rig;
}
} // namespace Render::GL::IronDragon
