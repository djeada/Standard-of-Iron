#include <array>

#include "animation/bpat/bpat_format.h"
#include "render/creature/wildlife/monkey.h"
#include "render/creature/wildlife/monkey_build.h"
#include "render/creature/wildlife/wildlife_breed.h"
#include "render/creature/wildlife/wildlife_curves.h"

namespace Render::Wildlife {

namespace {

using namespace Curve;

constexpr std::size_t k_left_hand = 0U;
constexpr std::size_t k_right_hand = 1U;
constexpr std::size_t k_left_foot = 2U;
constexpr std::size_t k_right_foot = 3U;
// Turns a hand that lies flat on the ground so that its fingers hang.
constexpr float k_hanging = 1.05F;

constexpr Gait k_walk{.stride = 0.34F,
                      .stance = 0.60F,
                      .lift = 0.055F,
                      .reach = 0.060F,
                      .flex = 0.90F,
                      .footfall = {0.75F, 0.25F, 0.0F, 0.5F},
                      .bob = 0.012F,
                      .sway = 0.024F,
                      .nod = 0.03F};
// Hands land together, then the feet swing past them.
constexpr Gait k_bound{.stride = 0.44F,
                       .stance = 0.30F,
                       .lift = 0.110F,
                       .reach = 0.150F,
                       .flex = 1.20F,
                       .footfall = {0.0F, 0.94F, 0.46F, 0.52F},
                       .bob = -0.034F,
                       .rock = 0.062F,
                       .arch = 0.052F,
                       .crouch = 0.020F,
                       .nod = 0.10F,
                       .ears = 0.30F};

// Puts a hand somewhere in the animal's own space instead of offsetting it.
void place_hand(
    Posture& p, std::size_t hand, const QVector3D& at, float flex, float by = 1.0F) {
  Foot const to{at - k_monkey_anatomy.legs[hand].toe, 0.0F, flex};
  Foot& foot = p.feet[hand];
  foot.shift += (to.shift - foot.shift) * by;
  foot.flex += (to.flex - foot.flex) * by;
}

// Raises the trunk about the hips to `lean` radians above the bind pose.
void upright(Posture& p, const QVector3D& hips, float lean) {
  const Anatomy& a = k_monkey_anatomy;
  QVector3D const spine = a.chest - a.hips;
  float const angle = std::atan2(spine.y(), spine.z()) + lean;
  p.hips = hips - a.hips;
  p.chest = hips +
            (QVector3D(0.0F, std::sin(angle), std::cos(angle)) * spine.length()) -
            a.chest;
}

auto seated(float t) -> Posture {
  float const breath = wave(t * 4.0F);
  Posture p;
  upright(p, {0.0F, 0.115F, -0.120F}, 0.98F);
  p.chest += QVector3D(0.0F, 0.004F * breath, 0.004F * breath);
  p.spine_arch = 0.030F;
  p.neck_pitch = -0.18F;
  for (std::size_t foot : {k_left_foot, k_right_foot}) {
    float const out = foot == k_left_foot ? -1.0F : 1.0F;
    p.feet[foot].shift = {0.036F * out, 0.0F, 0.205F};
  }
  place_hand(p, k_left_hand, {-0.108F, 0.200F, 0.120F}, 0.75F);
  place_hand(p, k_right_hand, {0.108F, 0.200F, 0.120F}, 0.75F);
  return p;
}

// Sits, watches one way and the other, and scratches its ribs.
auto idle(float t) -> Posture {
  constexpr std::array<Key, 9> k_gaze{{{0.00F, 0.0F},
                                       {0.05F, 0.62F},
                                       {0.20F, 0.62F},
                                       {0.25F, -0.50F},
                                       {0.42F, -0.50F},
                                       {0.48F, 0.10F},
                                       {0.88F, 0.10F},
                                       {0.94F, 0.0F},
                                       {1.00F, 0.0F}}};
  float const scratch = swell(t, 0.50F, 0.57F, 0.78F, 0.86F);
  Posture p = seated(t);
  p.neck_yaw = 0.45F * keyed(t, k_gaze);
  p.head_yaw = 0.75F * keyed(t, k_gaze);
  p.head_roll = (0.28F * blip(t, 0.33F, 0.07F)) - (0.20F * scratch);
  p.neck_pitch -= 0.22F * scratch;
  p.chest.setX(-0.022F * scratch);
  place_hand(p,
             k_right_hand,
             {0.128F, 0.300F + (0.032F * wave(t * 34.0F)), 0.030F},
             0.30F,
             scratch);
  return p;
}

// Picks at the ground with each hand in turn and brings what it finds to its mouth.
auto forage(float t) -> Posture {
  Posture p = seated(t);
  float down = 0.0F;
  float chew = 0.0F;
  for (std::size_t hand : {k_right_hand, k_left_hand}) {
    float const side = hand == k_left_hand ? -1.0F : 1.0F;
    float const u = hand == k_left_hand ? t - 0.5F : t;
    float const pick = swell(u, 0.00F, 0.09F, 0.19F, 0.29F);
    float const eat = swell(u, 0.19F, 0.29F, 0.36F, 0.46F);
    float const rummage = wave(u * 24.0F) * pick;
    place_hand(
        p, hand, {side * 0.055F + 0.018F * rummage, 0.016F, 0.165F}, 0.25F, pick);
    place_hand(p, hand, {side * 0.020F, 0.462F, 0.205F}, -0.75F, eat);
    down += pick;
    chew += swell(u, 0.33F, 0.37F, 0.44F, 0.50F);
  }
  upright(p, {0.0F, 0.115F, -0.120F}, 0.98F - (0.32F * down));
  p.neck_pitch -= 0.55F * down;
  p.head_pitch = -0.10F * down;
  p.jaw = chew * (0.14F + (0.14F * wave(t * 22.0F)));
  return p;
}

auto walk(float t) -> Posture {
  Posture p;
  add_stride(p, k_walk, t);
  p.head_pitch = 0.06F;
  return p;
}

auto run(float t) -> Posture {
  Posture p;
  add_stride(p, k_bound, t);
  p.neck_pitch -= 0.20F;
  p.head_pitch += 0.26F;
  return p;
}

// Up on its hind legs to see over the grass.
auto lookout(float t) -> Posture {
  constexpr std::array<Key, 6> k_scan{{{0.00F, 0.55F},
                                       {0.36F, 0.55F},
                                       {0.46F, -0.55F},
                                       {0.84F, -0.55F},
                                       {0.94F, 0.55F},
                                       {1.00F, 0.55F}}};
  Posture p;
  upright(p, {0.010F * wave(t), 0.336F, -0.060F}, 1.16F);
  p.chest += QVector3D(0.010F * wave(t), 0.004F * wave(t * 4.0F), 0.0F);
  p.neck_yaw = 0.60F * keyed(t, k_scan);
  p.head_yaw = 0.70F * keyed(t, k_scan);
  p.neck_pitch = 0.12F;
  for (std::size_t foot : {k_left_foot, k_right_foot}) {
    float const out = foot == k_left_foot ? -1.0F : 1.0F;
    p.feet[foot].shift = {0.022F * out, 0.0F, 0.100F};
  }
  place_hand(p, k_left_hand, {-0.104F, 0.300F, 0.090F}, k_hanging);
  place_hand(p, k_right_hand, {0.104F, 0.300F, 0.090F}, k_hanging);
  return p;
}

auto startle(float t) -> Posture {
  float const fright = swell(t, 0.0F, 0.14F, 0.34F, 1.0F);
  float const hop = swell(t, 0.03F, 0.22F, 0.26F, 0.58F);
  Posture p;
  upright(p,
          k_monkey_anatomy.hips +
              QVector3D(0.075F * fright, 0.120F * hop, -0.050F * fright),
          0.70F * fright);
  p.neck_pitch = 0.10F * fright;
  p.neck_yaw = -0.40F * fright;
  p.jaw = 0.55F * fright;
  p.ears_turned = fright;
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    p.feet[i].shift = {0.075F * fright * rise(hop, 0.0F, 0.6F),
                       0.130F * hop,
                       -0.040F * fright * rise(hop, 0.0F, 0.6F)};
    p.feet[i].flex = 0.60F * hop;
  }
  // Hands thrown up in front of the face.
  place_hand(p, k_left_hand, {-0.150F, 0.560F, 0.250F}, -0.60F, fright);
  place_hand(p, k_right_hand, {0.190F, 0.580F, 0.240F}, -0.60F, fright);
  return p;
}

auto die(float t) -> Posture {
  float const clutch = swell(t, 0.0F, 0.12F, 0.26F, 0.50F);
  float const tip = rise(t, 0.16F, 0.66F) * rise(t, 0.10F, 0.66F);
  float const settle = blip(t, 0.72F, 0.08F);
  Posture p;
  roll_over(
      p,
      k_monkey_anatomy,
      1.44F * tip,
      {-0.140F * tip, (-0.284F * tip) - (0.080F * clutch) + (0.014F * settle), 0.0F});
  p.spine_arch = 0.030F * tip;
  p.neck_pitch = (-0.30F * clutch) - (0.45F * tip);
  p.neck_yaw = -0.30F * tip;
  p.jaw = 0.30F * rise(t, 0.0F, 0.3F);
  constexpr std::array<QVector3D, k_leg_count> k_sprawl{{{-0.16F, 0.0F, 0.06F},
                                                         {-0.10F, 0.0F, 0.14F},
                                                         {-0.14F, 0.0F, -0.03F},
                                                         {-0.10F, 0.0F, 0.05F}}};
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    p.feet[i].shift += k_sprawl[i] * tip;
    p.feet[i].flex = 0.55F * tip;
  }
  return p;
}

