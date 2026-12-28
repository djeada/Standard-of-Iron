#include <array>
#include <cmath>
#include <utility>

#include "render/creature/organic_skin.h"
#include "render/creature/wildlife/monkey.h"
#include "render/creature/wildlife/monkey_build.h"
#include "render/creature/wildlife/wildlife_parts.h"

namespace Render::Wildlife {

namespace {

using Creature::coat_noise;
using Creature::Flesh;
using Creature::grow_skin;

constexpr auto role(MonkeyRole r) -> std::uint8_t {
  return static_cast<std::uint8_t>(r);
}

// Tones, see monkey.h.
constexpr float k_fur = 0.0F;
constexpr float k_pale = 0.5F;
constexpr float k_bare = 0.999F;

constexpr std::array<Bone, k_leg_count> k_upper{
    Bone::ShoulderFL, Bone::ShoulderFR, Bone::ShoulderBL, Bone::ShoulderBR};
constexpr std::array<Bone, k_leg_count> k_lower{
    Bone::KneeFL, Bone::KneeFR, Bone::KneeBL, Bone::KneeBR};
constexpr std::array<Bone, k_leg_count> k_paw{
    Bone::FootFL, Bone::FootFR, Bone::FootBL, Bone::FootBR};

auto flesh(Bone bone,
           const QVector3D& a,
           const QVector3D& b,
           float radius_a,
           float radius_b,
           float tone,
           float blend,
           const QVector3D& squash = {1.0F, 1.0F, 1.0F},
           float fluff = 0.0F) -> Flesh {
  return {.a = a,
          .b = b,
          .radius_a = radius_a,
          .radius_b = radius_b,
          .bone = bone,
          .role = role(MonkeyRole::Coat),
          .blend = blend,
          .squash = squash,
          .fluff = fluff,
          .tone = tone};
}

auto hollow(Bone bone, const QVector3D& at, float radius, float blend) -> Flesh {
  Flesh piece = flesh(bone, at, at, radius, radius, k_bare, blend);
  piece.carve = true;
  return piece;
}

auto trunk() -> std::vector<Flesh> {
  constexpr QVector3D k_deep(0.90F, 1.08F, 1.0F);
  constexpr float k_shaggy = 0.007F;
  std::vector<Flesh> body{
      flesh(Bone::Chest,
            {0, .394F, .128F},
            {0, .388F, .020F},
            .092F,
            .094F,
            k_fur,
            .05F,
            k_deep,
            k_shaggy),
      flesh(Bone::Body,
            {0, .378F, -.010F},
            {0, .368F, -.130F},
            .090F,
            .090F,
            k_fur,
            .05F,
            k_deep,
            k_shaggy),
      flesh(Bone::Body,
            {0, .362F, -.180F},
            {0, .352F, -.215F},
            .088F,
            .070F,
            k_fur,
            .05F,
            {1.06F, 1, 1},
            k_shaggy),
      flesh(Bone::Chest,
            {0, .355F, .135F},
            {0, .338F, .030F},
            .070F,
            .074F,
            k_pale,
            .04F,
            {.86F, 1, 1}),
      flesh(Bone::Body,
            {0, .336F, .010F},
            {0, .328F, -.130F},
            .074F,
            .066F,
            k_pale,
            .04F),
      flesh(Bone::NeckTop,
            {0, .432F, .130F},
            {0, .520F, .200F},
            .078F,
            .062F,
            k_fur,
            .045F,
            {.95F, 1, 1},
            .010F),
      flesh(Bone::NeckTop,
            {0, .405F, .185F},
            {0, .478F, .232F},
            .052F,
            .044F,
            k_pale,
            .035F),
  };
  for (float const side : {-1.0F, 1.0F}) {
    // Shoulder blades, and the bare pads it sits on.
    body.push_back(flesh(Bone::Chest,
                         {side * .046F, .432F, .118F},
                         {side * .050F, .425F, .060F},
                         .046F,
                         .036F,
                         k_fur,
                         .05F,
                         {1, 1, 1},
                         k_shaggy));
    body.push_back(flesh(Bone::Body,
                         {side * .030F, .318F, -.262F},
                         {side * .032F, .300F, -.250F},
                         .021F,
                         .018F,
                         k_bare,
                         .014F,
                         {1, 1, .7F}));
  }
  return body;
}

void add_limbs(std::vector<Flesh>& body) {
  constexpr float k_feathered = 0.005F;
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    const LegJoints& leg = k_monkey_anatomy.legs[i];
    float const side = leg.shoulder.x() < 0.0F ? -1.0F : 1.0F;
    QVector3D const shin = leg.foot - leg.knee;
    if (i < 2U) {
      QVector3D const arm = leg.knee - leg.shoulder;
      body.push_back(flesh(k_upper[i],
                           leg.shoulder + QVector3D(side * .004F, .004F, 0),
                           leg.shoulder + (arm * .30F),
                           .054F,
                           .046F,
                           k_fur,
                           .045F,
                           {.78F, 1, 1},
                           k_feathered));
      body.push_back(flesh(k_upper[i],
                           leg.shoulder + (arm * .30F) + QVector3D(0, 0, -.010F),
                           leg.knee,
                           .043F,
                           .029F,
                           k_fur,
                           .030F,
                           {.86F, 1, 1},
                           k_feathered));
      body.push_back(flesh(k_lower[i],
                           leg.knee + (shin * .10F) + QVector3D(0, 0, .004F),
                           leg.knee + (shin * .45F),
                           .034F,
                           .029F,
                           k_fur,
                           .022F,
                           {1, 1, 1},
                           k_feathered));
      body.push_back(flesh(k_lower[i],
                           leg.knee + (shin * .45F),
                           leg.foot + QVector3D(0, .010F, 0),
                           .028F,
                           .0175F,
                           .12F,
                           .020F,
                           {1.1F, 1, 1},
                           k_feathered));
      continue;
    }
    QVector3D const thigh = leg.knee - leg.shoulder;
    body.push_back(flesh(k_upper[i],
                         leg.shoulder + QVector3D(side * .008F, 0, -.012F),
                         leg.shoulder + (thigh * .55F),
                         .076F,
                         .058F,
                         k_fur,
                         .045F,
                         {.66F, 1, 1.04F},
                         k_feathered));
    body.push_back(flesh(k_upper[i],
                         leg.shoulder + (thigh * .50F),
                         leg.knee,
                         .052F,
                         .033F,
                         k_fur,
                         .030F,
                         {.84F, 1, 1},
                         k_feathered));
    body.push_back(flesh(k_lower[i],
                         leg.knee,
                         leg.knee + (shin * .42F) + QVector3D(0, 0, -.006F),
                         .033F,
                         .033F,
                         k_fur,
                         .022F,
                         {.92F, 1, 1},
                         k_feathered));
    body.push_back(flesh(k_lower[i],
                         leg.knee + (shin * .42F) + QVector3D(0, 0, -.004F),
                         leg.foot + QVector3D(0, .012F, 0),
                         .030F,
                         .0185F,
                         .12F,
                         .020F,
                         {1, 1, 1},
                         k_feathered));
  }
}

// Palm, four fingers and a thumb. On the ground the palm slopes and the fingers lie
// flat; held up, the same bend is a hand at rest.
auto hand(std::size_t i) -> std::vector<Flesh> {
  const LegJoints& leg = k_monkey_anatomy.legs[i];
  Bone const bone = k_paw[i];
  float const inside = leg.foot.x() < 0.0F ? 1.0F : -1.0F;
  bool const front = i < 2U;
  constexpr float k_web = 0.005F;
  QVector3D const wrist = leg.foot;
  QVector3D const ball = leg.toe;
  std::vector<Flesh> pieces{
      flesh(k_lower[i],
            wrist + QVector3D(0, .016F, 0),
            wrist,
            .0165F,
            .0165F,
            k_pale,
            .012F),
      flesh(bone,
            wrist + QVector3D(0, front ? -.010F : -.034F, front ? .010F : -.010F),
            ball + QVector3D(0, .004F, -.004F),
            front ? .0160F : .0175F,
            .0150F,
            k_bare,
            .012F,
            {1.45F, .85F, 1}),
  };
  if (!front) {
    pieces.push_back(flesh(bone,
                           wrist,
                           wrist + QVector3D(0, -.020F, .022F),
                           .0170F,
                           .0165F,
                           k_bare,
                           .014F));
  }
  constexpr std::array<float, 4> k_length{.030F, .037F, .035F, .026F};
  for (std::size_t digit = 0; digit < k_length.size(); ++digit) {
    float const across = inside * (1.5F - static_cast<float>(digit));
    float const reach = k_length[digit] * (front ? 1.0F : .82F);
    QVector3D const root = ball + QVector3D(across * .0112F, .003F, .002F);
    QVector3D const middle =
        ball + QVector3D(across * .0142F, .0035F, .004F + (reach * .55F));
    QVector3D const tip = ball + QVector3D(across * .0160F, -.0045F, .010F + reach);
    pieces.push_back(flesh(bone, root, middle, .0078F, .0070F, k_bare, k_web));
    pieces.push_back(flesh(bone, middle, tip, .0070F, .0054F, k_bare, k_web));
  }
  // The thumb stands off to the inside; on a foot it is a second, stronger one.
  float const stout = front ? 1.0F : 1.3F;
  QVector3D const root = wrist + ((ball - wrist) * (front ? .35F : .45F)) +
                         QVector3D(inside * .014F, front ? 0.0F : -.010F, 0);
  QVector3D const knuckle = root + QVector3D(inside * .017F * stout, -.010F, .012F);
  QVector3D const tip = knuckle + QVector3D(inside * .007F, -.006F, .017F * stout);
  pieces.push_back(
      flesh(bone, root, knuckle, .0085F * stout, .0074F * stout, k_bare, .007F));
  pieces.push_back(
      flesh(bone, knuckle, tip, .0074F * stout, .0056F * stout, k_bare, k_web));
  return pieces;
}

// A spot on the skull: sideways, up from the line between poll and muzzle, and along
// it.
auto on_head(float x, float up, float ahead) -> QVector3D {
  QVector3D const along =
      (k_monkey_anatomy.muzzle - k_monkey_anatomy.poll).normalized();
  QVector3D const above(0, along.z(), -along.y());
  return k_monkey_anatomy.poll + QVector3D(x, 0, 0) + (above * up) + (along * ahead);
}

constexpr float k_eye_apart = .0235F;
constexpr float k_eye_up = .010F;
constexpr float k_eye_ahead = .0735F;

auto skull() -> std::vector<Flesh> {
  constexpr Bone k_bone = Bone::Head;
  constexpr QVector3D k_round(1.0F, 1.0F, 1.0F);
  std::vector<Flesh> head{
      flesh(k_bone,
            on_head(0, .016F, -.016F),
            on_head(0, .010F, .022F),
            .071F,
            .062F,
            k_fur,
            .03F,
            {.98F, .94F, 1},
            .005F),
      // Neck and throat, so that the head never sits on a bare stalk.
      flesh(k_bone,
            on_head(0, -.012F, -.040F),
            on_head(0, -.040F, -.010F),
            .058F,
            .046F,
            .28F,
            .03F,
            k_round,
            .006F),
      flesh(k_bone,
            on_head(0, .000F, .050F),
            on_head(0, -.012F, .058F),
            .042F,
            .038F,
            k_bare,
            .018F,
            {1.02F, 1, .72F}),
      // A long flat-sided muzzle with a straight bridge.
      flesh(k_bone,
            on_head(0, -.020F, .066F),
            on_head(0, -.024F, .106F),
            .034F,
            .0235F,
            k_bare,
            .018F,
            {1.04F, .80F, 1}),
      flesh(k_bone,
            on_head(0, .008F, .072F),
            on_head(0, -.008F, .112F),
            .0125F,
            .0110F,
            k_bare,
            .012F),
  };
  for (float const side : {-1.0F, 1.0F}) {
    head.push_back(flesh(k_bone,
                         on_head(side * .010F, .0285F, .070F),
                         on_head(side * .040F, .0240F, .056F),
                         .0125F,
                         .0125F,
                         .80F,
                         .014F));
    head.push_back(flesh(k_bone,
                         on_head(side * .012F, .044F, .054F),
                         on_head(side * .044F, .036F, .038F),
                         .017F,
                         .017F,
                         .10F,
                         .016F,
                         k_round,
                         .004F));
    head.push_back(flesh(k_bone,
                         on_head(side * .036F, -.012F, .056F),
                         on_head(side * .030F, -.026F, .066F),
                         .020F,
                         .017F,
                         k_bare,
                         .016F));
    // Whiskers sweep back and down past the ears and frame the face.
    head.push_back(flesh(k_bone,
                         on_head(side * .050F, .004F, .034F),
                         on_head(side * .060F, -.040F, .010F),
                         .028F,
                         .027F,
                         k_pale,
                         .020F,
                         k_round,
                         .007F));
    head.push_back(flesh(k_bone,
                         on_head(side * .040F, -.040F, .034F),
                         on_head(side * .046F, -.058F, .006F),
                         .022F,
                         .022F,
                         k_pale,
                         .020F,
                         k_round,
                         .006F));
    QVector3D const eye = on_head(side * k_eye_apart, k_eye_up, k_eye_ahead);
    head.push_back(hollow(k_bone, eye + QVector3D(0, 0, .010F), .0125F, .010F));
    // Lids, thick above and thin below.
    head.push_back(flesh(k_bone,
                         eye + QVector3D(-side * .009F, .0085F, .0045F),
                         eye + QVector3D(side * .010F, .0080F, .0005F),
                         .0052F,
                         .0052F,
                         k_bare,
                         .005F));
    head.push_back(flesh(k_bone,
                         eye + QVector3D(-side * .008F, -.0088F, .0035F),
                         eye + QVector3D(side * .009F, -.0085F, .0000F),
                         .0042F,
                         .0042F,
                         k_bare,
                         .005F));
    head.push_back(
        hollow(k_bone, on_head(side * .0062F, -.0140F, .1235F), .0036F, .004F));
    Bone const ear_bone = side < 0.0F ? Bone::EarL : Bone::EarR;
    QVector3D const ear = on_head(side * .074F, .018F, -.008F);
    head.push_back(flesh(ear_bone,
                         ear,
                         ear + QVector3D(side * .006F, .008F, -.008F),
                         .021F,
                         .018F,
                         k_bare,
                         .010F,
                         {.42F, 1.1F, .9F}));
    head.push_back(
        hollow(ear_bone, ear + QVector3D(side * .012F, .004F, .008F), .0130F, .008F));
  }
  return head;
}

auto jaw() -> std::vector<Flesh> {
  const Anatomy& a = k_monkey_anatomy;
  return {
      flesh(Bone::Jaw,
            a.jaw_hinge,
            a.jaw_hinge + ((a.jaw_tip - a.jaw_hinge) * .45F),
            .034F,
            .027F,
            k_pale,
            .020F,
            {1.12F, .74F, 1}),
      flesh(Bone::Jaw,
            a.jaw_hinge + ((a.jaw_tip - a.jaw_hinge) * .55F),
            a.jaw_tip + QVector3D(0, .003F, .002F),
            .026F,
            .0175F,
            k_bare,
            .016F,
            {1.08F, .72F, 1}),
  };
}

auto thick_coat(const QVector3D& p) -> float {
  return coat_noise({p.x() * 34.0F, p.y() * 24.0F, p.z() * 20.0F}) +
         (0.6F * coat_noise(p * 58.0F)) - 0.75F;
}

// Back along the trunk, down the limbs, and swept off the face.
auto hair_at(const QVector3D& p) -> QVector3D {
  float const side = p.x() < 0.0F ? -1.0F : 1.0F;
  if (p.z() > .165F && p.y() > .455F) {
    bool const cheek = std::fabs(p.x()) > .042F && p.y() < .555F;
    return cheek ? QVector3D(side * .012F, -.013F, -.017F)
                 : QVector3D(0.0F, .003F, -.017F);
  }
  float const limb = std::clamp((.330F - p.y()) / .080F, 0.0F, 1.0F);
  return (QVector3D(0, -.010F, -.025F) * (1.0F - limb)) +
         (QVector3D(side * .002F, -.020F, -.005F) * limb);
}

auto lock_at(const QVector3D& p, const QVector3D& normal, float tone) -> QVector3D {
  float const chance = coat_noise(p * 410.0F);
  if (tone > .56F || chance < .46F) {
    return {};
  }
  QVector3D const hair = hair_at(p) * (0.65F + (0.75F * coat_noise(p * 190.0F)));
  QVector3D const flat = hair - (normal * QVector3D::dotProduct(hair, normal));
  return flat + (normal * (hair.length() * 0.30F));
}

void add_eyes(MeshNodes& nodes, bool full) {
  QVector3D const ahead = QVector3D(0, 0, 1);
  for (float const side : {-1.0F, 1.0F}) {
    // Leave the dark eyes on the distant animal, too.
    QVector3D const eye = on_head(side * k_eye_apart, k_eye_up, k_eye_ahead);
    nodes.push_back(bead("monkey.eye",
                         Bone::Head,
                         role(MonkeyRole::Eye),
                         eye,
                         {.0105F, .0100F, .0100F}));
    if (!full) {
      continue;
    }
    QVector3D const front = eye + (ahead * .0068F) + QVector3D(side * .0004F, 0, 0);
    nodes.push_back(bead("monkey.iris",
                         Bone::Head,
                         role(MonkeyRole::Iris),
                         front,
                         {.0068F, .0068F, .0040F}));
    nodes.push_back(bead("monkey.pupil",
                         Bone::Head,
                         role(MonkeyRole::Eye),
                         front + (ahead * .0022F),
                         {.0036F, .0036F, .0024F}));
    nodes.push_back(bead("monkey.glint",
                         Bone::Head,
                         role(MonkeyRole::Glint),
                         front + QVector3D(-.0022F, .0030F, .0034F),
                         {.0014F, .0014F, .0010F}));
  }
}

} // namespace

