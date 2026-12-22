#include <cmath>

#include "render/creature/wildlife/monkey.h"
#include "render/creature/wildlife/monkey_build.h"
#include "render/creature/wildlife/organic_skin.h"
#include "render/creature/wildlife/wildlife_parts.h"

namespace Render::Wildlife {

namespace {

constexpr auto role(MonkeyRole r) -> std::uint8_t {
  return static_cast<std::uint8_t>(r);
}

auto body() -> std::vector<Flesh> {
  const Anatomy& a = k_monkey_anatomy;
  constexpr std::uint8_t fur = role(MonkeyRole::Fur);
  constexpr std::uint8_t face = role(MonkeyRole::Face);
  constexpr QVector3D k_round(1.0F, 1.0F, 1.0F);
  std::vector<Flesh> flesh{
      {{0, .400F, .130F},
       {0, .385F, .020F},
       .122F,
       .118F,
       Bone::Chest,
       fur,
       .05F,
       k_round,
       .012F},
      {{0, .375F, -.020F},
       {0, .368F, -.170F},
       .120F,
       .112F,
       Bone::Body,
       fur,
       .05F,
       k_round,
       .010F},
      {{0, .366F, -.215F},
       {0, .372F, -.228F},
       .074F,
       .066F,
       Bone::Body,
       fur,
       .04F,
       {1.15F, 1, 1},
       .006F},
      {a.withers - QVector3D(0, .024F, .006F),
       a.poll - QVector3D(0, .014F, .010F),
       .098F,
       .084F,
       Bone::NeckTop,
       fur,
       .04F,
       k_round,
       .014F},
      // Skull with a full ruff of cheek fur round a flat bare face.
      {a.poll + QVector3D(0, .010F, .004F),
       a.poll + QVector3D(0, .010F, .026F),
       .084F,
       .076F,
       Bone::Head,
       fur,
       .03F,
       k_round,
       .008F},
      {a.poll + QVector3D(.040F, -.034F, .020F),
       a.poll + QVector3D(.058F, -.052F, .012F),
       .042F,
       .032F,
       Bone::Head,
       role(MonkeyRole::Pale),
       .025F,
       k_round,
       .010F},
      {a.poll + QVector3D(-.040F, -.034F, .020F),
       a.poll + QVector3D(-.058F, -.052F, .012F),
       .042F,
       .032F,
       Bone::Head,
       role(MonkeyRole::Pale),
       .025F,
       k_round,
       .010F},
      {a.poll + QVector3D(-.030F, .028F, .078F),
       a.poll + QVector3D(.030F, .028F, .078F),
       .024F,
       .024F,
       Bone::Head,
       fur,
       .018F,
       k_round,
       .003F},
      {a.poll + QVector3D(0, -.006F, .066F),
       a.poll + QVector3D(0, -.020F, .080F),
       .046F,
       .040F,
       Bone::Head,
       face,
       .020F},
      {a.poll + QVector3D(0, -.024F, .084F),
       a.muzzle + QVector3D(0, 0, -.022F),
       .036F,
       .028F,
       Bone::Head,
       face,
       .024F,
       {1.15F, .9F, 1}},
      {a.tail_base + QVector3D(0, 0, .02F),
       a.tail_tip,
       .024F,
       .014F,
       Bone::TailBase,
       fur,
       .02F,
       k_round,
       .006F},
  };
  constexpr std::array<Bone, k_leg_count> k_upper{
      Bone::ShoulderFL, Bone::ShoulderFR, Bone::ShoulderBL, Bone::ShoulderBR};
  constexpr std::array<Bone, k_leg_count> k_lower{
      Bone::KneeFL, Bone::KneeFR, Bone::KneeBL, Bone::KneeBR};
  constexpr std::array<Bone, k_leg_count> k_palm{
      Bone::FootFL, Bone::FootFR, Bone::FootBL, Bone::FootBR};
  constexpr std::uint8_t hand = role(MonkeyRole::Hand);
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    const LegJoints& leg = a.legs[i];
    bool const front = i < 2U;
    QVector3D const reach = leg.toe - leg.foot;
    flesh.push_back({leg.shoulder + QVector3D(-.15F * leg.shoulder.x(), .012F, 0),
                     leg.knee,
                     front ? .058F : .078F,
                     front ? .038F : .044F,
                     k_upper[i],
                     fur,
                     .04F,
                     {.86F, 1, 1},
                     .008F});
    flesh.push_back({leg.knee,
                     leg.foot + QVector3D(0, .012F, 0),
                     front ? .040F : .042F,
                     .026F,
                     k_lower[i],
                     fur,
                     .022F,
                     k_round,
                     .006F});
    flesh.push_back({leg.foot,
                     leg.foot + (reach * .62F),
                     .024F,
                     .022F,
                     k_palm[i],
                     hand,
                     .016F,
                     {1.15F, .8F, 1}});
    for (float const finger : {-1.0F, 0.0F, 1.0F}) {
      QVector3D const spread(finger * .017F, 0, 0);
      flesh.push_back({leg.foot + (reach * .60F) + (spread * .7F),
                       leg.toe + spread + QVector3D(0, -.002F, .010F),
                       .012F,
                       .0085F,
                       k_palm[i],
                       hand,
                       .006F});
    }
    QVector3D const inside(leg.shoulder.x() < 0.0F ? .026F : -.026F, 0, 0);
    flesh.push_back({leg.foot + (reach * .25F) + inside * .5F,
                     leg.foot + (reach * .60F) + inside * 1.3F,
                     .012F,
                     .009F,
                     k_palm[i],
                     hand,
                     .008F});
  }
  return flesh;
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
  float const ragged = (coat_noise(p * 38.0F) - 0.5F) * 0.40F;
  if (n.y() + ragged < -0.45F) {
    return role(MonkeyRole::Pale);
  }
  return role(n.y() + ragged > 0.55F ? MonkeyRole::Back : MonkeyRole::Fur);
}

void add_face(MeshNodes& nodes) {
  const Anatomy& a = k_monkey_anatomy;
  for (float const side : {-1.0F, 1.0F}) {
    QVector3D const eye = a.poll + QVector3D(side * .023F, .004F, .103F);
    nodes.push_back(bead("monkey.iris",
                         Bone::Head,
                         role(MonkeyRole::Iris),
                         eye,
                         {.0115F, .0105F, .010F}));
    nodes.push_back(bead("monkey.pupil",
                         Bone::Head,
                         role(MonkeyRole::Eye),
                         eye + QVector3D(0, 0, .0065F),
                         {.0065F, .0070F, .0055F}));
    nodes.push_back(bead("monkey.nostril",
                         Bone::Head,
                         role(MonkeyRole::Lip),
                         a.muzzle + QVector3D(side * .009F, .014F, .003F),
                         {.005F, .004F, .005F}));
  }
}

} // namespace

