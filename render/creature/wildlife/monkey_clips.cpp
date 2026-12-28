#include <QQuaternion>

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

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
constexpr std::array k_hands{k_left_hand, k_right_hand};
constexpr std::array k_hind_feet{k_left_foot, k_right_foot};

constexpr auto side_of(std::size_t limb) -> float {
  return limb % 2U == 0U ? -1.0F : 1.0F;
}

// Diagonal sequence. Each hind foot lands just before the opposite hand.
constexpr Gait k_walk{.stride = 0.36F,
                      .stance = 0.62F,
                      .lift = 0.055F,
                      .reach = 0.085F,
                      .flex = 0.80F,
                      .footfall = {0.66F, 0.16F, 0.0F, 0.5F},
                      .bob = 0.008F,
                      .sway = 0.022F,
                      .crouch = 0.016F,
                      .nod = 0.03F};
// The right hand lands once the chest has dropped within arm's reach,
// just ahead of the left hand. The feet then swing past them.
constexpr Gait k_bound{.stride = 0.46F,
                       .stance = 0.30F,
                       .lift = 0.105F,
                       .reach = 0.180F,
                       .flex = 1.10F,
                       .footfall = {0.0F, 0.94F, 0.46F, 0.53F},
                       .bob = -0.030F,
                       .rock = 0.066F,
                       .arch = 0.056F,
                       .crouch = 0.028F,
                       .nod = 0.10F,
                       .ears = 0.30F};

// How a right hand is held, in the animal's own space: where the roots of its fingers
// are, where they point, where the palm faces, and how far the elbow stands out. A left
// hand does the same mirrored.
struct Grip {
  QVector3D at{};
  QVector3D fingers{};
  QVector3D palm{};
  float elbow_out{0.0F};
};

auto hand_frame(const QVector3D& fingers, const QVector3D& palm) -> QQuaternion {
  QVector3D const ahead = fingers.normalized();
  QVector3D const above =
      (ahead * QVector3D::dotProduct(palm, ahead) - palm).normalized();
  return QQuaternion::fromAxes(QVector3D::crossProduct(above, ahead), above, ahead);
}

void hold(Posture& p, std::size_t hand, Grip grip, float by = 1.0F) {
  if (hand == k_left_hand) {
    grip.at = mirrored(grip.at);
    grip.fingers = mirrored(grip.fingers);
    grip.palm = mirrored(grip.palm);
  }
  const LegJoints& rest = k_monkey_anatomy.legs[hand];
  QVector3D const flat = rest.toe - rest.foot;
  QQuaternion const held = hand_frame(grip.fingers, grip.palm) *
                           hand_frame(flat, {0.0F, -flat.z(), flat.y()}).conjugated();
  Foot& foot = p.feet[hand];
  foot.shift += (grip.at - rest.toe - foot.shift) * by;
  foot.flex *= 1.0F - by;
  foot.swing += (grip.elbow_out - foot.swing) * by;
  foot.turn = QQuaternion::slerp(foot.turn, held, by);
}