auto dead(float) -> Posture {
  return die(1.0F);
}

// Hunched with its chin on its chest, arms round its knees.
auto doze(float t) -> Posture {
  float const stir = swell(t, 0.44F, 0.50F, 0.60F, 0.68F);
  Posture p = seated(t);
  p.spine_arch = 0.045F;
  p.neck_pitch = -0.72F + (0.60F * stir) + (0.03F * wave(t * 4.0F));
  p.head_pitch = -0.28F + (0.28F * stir);
  p.head_yaw = 0.50F * stir;
  place_hand(p, k_left_hand, {-0.020F, 0.170F, 0.170F}, 0.40F);
  place_hand(p, k_right_hand, {0.020F, 0.185F, 0.180F}, 0.40F);
  return p;
}

// Bounces on all fours, bares its teeth and slaps the ground.
auto display(float t) -> Posture {
  float const bounce = std::fabs(wave(t * 3.0F));
  float const slap = swell(t, 0.62F, 0.72F, 0.74F, 0.80F);
  Posture p;
  p.hips = {0.0F, -0.030F + (0.050F * bounce), -0.020F};
  p.chest = {0.0F, -0.070F + (0.085F * bounce), 0.0F};
  p.neck_pitch = -0.10F + (0.20F * bounce);
  p.head_yaw = 0.16F * wave(t * 3.0F);
  p.jaw = 0.38F + (0.30F * bounce);
  p.ears_turned = 1.0F;
  place_hand(p, k_right_hand, {0.120F, 0.330F, 0.300F}, -0.80F, slap);
  return p;
}

