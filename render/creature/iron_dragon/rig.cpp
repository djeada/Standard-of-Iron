#include "rig.h"

#include "game/units/iron_dragon_geometry.h"

namespace Render::GL::IronDragon {
namespace {
namespace Dragon = Game::Units::IronDragonGeometry;

void pivot(QMatrix4x4& frame, V at, float degrees, V axis) {
  frame.translate(at);
  frame.rotate(degrees, axis);
  frame.translate(-at);
}

void pose_head(Rig& rig, const Posture& p, float aim_down) {
  auto neck = rig.body;
  // A steep shot needs the muzzle lower than the base of the skull. Raise
  // the neck to meet it, so locking the jaws barely moves the torso.
  float const bend = p.neck + p.lock * .50F * (34.F - aim_down);
  for (unsigned i = 0; i < rig.neck.size(); ++i) {
    pivot(neck, k_neck[i], p.swivel * .15F, {0, 1, 0});
    pivot(neck, k_neck[i], bend / 3.F, {1, 0, 0});
    rig.neck[i] = neck;
  }
  auto& head = rig.head;
  head = neck;
  head.translate(k_neck.back());
  head.rotate(.55F * p.swivel, 0, 1, 0);
  float const neutral = p.nod - bend * .63F;
  head.rotate(neutral + (aim_down - p.pitch - bend - neutral) * p.lock, 1, 0, 0);
  head.rotate(p.tilt, 0, 0, 1);
  rig.jaw = head;
  rig.jaw.rotate(p.jaw, 1, 0, 0);

  // The head pitches down for close targets. Translate the whole skeleton
  // through the lunge so the jaws still pass through the release socket.
  V const socket{0, Dragon::k_mouth_height, Dragon::k_mouth_forward};
  QMatrix4x4 shift;
  shift.translate((socket - head.map(k_throat)) * p.lock);
  rig.body = shift * rig.body;
  for (auto& joint : rig.neck) {
    joint = shift * joint;
  }
  head = shift * head;
  rig.jaw = shift * rig.jaw;
}

void pose_wings(Rig& rig, const Posture& p) {
  for (unsigned i = 0; i < k_wings.size(); ++i) {
    auto const& w = k_wings[i];
    auto& arm = rig.wings[i];
    float const s = i ? 1.F : -1.F;
    arm.arm = rig.body;
    pivot(arm.arm, w.shoulder, p.wings[i].stroke * s, {0, 0, 1});
    auto frame = arm.arm;
    for (unsigned j = 0; j < arm.sails.size(); ++j) {
      // Each panel inherits its neighbour's fold and turns around their
      // common finger. No gap can open on the recovery stroke.
      pivot(
          frame, w.wrist, -s * p.wings[i].fold[j], (w.tips[j] - w.wrist).normalized());
      arm.sails[j] = frame;
    }
  }
}

void pose_feet(Rig& rig, const Posture& p) {
  for (unsigned i = 0; i < k_legs.size(); ++i) {
    auto const& leg = k_legs[i];
    auto& frames = rig.legs[i];
    frames.thigh = rig.body;
    pivot(frames.thigh, leg.socket, p.tuck[i], {1, 0, 0});
    frames.shank = frames.thigh;
    pivot(frames.shank, leg.knee, -p.tuck[i] * .54F, {1, 0, 0});
    frames.foot = frames.shank;
    pivot(frames.foot, leg.ankle, p.grip[i], {1, 0, 0});
  }
}
} // namespace

auto articulate(const Posture& p, float sink, float aim_down) -> Rig {
  Rig rig;
  rig.body.translate(0, Dragon::k_flight_height + p.lift - 1.95F * sink, p.advance);
  rig.body.rotate(p.pitch, 1, 0, 0);
  rig.body.rotate(p.roll, 0, 0, 1);
  pose_head(rig, p, aim_down);
  pose_wings(rig, p);
  pose_feet(rig, p);
  rig.heart = rig.body;
  rig.heart.scale(1.F + .036F * p.breathe + .12F * p.heat);
  auto tail = rig.body;
  tail.translate(k_hip);
  for (unsigned i = 0; i < k_tail_count; ++i) {
    tail.rotate(p.sway[i], 0, 1, 0);
    tail.rotate(p.curl[i], 1, 0, 0);
    rig.tail[i] = tail;
    tail.translate(0, 0, -k_link);
  }
  return rig;
}
} // namespace Render::GL::IronDragon