auto grow_monkey(SkinDetail detail) -> MeshNodes {
  const Anatomy& a = k_monkey_anatomy;
  bool const full = detail == SkinDetail::Full;
  MeshNodes nodes = grow_skin({.name = "monkey.hide",
                               .flesh = body(),
                               .cell = full ? 0.0170F : 0.036F,
                               .coat = &thick_coat,
                               .paint = &markings});
  append(nodes,
         grow_skin({.name = "monkey.jaw",
                    .flesh = {{a.jaw_hinge,
                               a.jaw_tip,
                               .034F,
                               .023F,
                               Bone::Jaw,
                               role(MonkeyRole::Face),
                               .02F,
                               {1.1F, .7F, 1}}},
                    .cell = full ? 0.012F : 0.030F}));
  nodes.push_back(bead("monkey.mouth",
                       Bone::Jaw,
                       role(MonkeyRole::Lip),
                       (a.jaw_hinge + a.jaw_tip) * .5F + QVector3D(0, .012F, .018F),
                       {.020F, .006F, .026F}));
  for (float const side : {-1.0F, 1.0F}) {
    bool const left = side < 0.0F;
    auto place = [&](const QVector3D& p) {
      return left ? mirrored(p) : p;
    };
    append(nodes,
           grow_leaf({.name = "monkey.ear",
                      .bone = left ? Bone::EarL : Bone::EarR,
                      .outer_role = role(MonkeyRole::Fur),
                      .inner_role = role(MonkeyRole::Face),
                      .base = place(a.ear_base),
                      .tip = place(a.ear_tip),
                      .opening = {side * .5F, 0, 1},
                      .half_width = .027F,
                      .fullness = .8F}));
  }
  if (full) {
    add_face(nodes);
  }
  return nodes;
}

} // namespace Render::Wildlife
