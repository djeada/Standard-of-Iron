#include <array>
#include <cmath>
#include <utility>

#include "render/creature/wildlife/monkey.h"
#include "render/creature/wildlife/monkey_build.h"
#include "render/creature/wildlife/organic_skin.h"
#include "render/creature/wildlife/wildlife_parts.h"

namespace Render::Wildlife {

namespace {

constexpr auto role(MonkeyRole r) -> std::uint8_t {
  return static_cast<std::uint8_t>(r);
}

constexpr std::array<Bone, k_leg_count> k_palm{
    Bone::FootFL, Bone::FootFR, Bone::FootBL, Bone::FootBR};

auto body(bool full) -> std::vector<Flesh> {
  const Anatomy& a = k_monkey_anatomy;
  constexpr std::uint8_t fur = role(MonkeyRole::Fur);
  constexpr QVector3D k_round(1.0F, 1.0F, 1.0F);
  std::vector<Flesh> flesh{
      {{0, .400F, .130F},
       {0, .385F, .020F},
       .132F,
       .121F,
       Bone::Chest,
       fur,
       .05F,
       k_round,
       .012F},
      {{0, .375F, -.020F},
       {0, .368F, -.170F},
       .116F,
       .124F,
       Bone::Body,
       fur,
       .05F,
       k_round,
       .010F},
      {{0, .366F, -.215F},
       {0, .372F, -.228F},
       .082F,
       .075F,
       Bone::Body,
       fur,
       .04F,
       {1.15F, 1, 1},
       .006F},
      {a.withers - QVector3D(0, .024F, .006F),
       a.poll - QVector3D(0, .014F, .010F),
       .106F,
       .086F,
       Bone::NeckTop,
       fur,
       .04F,
       k_round,
       .014F},
      // A low swept crown above the bare mask and a short, broad muzzle.
      {a.poll + QVector3D(0, .016F, -.006F),
       a.poll + QVector3D(0, .012F, .013F),
       .090F,
       .082F,
       Bone::Head,
       fur,
       .03F,
       k_round,
       .008F},
      {a.poll + QVector3D(0, .063F, .018F),
       a.poll + QVector3D(0, .098F, -.020F),
       .040F,
       .019F,
       Bone::Head,
       fur,
       .022F,
       {1.28F, 1, 1},
       .008F},
  };
  for (float const side : {-1.0F, 1.0F}) {
    // Whiskers sweep back and down past the ears, framing the face even
    // when the animal sits up to look around.
    flesh.push_back({a.poll + QVector3D(side * .056F, .012F, .039F),
                     a.poll + QVector3D(side * .083F, -.049F, .006F),
                     .039F,
                     .032F,
                     Bone::Head,
                     role(MonkeyRole::Ruff),
                     .021F,
                     k_round,
                     .012F});
    flesh.push_back({a.poll + QVector3D(side * .048F, -.027F, .044F),
                     a.poll + QVector3D(side * .065F, -.073F, .017F),
                     .036F,
                     .018F,
                     Bone::Head,
                     role(MonkeyRole::Ruff),
                     .020F,
                     k_round,
                     .009F});
  }
  constexpr std::array<Bone, k_leg_count> k_upper{
      Bone::ShoulderFL, Bone::ShoulderFR, Bone::ShoulderBL, Bone::ShoulderBR};
  constexpr std::array<Bone, k_leg_count> k_lower{
      Bone::KneeFL, Bone::KneeFR, Bone::KneeBL, Bone::KneeBR};
  constexpr std::uint8_t hand = role(MonkeyRole::Hand);
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    const LegJoints& leg = a.legs[i];
    bool const front = i < 2U;
    QVector3D const reach = leg.toe - leg.foot;
    flesh.push_back({leg.shoulder + QVector3D(-.15F * leg.shoulder.x(), .012F, 0),
                     leg.knee,
                     front ? .062F : .080F,
                     front ? .038F : .044F,
                     k_upper[i],
                     fur,
                     .04F,
                     {.86F, 1, 1},
                     .008F});
    flesh.push_back({leg.knee,
                     leg.foot + QVector3D(0, .012F, 0),
                     front ? .040F : .042F,
                     .029F,
                     k_lower[i],
                     fur,
                     .022F,
                     k_round,
                     .006F});
    flesh.push_back({leg.foot,
                     leg.foot + (reach * (full ? .49F : .89F)),
                     .027F,
                     .025F,
                     k_palm[i],
                     hand,
                     .016F,
                     {1.15F, .8F, 1}});
  }
  return flesh;
}

// Fingers are thinner than a cell of the hide. Give them their own tapered
// outlines so the palms stay readable when the animal reaches for food.
void add_fingers(MeshNodes& nodes) {
  using Render::Creature::Quadruped::TubeNode;
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    const auto& leg = k_monkey_anatomy.legs[i];
    const QVector3D reach = leg.toe - leg.foot;
    const auto digit = [&](QVector3D root, QVector3D tip) {
      nodes.push_back(make_part("monkey.digit",
                                k_palm[i],
                                role(MonkeyRole::Hand),
                                TubeNode{root, tip, .010F, .007F, .004F, 3U, 6U}));
    };
    for (float const finger : {-1.5F, -.5F, .5F, 1.5F}) {
      const QVector3D spread(finger * .017F, 0, 0);
      const float length = .018F - std::abs(finger) * .007F;
      digit(leg.foot + reach * .48F + spread * .72F,
            leg.toe + spread + QVector3D(0, -.003F, length));
    }
    const QVector3D inside(leg.foot.x() < 0.0F ? .042F : -.042F, 0, 0);
    digit(leg.foot + reach * .25F + inside * .40F, leg.foot + reach * .65F + inside);
  }
}

