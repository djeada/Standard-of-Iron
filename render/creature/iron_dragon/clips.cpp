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

void watch(Posture& p, float t, float attention) {
  // Follow one side of the road, hold the gaze, then check the other bank.
  constexpr std::array<Key, 9> gaze{{{0, 0},
                                     {.09F, -24},
                                     {.26F, -24},
                                     {.34F, -9},
                                     {.38F, -12},
                                     {.46F, 0},
                                     {.68F, 29},
                                     {.80F, 29},
                                     {1, 0}}};
  float const phase = t / 7.8F;
  float const scan = phase - std::floor(phase);
  float const sniff = swell(scan, .13F, .17F, .21F, .255F);
  p.swivel = attention * keyed(scan, gaze);
  p.nod = attention * (6 * wave(scan * 3) - 14 * sniff);
  p.neck = attention * (-6 - 8 * sniff);
  p.jaw = attention * (1.8F + 1.6F * wave(scan * 4) + 7 * sniff);
  p.tilt = attention * (6 * blip(scan, .33F, .08F) - 8 * blip(scan, .73F, .08F));
}

void fly(Posture& p, const Flight& f, float speed, float beat) {
  // Short, forceful downstroke and long recovery. The outside fingers arrive
  // last. During a bank the inside wing folds before the outside one.
  constexpr std::array<Key, 6> stroke{
      {{0, 48}, {.09F, 42}, {.37F, -20}, {.49F, -17}, {.82F, 33}, {1, 48}}};
  float const glide = speed * swell(cycle(f.time / 5.4F), -.35F, .18F, 1.F, 2.F);
  float const effort = 1 - glide * .92F;
  float const wind = wave(beat - .20F);
  float const drive = keyed(beat - std::floor(beat), stroke);
  p.lift = .176F * wave(beat - .22F) * effort + .075F * wave(f.time * .39F);
  p.pitch = 5.5F * speed - 3.8F * wind * effort;
  p.roll = -15.F * f.turn + 3.F * speed * wave(f.time * .33F);
  p.neck += 5.5F * wind * effort + 8.F * speed;
  p.swivel += 17.F * f.turn;
  p.nod += 12.F - 6.F * speed - 3.F * wind * effort;
  p.breathe = wave(f.time * .67F);
  for (unsigned i = 0; i < 2; ++i) {
    float const side = i == 0 ? -1.F : 1.F;
    float const inside = std::max(0.F, side * f.turn);
    auto& w = p.wings[i];
    w.stroke = drive * effort + glide * 7.F + 8.F * inside;
    for (unsigned j = 0; j < w.fold.size(); ++j) {
      float const drag = wave(beat - .065F * j);
      float const bend = j == 0 ? 1.F : .22F;
      w.fold[j] = bend * ((-15.F + 24.F * drag) * effort - 6.F * glide - 15.F * inside);
    }
  }
  for (unsigned i = 0; i < k_legs.size(); ++i) {
    float const delay = .37F * i;
    p.tuck[i] = (i < 2 ? 24.F : 42.F) * speed + 5.F * wave(beat - delay) * effort;
    p.grip[i] = 7 + 22.F * speed + 6.F * wave(beat - delay - .16F);
  }
  for (unsigned i = 0; i < k_tail_count; ++i) {
    float const offset = i * .126F;
    p.sway[i] = (11.F - 5.F * speed) * wave(f.time * .35F - offset) - 5.F * f.turn;
    p.curl[i] = 4.6F * wave(beat - .17F - offset) * effort +
                (i < 3 ? -5.F : 4.F) * (1.F - speed * .72F);
  }
}