auto grow_monkey(SkinDetail detail) -> MeshNodes {
  bool const full = detail == SkinDetail::Full;
  std::function<QVector3D(const QVector3D&, const QVector3D&, float)> const hair =
      full ? &lock_at : nullptr;
  std::vector<Flesh> body = trunk();
  add_limbs(body);
  MeshNodes nodes = grow_skin({.name = "monkey.body",
                               .flesh = std::move(body),
                               .cell = full ? .0158F : .032F,
                               .coat = &thick_coat,
                               .lock = hair});
  append(nodes,
         grow_skin({.name = "monkey.head",
                    .flesh = skull(),
                    .cell = full ? .0064F : .018F,
                    .weight_softness = .010F,
                    .coat = &thick_coat,
                    .lock = hair}));
  append(nodes,
         grow_skin({.name = "monkey.jaw",
                    .flesh = jaw(),
                    .cell = full ? .0072F : .020F,
                    .weight_softness = .010F}));
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    append(nodes,
           grow_skin({.name = "monkey.hand",
                      .flesh = hand(i),
                      .cell = full ? .0056F : .014F,
                      .weight_softness = .008F}));
  }
  const Anatomy& a = k_monkey_anatomy;
  nodes.push_back(bead("monkey.mouth",
                       Bone::Jaw,
                       role(MonkeyRole::Dark),
                       a.jaw_tip + QVector3D(0, .0135F, -.012F),
                       {.0205F, .0030F, .0225F}));
  add_eyes(nodes, full);
  return nodes;
}

} // namespace Render::Wildlife
