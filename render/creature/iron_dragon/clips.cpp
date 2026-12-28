#include "clips.h"

#include <algorithm>
#include <cmath>

#include "game/units/iron_dragon_geometry.h"
#include "render/creature/animation_curves.h"

namespace Render::GL::IronDragon {
namespace {
using namespace Creature::Curve;
namespace Dragon = Game::Units::IronDragonGeometry;
constexpr auto k_release = Dragon::k_breath_release;

// Beats a second, and how much of each the wings spend pressing down.
constexpr float k_beat = .66F;
constexpr float k_down = .43F;

auto turns(float t) -> float {
  return t - std::floor(t);
}

// The wings do not swing evenly: they press down hard and are drawn up at leisure.
struct Beat {
  float height; // 1 at the top of the stroke, -1 at the bottom
  float press;  // how hard they push down on the air
  float draw;   // how far they are folded to slip back up through it
};
auto beat_at(float time) -> Beat {
  float const at = turns(time);
  bool const down = at < k_down;
  float const along = down ? at / k_down : (at - k_down) / (1.F - k_down);
  float const push = std::sin(along * k_pi);
  return {(down ? 1.F : -1.F) * std::cos(along * k_pi),
          down ? push : 0.F,
          down ? 0.F : push * push};
}

void blend(float& value, float target, float amount) {
  value += (target - value) * amount;
}

void watch(Posture& p, float t, float attention) {
  // Looks over one side, holds the gaze, then checks the other.
  constexpr std::array<Key, 9> k_gaze{{{0, 0},
                                       {.09F, -30},
                                       {.27F, -34},
                                       {.35F, -10},
                                       {.40F, -14},
                                       {.48F, 0},
                                       {.62F, 34},
                                       {.82F, 38},
                                       {1, 0}}};
  float const scan = turns(t / 9.4F);
  float const sniff = swell(scan, .13F, .17F, .21F, .255F);
  p.swivel = attention * keyed(scan, k_gaze);
  p.nod = attention * (12.F + 4.F * wave(scan * 3) - 10.F * sniff);
  p.tilt = attention * (7.F * blip(scan, .33F, .08F) - 9.F * blip(scan, .73F, .08F));
  p.jaw = 3.F + attention * (2.F * wave(scan * 4) + 9.F * sniff);
}

void fly(Posture& p, const Flight& f, float speed, float effort) {
  // Hanging in one place it stands almost upright and rows with all its might. On its
  // way it lies flat, beats less, and coasts between two or three beats.
  float const time = f.time * k_beat;
  float const coast = speed * swell(turns(f.time / 8.7F), .40F, .50F, .86F, 1.F);
  float const work = effort * (1.F - .94F * coast);
  float const reach = (46.F - 12.F * speed) * work;

  // The body answers the wings late: it is still rising when they start back up.
  float const heave = -cycle(time - .16F) * work;
  p.lift = (.17F - .07F * speed) * heave + .06F * wave(f.time * .17F);
  p.advance = .05F * wave(time - .05F) * work;
  p.pitch = -36.F * (1.F - speed) + 3.F * speed + 3.2F * wave(time - .02F) * work;
  p.arch = 15.F * (1.F - speed) - 2.5F * wave(time - .16F) * work;
  p.roll = -24.F * f.turn + 2.6F * wave(f.time * .13F);
  p.swivel += 16.F * f.turn;
  p.tilt -= 7.F * f.turn;
  // The neck gives as the chest comes up under it, and stretches as that falls away.
  constexpr std::array<float, k_neck_count> k_give{-5.F, -2.F, 3.F, 4.F, 2.F};
  constexpr std::array<float, k_neck_count> k_stretch{26.F, 20.F, 8.F, -4.F, -8.F};
  for (std::size_t i = 0; i < k_neck_count; ++i) {
    p.neck[i] = k_give[i] * heave + k_stretch[i] * speed * .8F +
                1.6F * wave(f.time * .19F - .11F * static_cast<float>(i));
  }

  for (std::size_t i = 0; i < p.wings.size(); ++i) {
    // In a bank the wing on the inside folds and sinks, the outer one reaches out.
    float const inside = std::max(0.F, k_sides[i] * f.turn);
    float const outside = std::max(0.F, -k_sides[i] * f.turn);
    float const uneven = .012F * k_sides[i];
    Beat const arm = beat_at(time - uneven);
    Beat const hand = beat_at(time - uneven - .055F);
    auto& w = p.wings[i];
    w.stroke = 5.F + arm.height * reach + coast * (7.F + 2.F * wave(f.time * .31F)) -
               6.F * inside + 5.F * outside;
    w.sweep = (-arm.height * (17.F - 7.F * speed) + 5.F * (1.F - speed)) * work +
              9.F * coast - 8.F * inside;
    w.twist = (15.F * arm.press - 21.F * arm.draw) * work + 3.F * coast;
    w.elbow = 5.F + 40.F * arm.draw * work + 9.F * coast + 20.F * inside;
    w.wrist = 4.F + 50.F * hand.draw * work + 8.F * coast + 24.F * inside;
    for (std::size_t j = 0; j < k_finger_count; ++j) {
      // Air bends the fingers up on the way down and trails them on the way up. The
      // longest are the last to come round.
      Beat const late = beat_at(time - uneven - .07F - .018F * static_cast<float>(j));
      float const soft = 1.F - .13F * static_cast<float>(j);
      w.fingers[j] =
          soft * ((19.F * late.press - 27.F * late.draw) * work + 9.F * coast +
                  1.5F * wave(f.time * 1.3F + .2F * j) * coast);
    }
  }

  for (std::size_t i = 0; i < p.legs.size(); ++i) {
    // They dangle below a hovering body and trail behind a flying one.
    bool const hind = i >= 2;
    float const swing = wave(time - .22F - .08F * static_cast<float>(i)) * work;
    auto& leg = p.legs[i];
    leg.spread = hind ? 5.F + 2.F * swing : 3.F;
    leg.hip =
        hind ? 18.F + 44.F * speed + 5.F * swing : -6.F + 52.F * speed + 4.F * swing;
    leg.knee =
        hind ? -16.F - 18.F * speed - 5.F * swing : -34.F - 26.F * speed - 5.F * swing;
    leg.ankle = hind ? 24.F + 30.F * speed + 6.F * swing : 26.F + 12.F * speed;
    leg.toes = 26.F + 24.F * speed + 5.F * swing;
  }

  for (std::size_t i = 0; i < k_tail_count; ++i) {
    // A wave runs down the tail and grows on its way, half a beat behind the hips.
    float const at = static_cast<float>(i);
    float const slack = .5F + .30F * at;
    p.curl[i] = slack * 2.1F * wave(time - .30F - .085F * at) * work +
                (1.F - speed) * (i < 4 ? 2.F : -3.4F) - speed * .6F;
    p.sway[i] = slack * (2.7F - 1.2F * speed) * wave(f.time * .23F - .075F * at) -
                (2.F + .5F * at) * f.turn;
  }
}

void strike(Posture& p, float t) {
  float const aim = swell(t, 0, .24F, .72F, 1);
  float const coil = swell(t, .02F, .25F, .31F, k_release - .01F);
  float const lunge = swell(t, .31F, k_release, .60F, .78F);
  float const stoop = swell(t, .10F, .22F, .28F, .40F);
  float const brake = swell(t, .33F, k_release, .56F, .72F);
  float const climb = swell(t, .56F, .70F, .80F, 1.F);
  p.heat = swell(t, .03F, .36F, .60F, .86F);
  p.flare = swell(t, k_release - .03F, k_release + .01F, .60F, .72F);
  p.lock = swell(t, .33F, k_release, .54F, .74F);

  // Down on the prey with half folded wings, then they open and hold the body in the
  // air behind the fire, before it rows back up to its height.
  p.lift += Dragon::flight_height(t) - Dragon::k_flight_height;
  blend(p.pitch, 24.F * stoop - 21.F * brake - 9.F * climb, aim);
  blend(p.arch, 13.F * brake - 6.F * stoop, aim);
  p.roll *= 1.F - aim;
  p.advance += -.16F * coil + .14F * lunge;
  blend(p.swivel, 0.F, aim);
  blend(p.tilt, 0.F, aim);
  blend(p.nod, 18.F - 16.F * coil + 8.F * lunge, aim);
  // The neck is drawn back like a bow and shot forward.
  constexpr std::array<float, k_neck_count> k_bow{-34.F, -30.F, -10.F, 18.F, 24.F};
  constexpr std::array<float, k_neck_count> k_shot{44.F, 40.F, 26.F, 6.F, -4.F};
  for (std::size_t i = 0; i < k_neck_count; ++i) {
    blend(p.neck[i], k_bow[i] * coil + k_shot[i] * lunge, aim);
  }
  float const tremble = wave(t * 31.F) * p.flare;
  p.jaw += 12.F * swell(t, .20F, .34F, .36F, .42F) +
           39.F * swell(t, .37F, k_release, .60F, .72F) + 1.6F * tremble;
  for (auto& w : p.wings) {
    blend(w.stroke, 34.F * coil + 10.F * stoop + 30.F * brake, aim * (1.F - climb));
    blend(w.sweep, 14.F * brake - 16.F * stoop, aim * (1.F - climb));
    blend(w.twist, -24.F * brake + 6.F * stoop, aim * (1.F - climb));
    blend(w.elbow, 4.F + 40.F * stoop, aim * (1.F - climb));
    blend(w.wrist, 2.F + 44.F * stoop, aim * (1.F - climb));
    for (auto& finger : w.fingers) {
      blend(finger, 16.F * brake - 6.F * stoop + 2.F * tremble, aim * (1.F - climb));
    }
  }
  for (std::size_t i = 0; i < p.legs.size(); ++i) {
    auto& leg = p.legs[i];
    float const reach = i < 2 ? 1.F : .8F;
    leg.hip += reach * (22.F * stoop - 52.F * brake);
    leg.knee += reach * (28.F * brake);
    leg.toes -= 44.F * brake;
    leg.spread += 8.F * brake;
  }
  for (std::size_t i = 0; i < k_tail_count; ++i) {
    float const at = static_cast<float>(i);
    float const lag = .016F * at;
    p.curl[i] += 5.F * swell(t - lag, .10F, .24F, .30F, .42F) -
                 7.F * swell(t - lag, .38F, .52F, .60F, .80F) * (i < 5 ? 1.F : -.7F);
  }
}

void flinch(Posture& p, const Flight& f) {
  float const hit = swell(f.flinch, 0, .12F, .20F, 1) * (1.F - p.lock);
  float const after = swell(f.flinch, .08F, .26F, .34F, 1) * (1.F - p.lock);
  float const side = f.recoil_side < 0 ? -1.F : 1.F;
  p.lift -= .16F * after;
  p.roll += 13.F * hit * side;
  p.yaw += 7.F * hit * side;
  p.pitch -= 7.F * hit;
  p.swivel += 26.F * hit * side;
  p.nod -= 20.F * hit;
  p.jaw += 26.F * hit;
  p.neck[0] -= 14.F * hit;
  p.neck[1] -= 10.F * hit;
  auto& struck = p.wings[side > 0 ? 0 : 1];
  struck.elbow += 34.F * hit;
  struck.wrist += 28.F * after;
  struck.stroke += 12.F * hit;
  for (std::size_t i = 0; i < k_tail_count; ++i) {
    p.sway[i] -= 6.F * side * after * wave(.25F - .05F * static_cast<float>(i));
  }
}

void fall(Posture& p, float t) {
  // The wings give way, it drops with them streaming above it, hits the ground and the
  // light ends come down last.
  float const limp = rise(t, .0F, .20F);
  float const fall_time = std::min(t / .52F, 1.F);
  float const landed = rise(t, .47F, .58F);
  float const settle = rise(t, .50F, .80F);
  float const bounce = blip(t, .61F, .085F);
  constexpr float k_drop = Dragon::k_flight_height - .62F;
  p.heat = 0.F;
  blend(p.lift, -k_drop * fall_time * fall_time + .16F * bounce - .20F * settle, limp);
  blend(p.advance, 0.F, limp);
  blend(p.pitch, 26.F * swell(t, .06F, .30F, .42F, .56F) + 3.F * settle, limp);
  blend(p.arch, 8.F * bounce - 6.F * settle, limp);
  blend(p.roll, 24.F * swell(t, .08F, .34F, .44F, .60F) + 13.F * settle, limp);
  blend(p.swivel, 28.F * settle, limp);
  blend(p.nod, -26.F * swell(t, .06F, .30F, .44F, .58F) + 16.F * settle, limp);
  blend(p.tilt, 34.F * settle, limp);
  blend(p.jaw, 30.F * swell(t, .02F, .20F, .44F, .62F) + 17.F * settle, limp);
  constexpr std::array<float, k_neck_count> k_slack{58.F, 48.F, 30.F, 12.F, 2.F};
  for (std::size_t i = 0; i < k_neck_count; ++i) {
    float const late = rise(t, .50F + .025F * i, .70F + .025F * i);
    blend(p.neck[i], k_slack[i] * late - 14.F * (1.F - late), limp);
  }
  for (std::size_t i = 0; i < p.wings.size(); ++i) {
    auto& w = p.wings[i];
    float const stream = swell(t, .04F, .26F, .46F, .66F);
    float const down = rise(t, .50F + .03F * i, .74F + .03F * i);
    blend(w.stroke, (i ? 58.F : 70.F) * stream - (i ? 24.F : 0.F) * down, limp);
    blend(w.sweep, -14.F * stream - 10.F * down, limp);
    blend(w.twist, -10.F * stream + 3.F * down, limp);
    blend(w.elbow, 26.F * stream + (i ? 22.F : 44.F) * down, limp);
    blend(w.wrist, 34.F * stream + (i ? 24.F : 58.F) * down, limp);
    for (std::size_t j = 0; j < k_finger_count; ++j) {
      blend(w.fingers[j], 26.F * stream - (3.F + j) * down + 9.F * bounce, limp);
    }
  }
  for (std::size_t i = 0; i < p.legs.size(); ++i) {
    auto& leg = p.legs[i];
    bool const hind = i >= 2;
    blend(leg.spread, 76.F * landed + 8.F * bounce, limp);
    blend(leg.hip, (hind ? 34.F : -40.F) * landed - 12.F * (1.F - landed), limp);
    blend(leg.knee, (hind ? -52.F : 24.F) * landed, limp);
    blend(leg.ankle, (hind ? 40.F : -20.F) * landed, limp);
    blend(leg.toes, 24.F * landed, limp);
  }
  for (std::size_t i = 0; i < k_tail_count; ++i) {
    float const at = static_cast<float>(i);
    float const late = rise(t, .48F + .028F * at, .66F + .028F * at);
    blend(p.sway[i], (i < 4 ? -9.F : 13.F) * late, limp);
    blend(p.curl[i],
          7.F * swell(t, .06F, .28F, .44F, .60F) * (1.F - late) + 1.6F * bounce,
          limp);
  }
}
} // namespace

auto sample(const Flight& f) -> Posture {
  Posture p;
  float const speed = rise(f.speed, .1F, 4.5F);
  // It works harder the moment it has to climb back from a strike.
  float const effort = 1.F + .22F * swell(f.attack, .56F, .70F, .82F, 1.F);
  watch(p, f.time, f.alert ? 0.F : 1.F - .8F * speed);
  fly(p, f, speed, effort);
  if (f.wounded) {
    p.wings[0].elbow += 9.F;
    p.wings[0].stroke -= 6.F;
    p.roll += 4.F;
    p.nod += 7.F;
    p.jaw += 7.F;
  }
  if (f.death > 0.F) {
    fall(p, f.death);
  } else {
    strike(p, f.attack);
    flinch(p, f);
  }
  return p;
}
} // namespace Render::GL::IronDragon