void strike(Posture& p, float t) {
  float const coil = swell(t, .025F, .28F, .32F, k_release);
  float const lunge = swell(t, .31F, k_release, .50F, .65F);
  float const recover = swell(t, .50F, .64F, .68F, 1.F);
  float const aim = swell(t, 0, .24F, .66F, 1);
  p.heat = swell(t, .03F, .335F, .51F, .84F);
  p.flare = swell(t, k_release - .035F, k_release, .54F, .69F);
  p.lock = swell(t, .33F, k_release, .52F, .70F);
  // Swoop through the mark. Tuck on the descent, then open the wings
  // for a lifting stroke as the pass turns away from the fire.
  float const dive = swell(t, .08F, .23F, .30F, k_release);
  float const climb = swell(t, .52F, .67F, .76F, .96F);
  p.lift = (1.F - aim) * p.lift + Dragon::flight_height(t) - Dragon::k_flight_height;
  p.advance = -.175F * coil + .12F * lunge - .13F * recover;
  p.pitch = p.pitch * (1 - aim) + 14.F * dive + 4.F * lunge - 13.F * climb;
  p.roll *= 1 - aim;
  p.neck = p.neck * (1 - aim) - 16.F * coil + 9.F * lunge - 10.F * recover;
  p.swivel *= 1 - aim;
  p.tilt *= 1 - aim;
  p.nod = p.nod * (1 - aim) + 10.F * aim - 19.F * coil + 8.F * lunge - 11.F * recover;
  p.jaw += 13.F * p.heat + 20.F * swell(t, .3F, .43F, .57F, .73F);
  for (auto& wing : p.wings) {
    wing.stroke =
        wing.stroke * (1 - .82F * aim) + 47.F * coil + 3.F * lunge + 33.F * recover;
    wing.fold[0] += 9.F * lunge - 21.F * dive + 12.F * climb;
  }
  for (unsigned i = 0; i < k_legs.size(); ++i) {
    p.tuck[i] -= (i < 2 ? 31.F : 9.F) * coil;
    p.grip[i] -= 25.F * p.heat;
  }
  for (unsigned i = 0; i < k_tail_count; ++i) {
    p.curl[i] += 7.F * (lunge - coil) * cycle(i * .08F);
  }
}

void flinch(Posture& p, const Flight& f) {
  float const impact = swell(f.flinch, 0, .14F, .21F, 1);
  float const hit = impact * (1 - p.lock);
  float const side = f.recoil_side < 0 ? -1.F : 1.F;
  p.lift -= .095F * hit;
  p.roll += 10.F * hit * side;
  p.swivel += 18.F * hit * side;
  p.pitch -= 6.F * hit;
  p.nod -= 23.F * hit;
  p.jaw += 17.F * hit;
  p.wings[side > 0 ? 0 : 1].stroke += 18.F * hit;
}

void fall(Posture& p, float t) {
  // Loss of lift, impact, then the light extremities catch up and go slack.
  float const stall = swell(t, 0, .17F, .24F, .48F);
  float const fall_time = std::min(t / .60F, 1.F);
  float const impact = blip(t, .6F, .055F);
  float const settle = rise(t, .38F, .70F);
  float const bounce = blip(t, .69F, .09F);
  float const still = rise(t, .0F, .30F);
  auto blend = [](float& value, float target, float amount) {
    value += (target - value) * amount;
  };
  constexpr float drop = Dragon::k_flight_height - .39F;
  blend(p.lift, -drop * fall_time * fall_time + .11F * stall + .107F * bounce, still);
  blend(p.roll, 26.F * stall + 6.F * settle, still);
  blend(p.pitch, -14.F * stall + 12.F * blip(t, .445F, .145F), still);
  blend(p.swivel, 34.F * settle, still);
  blend(p.neck, -17.F * stall + 29.F * settle + 6.F * impact, still);
  blend(p.nod, 23.F * stall + 9.F * settle - 10.F * bounce, still);
  blend(p.tilt, 17.F * settle, still);
  blend(p.jaw, 34.F * stall + 8.F * settle, still);
  p.breathe *= 1 - still;
  for (unsigned i = 0; i < 2; ++i) {
    auto& w = p.wings[i];
    blend(w.stroke,
          (i ? 44.F : 60.F) * stall + (i ? 6.F : 15.F) * settle + 8.F * bounce,
          still);
    float const fold = rise(t, .14F + i * .08F, .64F);
    for (unsigned j = 0; j < w.fold.size(); ++j) {
      blend(w.fold[j], (j == 0 ? -19.F : 3.F) * fold, still);
    }
  }
  for (unsigned i = 0; i < k_legs.size(); ++i) {
    blend(p.tuck[i], (i < 2 ? -75.F : 78.F) * settle, still);
    blend(p.grip[i], -16.F * settle, still);
  }
  for (unsigned i = 0; i < k_tail_count; ++i) {
    float const lag = .037F * i;
    blend(p.sway[i], (i < 3 ? -12.F : 15.F) * rise(t, .28F + lag, .71F + lag), still);
    blend(p.curl[i], 11.F * blip(t, .38F + lag, .18F) - 3.4F * settle, still);
  }
}
} // namespace

auto sample(const Flight& f) -> Posture {
  Posture p;
  float const speed = rise(f.speed, .1F, 4.5F);
  watch(p, f.time, f.alert ? 0.F : 1.F - speed);
  fly(p, f, speed, f.time * .84F);
  if (f.wounded) {
    p.wings[0].stroke -= 7.F;
    p.nod += 6.F;
    p.jaw += 4.F;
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