auto thick_coat(const QVector3D& p) -> float {
  return coat_noise({p.x() * 30.0F, p.y() * 22.0F, p.z() * 18.0F}) +
         (0.6F * coat_noise(p * 52.0F)) - 0.55F;
}

auto markings(const QVector3D& p,
              const QVector3D& n,
              std::uint8_t from) -> std::uint8_t {
  if (from != role(MonkeyRole::Fur)) {
    return from;
  }
  // Follow the animal's anatomy. Using surface normals alone leaves dark
  // patches on its knees and changes the boundaries at low detail.
  const float edge = (coat_noise(p * 34.0F) - 0.5F) * 0.022F;
  const float y = p.y() + edge;
  if (p.z() > 0.15F && y > 0.49F) {
    if (p.z() > 0.256F && y > 0.572F && y < 0.635F) {
      return role(MonkeyRole::Brow);
    }
    return role(y > 0.628F ? MonkeyRole::Back : MonkeyRole::Fur);
  }
  if (y > 0.433F + 0.15F * p.z() && n.y() > 0.0F) {
    return role(MonkeyRole::Back);
  }
  if (std::abs(p.x()) < .070F && y < .350F + .52F * p.z() && y > .218F) {
    return role(MonkeyRole::Pale);
  }
  return role(MonkeyRole::Fur);
}

void add_face(MeshNodes& nodes, bool full) {
  const Anatomy& a = k_monkey_anatomy;
  // Keep the mask on the head bone. A separate fine surface gives the
  // cheeks a rounded outline without refining the entire body.
  constexpr auto face = role(MonkeyRole::Face);
  std::vector<Flesh> mask{{a.poll + QVector3D(0, -.021F, .084F),
                           a.muzzle + QVector3D(0, 0, -.020F),
                           .038F,
                           .029F,
                           Bone::Head,
                           face,
                           .018F,
                           {1.28F, .72F, 1}}};
  for (float const side : {-1.0F, 1.0F}) {
    mask.push_back({a.poll + QVector3D(side * .026F, .008F, .072F),
                    a.poll + QVector3D(side * .036F, -.012F, .066F),
                    .037F,
                    .033F,
                    Bone::Head,
                    face,
                    .018F});
  }
  append(nodes,
         grow_skin({.name = "monkey.mask",
                    .flesh = std::move(mask),
                    .cell = full ? .012F : .025F}));

  const QVector3D nose = a.muzzle + QVector3D(0, .011F, 0);
  for (float const side : {-1.0F, 1.0F}) {
    // Leave the dark eye shapes on the distant animal, too.
    QVector3D const eye = a.poll + QVector3D(side * .029F, .008F, .103F);
    nodes.push_back(bead(
        "monkey.eye", Bone::Head, role(MonkeyRole::Eye), eye, {.0165F, .0140F, .010F}));
    if (!full) {
      continue;
    }
    const QVector3D pupil = eye + QVector3D(-side * .0015F, 0, .011F);
    nodes.push_back(bead("monkey.iris",
                         Bone::Head,
                         role(MonkeyRole::Iris),
                         pupil - QVector3D(0, 0, .004F),
                         {.012F, .012F, .006F}));
    nodes.push_back(bead("monkey.pupil",
                         Bone::Head,
                         role(MonkeyRole::Eye),
                         pupil,
                         {.008F, .0085F, .004F}));
    nodes.push_back(bead("monkey.glint",
                         Bone::Head,
                         role(MonkeyRole::Glint),
                         pupil + QVector3D(-.003F, .004F, .003F),
                         {.003F, .003F, .002F}));
    nodes.push_back(bead("monkey.nostril",
                         Bone::Head,
                         role(MonkeyRole::Lip),
                         nose + QVector3D(side * .006F, -.003F, .007F),
                         {.0035F, .0030F, .0025F}));
  }
  nodes.push_back(bead(
      "monkey.nose", Bone::Head, role(MonkeyRole::Nose), nose, {.015F, .009F, .009F}));
}

} // namespace

auto grow_monkey(SkinDetail detail) -> MeshNodes {
  const Anatomy& a = k_monkey_anatomy;
  bool const full = detail == SkinDetail::Full;
  MeshNodes nodes = grow_skin({.name = "monkey.hide",
                               .flesh = body(full),
                               .cell = full ? 0.018F : 0.038F,
                               .coat = &thick_coat,
                               .paint = &markings});
  append(nodes,
         grow_skin({.name = "monkey.jaw",
                    .flesh = {{a.jaw_hinge,
                               a.jaw_tip,
                               .035F,
                               .024F,
                               Bone::Jaw,
                               role(MonkeyRole::Face),
                               .02F,
                               {1.1F, .7F, 1}}},
                    .cell = full ? 0.012F : 0.030F}));
  nodes.push_back(bead("monkey.mouth",
                       Bone::Jaw,
                       role(MonkeyRole::Lip),
                       a.jaw_tip + QVector3D(0, .011F, .009F),
                       {.022F, .0035F, .013F}));
  for (float const side : {-1.0F, 1.0F}) {
    const bool left = side < 0.0F;
    const auto bone = left ? Bone::EarL : Bone::EarR;
    const auto ear = a.ear_base * .40F + a.ear_tip * .60F;
    const auto centre = left ? mirrored(ear) : ear;
    nodes.push_back(
        bead("monkey.ear", bone, role(MonkeyRole::Fur), centre, {.027F, .031F, .017F}));
    if (full) {
      nodes.push_back(bead("monkey.inner_ear",
                           bone,
                           role(MonkeyRole::Face),
                           centre + QVector3D(side * .007F, 0, .010F),
                           {.017F, .022F, .009F}));
    }
  }
  if (full) {
    add_fingers(nodes);
  }
  add_face(nodes, full);
  return nodes;
}

} // namespace Render::Wildlife
