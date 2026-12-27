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

// Diagonal sequence. Each hind foot lands just before the opposite hand.
constexpr Gait k_walk{.stride = 0.34F,
                      .stance = 0.64F,
                      .lift = 0.065F,
                      .reach = 0.080F,
                      .flex = 0.90F,
                      .footfall = {0.66F, 0.16F, 0.0F, 0.5F},
                      .bob = 0.012F,
                      .sway = 0.026F,
                      .crouch = 0.015F,
                      .nod = 0.03F};
// Hands land together, then the feet swing past them.
constexpr Gait k_bound{.stride = 0.44F,
                       .stance = 0.30F,
                       .lift = 0.110F,
                       .reach = 0.175F,
                       .flex = 1.20F,
                       .footfall = {0.0F, 0.94F, 0.46F, 0.52F},
                       .bob = -0.034F,
                       .rock = 0.062F,
                       .arch = 0.052F,
                       .crouch = 0.030F,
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

auto seated(float t, float lean = 0.98F) -> Posture {
  float const breath = wave(t * 4.0F);
  Posture p;
  upright(p, {0.0F, 0.115F, -0.120F}, lean);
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

// Listen, scratch behind one ear, then inspect the offending hand.
auto idle(float t) -> Posture {
  float const glance = (0.62F * swell(t, 0.02F, 0.07F, 0.20F, 0.25F)) -
                       (0.55F * swell(t, 0.20F, 0.25F, 0.37F, 0.43F));
  float const scratch = swell(t, 0.41F, 0.51F, 0.65F, 0.74F);
  float const raised = swell(t, 0.41F, 0.51F, 0.74F, 0.84F);
  float const inspect = swell(t, 0.65F, 0.74F, 0.84F, 0.94F);
  float const strokes = wave(t * 22.0F) * scratch;
  Posture p = seated(t);
  p.chest.setX((0.018F * glance) - (0.026F * scratch));
  p.neck_yaw = (0.45F * glance) + (0.12F * inspect);
  p.head_yaw = (0.75F * glance) + (0.25F * inspect);
  p.head_roll = (0.28F * blip(t, 0.33F, 0.07F)) - (0.25F * scratch);
  p.neck_pitch -= (0.10F * scratch) + (0.34F * inspect);
  p.head_pitch = (0.025F * strokes) - (0.25F * inspect);
  p.ear_swivel = 0.36F * blip(t, 0.20F, 0.04F);
  p.ears_turned = 0.38F * scratch;

  // Keep the fingertips on the moving cheek, with the wrist below the ear.
  if (raised > 0.0F) {
    auto const ear = pose_animal(k_monkey_anatomy, p).ear_base_r;
    place_hand(p,
               k_right_hand,
               ear + QVector3D(0.020F, -0.024F + (0.018F * strokes), 0.024F),
               -1.15F,
               raised);
  }
  place_hand(p, k_right_hand, {0.080F, 0.394F, 0.270F}, -0.80F, inspect);
  p.feet[k_right_hand].shift += QVector3D(0.060F, 0.0F, 0.090F) * blip(t, 0.46F, 0.05F);
  return p;
}

// Pick, lift and nibble. Let the gaze lead each reach.
auto forage(float t) -> Posture {
  bool const left = t >= 0.5F;
  float const side = left ? -1.0F : 1.0F;
  auto const hand = left ? k_left_hand : k_right_hand;
  float const u = left ? t - 0.5F : t;
  float const pick = swell(u, 0.0F, 0.09F, 0.19F, 0.29F);
  float const eat = swell(u, 0.19F, 0.29F, 0.36F, 0.46F);
  float const watch = swell(u, 0.0F, 0.06F, 0.21F, 0.34F);
  float const chew = swell(u, 0.27F, 0.30F, 0.43F, 0.50F);
  float const nibble = wave(u * (left ? 16.0F : 20.0F)) * chew;

  Posture p = seated(t, 0.98F - (0.32F * pick));
  p.chest.setX(side * 0.032F * pick);
  p.neck_yaw = side * 0.15F * watch;
  p.neck_pitch -= (0.60F * watch) + (0.10F * eat);
  p.head_pitch = (-0.18F * watch) + (0.04F * nibble);
  p.head_roll = -side * 0.16F * pick;
  p.jaw = (0.16F * chew) + (0.12F * nibble);

  float const rummage = wave(u * 18.0F) * pick;
  place_hand(
      p, hand, {side * 0.066F + (0.017F * rummage), 0.014F, 0.218F}, 0.30F, pick);
  if (eat > 0.0F) {
    auto const mouth = pose_animal(k_monkey_anatomy, p).jaw_tip;
    place_hand(p, hand, mouth + QVector3D(side * 0.014F, 0.008F, 0.014F), -0.85F, eat);
  }
  // Arc forward to clear the knees and chest as the wrist turns over.
  p.feet[hand].shift += QVector3D(0.0F, 0.0F, 0.090F) * blip(u, 0.24F, 0.05F);
  return p;
}

auto stride(const Gait& gait, float t) -> Posture {
  Posture p;
  add_stride(p, gait, t);
  // Hind feet pass between the hands. Widen the gap on the swing only,
  // so each planted foot stays on a straight track.
  for (std::size_t hand : {k_left_hand, k_right_hand}) {
    float const side = hand == k_left_hand ? -1.0F : 1.0F;
    auto& palm = p.feet[hand].shift;
    auto& foot = p.feet[hand == k_left_hand ? k_left_foot : k_right_foot].shift;
    palm.setX(side * (0.060F + (0.22F * palm.y())));
    foot.setX(-side * (0.032F + (0.10F * foot.y())));
  }
  return p;
}

auto walk(float t) -> Posture {
  Posture p = stride(k_walk, t);
  p.roll = 0.075F * cycle(t);
  p.head_roll = -0.75F * p.roll;
  p.head_pitch = 0.06F - (0.70F * p.neck_pitch);
  return p;
}

auto run(float t) -> Posture {
  Posture p = stride(k_bound, t);
  p.neck_pitch -= 0.20F;
  p.head_pitch = 0.06F - (0.85F * p.neck_pitch);
  p.jaw = 0.10F + (0.08F * wave(t - 0.12F));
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
  float const perk = blip(t, 0.26F, 0.085F) + blip(t, 0.70F, 0.12F);
  p.neck_yaw = 0.60F * keyed(t, k_scan);
  p.head_yaw = 0.70F * keyed(t, k_scan);
  p.neck_pitch = 0.12F + (0.18F * perk);
  p.head_roll = -0.30F * perk * keyed(t, k_scan);
  p.ear_swivel = 0.40F * perk * keyed(t, k_scan);
  for (std::size_t foot : {k_left_foot, k_right_foot}) {
    float const out = foot == k_left_foot ? -1.0F : 1.0F;
    p.feet[foot].shift = {0.022F * out, 0.0F, 0.100F};
  }
  place_hand(p, k_left_hand, {-0.104F, 0.310F, 0.090F}, k_hanging);
  place_hand(p, k_right_hand, {0.098F, 0.348F + (0.048F * perk), 0.158F}, 0.70F);
  return p;
}

auto startle(float t) -> Posture {
  float const fright = swell(t, 0.0F, 0.14F, 0.34F, 1.0F);
  float const hop = swell(t, 0.08F, 0.27F, 0.29F, 0.50F);
  float const crouch = blip(t, 0.07F, 0.07F) + blip(t, 0.55F, 0.10F);
  Posture p;
  upright(p,
          k_monkey_anatomy.hips + QVector3D(0.075F * fright,
                                            (0.120F * hop) - (0.045F * crouch),
                                            -0.050F * fright),
          0.70F * fright);
  p.neck_pitch = (0.10F * fright) - (0.18F * crouch);
  p.neck_yaw = -0.40F * fright;
  p.jaw = 0.55F * fright;
  p.ears_turned = fright;
  p.head_roll = -0.20F * hop;
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    p.feet[i].shift = {0.075F * fright * rise(hop, 0.0F, 0.6F),
                       0.130F * hop,
                       -0.040F * fright * rise(hop, 0.0F, 0.6F)};
    p.feet[i].flex = 0.60F * hop;
  }
  // Hands thrown up in front of the face.
  place_hand(p, k_left_hand, {-0.150F, 0.560F, 0.250F}, -0.60F, fright);
  place_hand(
      p, k_right_hand, {0.190F, 0.560F + (0.080F * hop), 0.240F}, -0.60F, fright);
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
  p.head_roll = (0.16F * wave(t)) - (0.20F * stir);
  p.ears_turned = 0.35F * (1.0F - stir);
  place_hand(p, k_left_hand, {-0.020F, 0.170F, 0.170F}, 0.40F);
  place_hand(p, k_right_hand, {0.020F, 0.185F, 0.180F}, 0.40F);
  return p;
}

// Drum with alternating palms. Shift onto the supporting arm, then absorb
// each impact through the shoulders.
auto display(float t) -> Posture {
  float const left = swell(t, 0.04F, 0.15F, 0.18F, 0.25F);
  float const right = swell(t, 0.38F, 0.54F, 0.60F, 0.68F);
  float const impact = blip(t, 0.28F, 0.075F) + blip(t, 0.71F, 0.090F);
  float const lift = (0.65F * left) + right;
  Posture p;
  p.hips = {0.0F, -0.03F + (0.028F * lift), -0.020F};
  p.chest = {
      0.046F * (left - right), -0.034F + (0.046F * lift) - (0.060F * impact), 0.0F};
  p.neck_pitch = (0.18F * lift) - (0.12F * impact);
  p.head_yaw = 0.18F * (right - left);
  p.jaw = 0.24F + (0.48F * lift);
  p.ears_turned = 0.75F + (0.25F * impact);
  place_hand(p, k_left_hand, {-0.135F, 0.220F, 0.315F}, -0.60F, left);
  place_hand(p, k_right_hand, {0.145F, 0.320F, 0.340F}, -0.80F, right);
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