// Hangs loosely from the wrist.
constexpr auto hanging(const QVector3D& at, float elbow_out) -> Grip {
  return {at, {-0.10F, -0.92F, 0.36F}, {-0.22F, -0.36F, -0.90F}, elbow_out};
}
// Before the face, as if to look at the palm or to put something into the mouth.
constexpr auto raised(const QVector3D& at, float back, float elbow_out) -> Grip {
  return {at, {-0.22F, 0.90F, -back}, {-0.10F, -back, -0.90F}, elbow_out};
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

void plant_hind_feet(Posture& p, float out, float ahead, float knees_out) {
  for (std::size_t const foot : k_hind_feet) {
    p.feet[foot].shift = {out * side_of(foot), 0.0F, ahead};
    p.feet[foot].swing = knees_out;
  }
}

// On its haunches, knees up and apart, forearms resting on them.
auto seated(float t, float lean = 0.96F) -> Posture {
  float const breath = wave(t * 4.0F);
  Posture p;
  upright(p, {0.0F, 0.112F, -0.110F}, lean);
  p.chest += QVector3D(0.0F, 0.0035F * breath, 0.004F * breath);
  p.spine_arch = 0.034F;
  p.neck_pitch = -0.30F;
  p.head_pitch = 0.10F;
  plant_hind_feet(p, 0.030F, 0.205F, 0.34F);
  hold(p, k_left_hand, hanging({0.112F, 0.200F, 0.158F}, 0.50F));
  hold(p, k_right_hand, hanging({0.104F, 0.212F, 0.172F}, 0.42F));
  return p;
}

// Monkeys look about in jerks: the eyes are there at once, and the shoulders follow.
void look_about(Posture& p, float t, std::span<const Key> gaze) {
  float const now = keyed(t, gaze);
  float const late = keyed(std::max(t - 0.014F, 0.0F), gaze);
  p.head_yaw += 0.72F * now;
  p.neck_yaw += 0.42F * late;
  p.chest += QVector3D(0.012F * late, 0.0F, 0.0F);
  p.head_roll += 0.10F * (now - late);
}

// Look round, scratch the ribs, then study what the fingers have found and eat it.
auto idle(float t) -> Posture {
  constexpr std::array<Key, 10> k_gaze{{{0.000F, 0.00F},
                                        {0.040F, 0.00F},
                                        {0.056F, 0.95F},
                                        {0.165F, 0.88F},
                                        {0.185F, -0.80F},
                                        {0.250F, -0.72F},
                                        {0.262F, -1.10F},
                                        {0.345F, -1.02F},
                                        {0.362F, 0.00F},
                                        {1.000F, 0.00F}}};
  float const scratch = swell(t, 0.38F, 0.42F, 0.60F, 0.635F);
  float const study = swell(t, 0.62F, 0.67F, 0.80F, 0.84F);
  float const taste = swell(t, 0.80F, 0.835F, 0.87F, 0.92F);
  float const strokes = wave(t * 46.0F) * scratch;
  float const chew = swell(t, 0.85F, 0.87F, 0.95F, 0.98F);

  Posture p = seated(t);
  look_about(p, t, k_gaze);
  p.ear_swivel = 0.36F * blip(t, 0.215F, 0.02F);
  p.chest += QVector3D(-0.024F * scratch, 0.0F, 0.0F);
  p.head_roll += 0.16F * scratch;
  p.head_yaw += (0.34F * scratch) + (0.16F * study);
  p.head_pitch -= (0.30F * scratch) + (0.36F * study) + (0.10F * taste);
  p.jaw = (0.10F + (0.10F * wave(t * 40.0F))) * chew;

  hold(p,
       k_right_hand,
       {{0.100F + (0.004F * strokes), 0.292F + (0.022F * strokes), 0.075F},
        {-0.72F, 0.10F, -0.60F},
        {-0.62F, -0.30F, 0.66F},
        1.15F},
       scratch);
  hold(p, k_right_hand, raised({0.030F, 0.392F, 0.268F}, 0.25F, 0.34F), study);
  // A finger of the other hand picks at it.
  hold(p,
       k_left_hand,
       {{0.026F, 0.372F + (0.008F * wave(t * 26.0F)), 0.262F},
        {-0.80F, 0.34F, 0.10F},
        {-0.20F, -0.10F, -0.95F},
        0.62F},
       study * rise(t, 0.68F, 0.72F));
  if (taste > 0.0F) {
    QVector3D const mouth = pose_animal(k_monkey_anatomy, p).jaw_tip;
    hold(p,
         k_right_hand,
         raised(mouth + QVector3D(0.016F, -0.030F, 0.024F), 0.62F, 0.34F),
         taste);
  }
  return p;
}

// Rake through the grass, pick, lift and nibble. The gaze leads each reach.
auto forage(float t) -> Posture {
  auto const hand = t >= 0.5F ? k_left_hand : k_right_hand;
  float const side = side_of(hand);
  float const u = t >= 0.5F ? t - 0.5F : t;
  float const watch = swell(u, 0.0F, 0.035F, 0.190F, 0.235F);
  float const pick = swell(u, 0.020F, 0.075F, 0.180F, 0.230F);
  float const eat = swell(u, 0.200F, 0.245F, 0.330F, 0.385F);
  float const chew = swell(u, 0.250F, 0.270F, 0.460F, 0.490F);
  float const nibble = wave(u * 18.0F) * chew;
  float const rake = wave(u * 16.0F) * swell(u, 0.075F, 0.090F, 0.160F, 0.180F);

  Posture p = seated(t, 0.96F - (0.34F * pick));
  p.chest += QVector3D(side * 0.030F * pick, 0.0F, 0.0F);
  p.neck_pitch -= 0.34F * watch;
  p.head_pitch -= (0.30F * watch) + (0.10F * eat) - (0.03F * nibble);
  p.head_yaw = side * (0.16F * watch);
  p.neck_yaw = -side * 0.30F * swell(u, 0.385F, 0.400F, 0.470F, 0.490F);
  p.jaw = (0.10F * chew) + (0.09F * nibble);

  hold(p,
       hand,
       {{0.064F + (0.010F * rake), 0.014F, 0.232F + (0.020F * rake)},
        {-0.16F, -0.60F, 0.78F},
        {0.0F, -0.78F, -0.60F},
        0.26F},
       pick);
  if (eat > 0.0F) {
    QVector3D const mouth = mirrored(pose_animal(k_monkey_anatomy, p).jaw_tip) *
                            QVector3D(-side, 1.0F, 1.0F);
    hold(p,
         hand,
         raised(mouth + QVector3D(0.014F, -0.030F + (0.004F * nibble), 0.024F),
                0.62F,
                0.36F),
         eat);
  }
  // On its way up the hand swings out in front of the knees.
  p.feet[hand].shift += QVector3D(0.0F, 0.0F, 0.050F) * blip(u, 0.216F, 0.036F);
  return p;
}

auto stride(const Gait& gait, float t) -> Posture {
  Posture p;
  add_stride(p, gait, t);
  // Hind feet pass outside the hands. Widen the gap on the swing only, so each planted
  // foot stays on a straight track.
  for (std::size_t const hand : k_hands) {
    float const side = side_of(hand);
    auto& palm = p.feet[hand];
    auto& foot = p.feet[hand + 2U];
    palm.shift.setX(-side * (0.024F + (0.08F * palm.shift.y())));
    foot.shift.setX(side * (0.010F + (0.24F * foot.shift.y())));
    palm.swing = 0.16F;
    foot.swing = 0.20F + (1.6F * foot.shift.y());
  }
  return p;
}

auto walk(float t) -> Posture {
  Posture p = stride(k_walk, t);
  p.roll = 0.060F * cycle(t);
  p.head_roll = -0.90F * p.roll;
  p.head_pitch = 0.10F - (0.85F * p.neck_pitch);
  p.head_yaw = -0.90F * p.neck_yaw;
  return p;
}

auto run(float t) -> Posture {
  Posture p = stride(k_bound, t);
  p.neck_pitch -= 0.16F;
  p.head_pitch = 0.10F - (0.90F * p.neck_pitch);
  p.jaw = 0.06F;
  return p;
}

// Up on its hind legs to see over the grass, hands hanging.
auto lookout(float t) -> Posture {
  constexpr std::array<Key, 10> k_scan{{{0.00F, 0.70F},
                                        {0.26F, 0.62F},
                                        {0.29F, 1.05F},
                                        {0.44F, 1.00F},
                                        {0.47F, -0.60F},
                                        {0.66F, -0.52F},
                                        {0.69F, -1.00F},
                                        {0.93F, -0.94F},
                                        {0.97F, 0.70F},
                                        {1.00F, 0.70F}}};
  float const shift = wave(t);
  float const perk = swell(t, 0.27F, 0.31F, 0.40F, 0.46F);
  Posture p;
  upright(p, {0.012F * shift, 0.318F + (0.010F * perk), -0.090F}, 1.08F);
  p.chest += QVector3D(-0.008F * shift, 0.004F * wave(t * 4.0F), 0.0F);
  p.spine_arch = 0.026F;
  p.neck_pitch = -0.26F + (0.14F * perk);
  p.head_pitch = 0.12F;
  look_about(p, t, k_scan);
  p.ear_swivel = 0.40F * perk;
  plant_hind_feet(p, 0.026F, 0.104F, 0.30F);
  hold(p, k_left_hand, hanging({0.128F, 0.252F, 0.060F}, 0.36F));
  hold(p, k_right_hand, hanging({0.118F, 0.268F + (0.030F * perk), 0.092F}, 0.46F));
  return p;
}

auto startle(float t) -> Posture {
  float const fright = swell(t, 0.0F, 0.14F, 0.34F, 1.0F);
  float const hop = swell(t, 0.08F, 0.27F, 0.29F, 0.50F);
  float const crouch = blip(t, 0.07F, 0.07F) + blip(t, 0.55F, 0.10F);
  Posture p;
  upright(p,
          k_monkey_anatomy.hips + QVector3D(0.060F * fright,
                                            (0.120F * hop) - (0.045F * crouch),
                                            -0.050F * fright),
          0.78F * fright);
  p.neck_pitch = -(0.12F * fright) - (0.18F * crouch);
  p.neck_yaw = -0.30F * fright;
  p.jaw = 0.50F * fright;
  p.ears_turned = fright;
  p.head_roll = -0.16F * hop;
  for (Foot& foot : p.feet) {
    foot.shift = QVector3D(0.060F, 0.0F, -0.040F) * (fright * rise(hop, 0.0F, 0.6F));
    foot.shift.setY(0.130F * hop);
    foot.flex = 0.60F * hop;
    foot.swing = 0.30F * fright;
  }
  // Open palms thrown up in front of the face.
  Grip const ward{{0.150F, 0.520F + (0.050F * hop), 0.215F},
                  {0.24F, 0.95F, 0.12F},
                  {-0.10F, -0.12F, 0.98F},
                  0.90F};
  for (std::size_t const hand : k_hands) {
    hold(p, hand, ward, fright);
  }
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
      {-0.140F * tip, (-0.296F * tip) - (0.080F * clutch) + (0.014F * settle), 0.0F});
  p.spine_arch = 0.030F * tip;
  p.neck_pitch = (-0.30F * clutch) - (0.38F * tip);
  p.neck_yaw = -0.24F * tip;
  p.jaw = 0.22F * rise(t, 0.0F, 0.3F);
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
  float const stir = swell(t, 0.44F, 0.47F, 0.60F, 0.68F);
  Posture p = seated(t, 0.86F);
  p.spine_arch = 0.050F;
  p.neck_pitch = -0.80F + (0.56F * stir) + (0.03F * wave(t * 4.0F));
  p.head_pitch = -0.30F + (0.34F * stir);
  p.head_yaw = 0.60F * stir;
  p.head_roll = (0.10F * wave(t)) - (0.14F * stir);
  p.ears_turned = 0.35F * (1.0F - stir);
  Grip const folded{{0.004F, 0.196F, 0.176F},
                    {-0.92F, -0.32F, 0.10F},
                    {-0.10F, -0.30F, -0.95F},
                    0.70F};
  hold(p, k_left_hand, folded);
  hold(p, k_right_hand, folded);
  p.feet[k_right_hand].shift += QVector3D(0.0F, 0.022F, 0.014F);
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
  p.jaw = 0.20F + (0.40F * lift);
  p.ears_turned = 0.75F + (0.25F * impact);
  Grip const slap{
      {0.130F, 0.270F, 0.330F}, {0.05F, 0.30F, 0.95F}, {0.0F, -0.95F, 0.30F}, 0.35F};
  hold(p, k_left_hand, slap, left);
  hold(p, k_right_hand, slap, right);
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