using Animation::StateId;

constexpr std::array k_clips{
    Clip{StateId::Idle, {"idle", 192U, 24.0F, true}, &idle},
    Clip{StateId::Hold, {"forage", 144U, 24.0F, true}, &forage},
    Clip{StateId::Walk, {"walk", 26U, 30.0F, true}, &walk, &k_walk},
    Clip{StateId::Run, {"run", 24U, 42.0F, true}, &run, &k_bound},
    Clip{StateId::Die, {"die", 32U, 28.0F, false}, &die},
    Clip{StateId::Dead, {"dead", 1U, 1.0F, true}, &dead},
    Clip{StateId::WildlifeStartle, {"startle", 24U, 32.0F, false}, &startle},
    Clip{StateId::WildlifeTense, {"lookout", 96U, 24.0F, true}, &lookout},
    Clip{StateId::WildlifeRest, {"doze", 96U, 12.0F, true}, &doze},
    Clip{StateId::WildlifeCall, {"display", 54U, 28.0F, true}, &display},
};
static_assert(clips_follow(k_clips, Animation::k_monkey_clip_states));

} // namespace

constinit const Breed k_monkey_breed{
    .name = "monkey",
    .bpat_species = Render::Creature::Bpat::k_species_monkey,
    .kind = Render::Creature::Pipeline::CreatureKind::Monkey,
    .asset = Render::Creature::Pipeline::k_monkey_asset,
    .role_count = static_cast<std::uint8_t>(MonkeyRole::Count),
    .anatomy = &k_monkey_anatomy,
    .clips = k_clips,
    .skin = &grow_monkey,
};

} // namespace Render::Wildlife
