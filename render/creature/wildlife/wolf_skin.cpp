#include <cmath>

#include "render/creature/organic_skin.h"
#include "render/creature/wildlife/wildlife_parts.h"
#include "render/creature/wildlife/wolf.h"
#include "render/creature/wildlife/wolf_build.h"

namespace Render::Wildlife {

namespace {

using Creature::coat_noise;
using Creature::Flesh;
using Creature::grow_leaf;
using Creature::grow_skin;
using Creature::SkinRecipe;

constexpr auto role(WolfRole r) -> std::uint8_t {
  return static_cast<std::uint8_t>(r);
}

constexpr std::array<Bone, k_leg_count> k_upper{
    Bone::ShoulderFL, Bone::ShoulderFR, Bone::ShoulderBL, Bone::ShoulderBR};
constexpr std::array<Bone, k_leg_count> k_lower{
    Bone::KneeFL, Bone::KneeFR, Bone::KneeBL, Bone::KneeBR};
constexpr std::array<Bone, k_leg_count> k_paw{
    Bone::FootFL, Bone::FootFR, Bone::FootBL, Bone::FootBR};

auto trunk() -> std::vector<Flesh> {
  const Anatomy& a = k_wolf_anatomy;
  constexpr std::uint8_t fur = role(WolfRole::Fur);
  constexpr QVector3D k_slab(0.84F, 1.0F, 1.0F);
  QVector3D const nape = a.poll - a.withers;
  return {
      // Deep ribs, a tucked waist, then the haunch.
      {{0, .492F, .225F},
       {0, .500F, .040F},
       .155F,
       .138F,
       Bone::Chest,
       fur,
       .06F,
       k_slab,
       .010F},
      {{0, .420F, .270F},
       {0, .415F, .110F},
       .092F,
       .085F,
       Bone::Chest,
       fur,
       .06F,
       {.8F, 1, 1},
       .010F},
      {{0, .518F, .010F},
       {0, .528F, -.190F},
       .120F,
       .104F,
       Bone::Body,
       fur,
       .06F,
       k_slab,
       .006F},
      {{0, .520F, -.250F},
       {0, .508F, -.330F},
       .122F,
       .098F,
       Bone::Body,
       fur,
       .05F,
       {.92F, 1, 1},
       .008F},
      {{0, .600F, .235F},
       {0, .592F, .060F},
       .066F,
       .052F,
       Bone::Chest,
       fur,
       .06F,
       {.8F, 1, 1},
       .012F},
      // Neck and the ruff that hides where it joins the chest.
      {a.withers - QVector3D(0, .045F, .020F),
       a.poll - QVector3D(0, .010F, .010F),
       .128F,
       .094F,
       Bone::NeckTop,
       fur,
       .05F,
       {.92F, 1, 1},
       .014F},
      {a.withers + (nape * .30F) - QVector3D(0, .050F, -.005F),
       a.withers + (nape * .75F) - QVector3D(0, .050F, .000F),
       .112F,
       .086F,
       Bone::NeckTop,
       fur,
       .05F,
       {.98F, 1, 1},
       .020F},
      // Skull, brow, cheeks and muzzle.
      {a.poll + QVector3D(0, .004F, .010F),
       a.poll + QVector3D(0, -.004F, .070F),
       .084F,
       .064F,
       Bone::Head,
       fur,
       .03F},
      {a.poll + QVector3D(.040F, -.032F, .010F),
       a.poll + QVector3D(.066F, -.050F, -.022F),
       .046F,
       .030F,
       Bone::Head,
       role(WolfRole::Pale),
       .03F,
       {1, 1, 1},
       .008F},
      {a.poll + QVector3D(-.040F, -.032F, .010F),
       a.poll + QVector3D(-.066F, -.050F, -.022F),
       .046F,
       .030F,
       Bone::Head,
       role(WolfRole::Pale),
       .03F,
       {1, 1, 1},
       .008F},
      {a.poll + QVector3D(0, -.014F, .085F),
       a.muzzle + QVector3D(0, .004F, -.026F),
       .053F,
       .033F,
       Bone::Head,
       fur,
       .035F,
       {.86F, 1, 1}},
      // Tail: thin at the root, a brush in the middle.
      {a.tail_base + QVector3D(0, .004F, .040F),
       a.tail_mid,
       .044F,
       .060F,
       Bone::TailBase,
       fur,
       .06F,
       {1, 1, 1},
       .007F},
      {a.tail_mid,
       a.tail_tip,
       .058F,
       .038F,
       Bone::TailTip,
       fur,
       .06F,
       {1, 1, 1},
       .008F},
      {a.tail_tip,
       a.tail_tip + QVector3D(0, -.105F, -.012F),
       .036F,
       .006F,
       Bone::TailTip,
       role(WolfRole::Saddle),
       .04F},
  };
}

void add_legs(std::vector<Flesh>& flesh) {
  constexpr std::uint8_t fur = role(WolfRole::Fur);
  constexpr std::uint8_t limb = role(WolfRole::Limb);
  constexpr std::uint8_t paw = role(WolfRole::Paw);
  for (std::size_t i = 0; i < k_leg_count; ++i) {
    const LegJoints& leg = k_wolf_anatomy.legs[i];
    bool const front = i < 2U;
    QVector3D const in(-0.12F * leg.shoulder.x(), 0.0F, 0.0F);
    if (front) {
      flesh.push_back({leg.shoulder + in + QVector3D(0, .100F, -.030F),
                       leg.shoulder + QVector3D(0, -.005F, .020F),
                       .058F,
                       .062F,
                       k_upper[i],
                       fur,
                       .05F,
                       {.72F, 1, 1},
                       .008F});
      flesh.push_back({leg.shoulder,
                       leg.knee + QVector3D(0, .020F, -.012F),
                       .058F,
                       .037F,
                       k_upper[i],
                       fur,
                       .035F,
                       {.9F, 1, 1}});
    } else {
      flesh.push_back({leg.shoulder + in + QVector3D(0, .020F, -.040F),
                       leg.shoulder + in + QVector3D(0, -.050F, .030F),
                       .100F,
                       .076F,
                       k_upper[i],
                       fur,
                       .05F,
                       {.66F, 1, 1},
                       .006F});
      flesh.push_back({leg.shoulder + QVector3D(0, -.060F, .020F),
                       leg.knee,
                       .070F,
                       .043F,
                       k_upper[i],
                       fur,
                       .04F,
                       {.8F, 1, 1}});
    }
    flesh.push_back(
        {leg.knee, leg.foot, front ? .036F : .040F, .025F, k_lower[i], limb, .022F});
    flesh.push_back({leg.foot,
                     leg.toe + QVector3D(0, .010F, 0),
                     .026F,
                     .024F,
                     k_paw[i],
                     limb,
                     .02F});
    flesh.push_back({leg.toe + QVector3D(0, .001F, .002F),
                     leg.toe + QVector3D(0, -.002F, .040F),
                     .030F,
                     .025F,
                     k_paw[i],
                     paw,
                     .02F,
                     {1.15F, .85F, 1}});
  }
}

auto shag(const QVector3D& p) -> float {
  return coat_noise({p.x() * 26.0F, p.y() * 20.0F, p.z() * 13.0F}) +
         (0.5F * coat_noise({p.x() * 47.0F, (p.y() * 40.0F) + 7.0F, p.z() * 24.0F})) -
         0.6F;
}

// Dark along the back, pale underneath and on the muzzle, with a ragged edge between.
auto markings(const QVector3D& p,
              const QVector3D& n,
              std::uint8_t from) -> std::uint8_t {
  if (from != role(WolfRole::Fur)) {
    return from;
  }
  float const ragged = (coat_noise(p * 34.0F) - 0.5F) * 0.40F;
  float const lit = n.y() + ragged;
  if (p.z() > k_wolf_anatomy.poll.z() + 0.055F) {
    return role(lit > 0.62F ? WolfRole::Saddle : WolfRole::Pale);
  }
  bool const throat = p.z() > 0.30F && n.y() < 0.30F && std::fabs(p.x()) < 0.085F;
  if (throat && lit < -0.05F) {
    return role(WolfRole::Cream);
  }
  if (lit < -0.62F) {
    return role(WolfRole::Pale);
  }
  return role(lit > 0.52F ? WolfRole::Saddle : WolfRole::Fur);
}

void add_face(MeshNodes& nodes) {
  const Anatomy& a = k_wolf_anatomy;
  nodes.push_back(bead("wolf.nose",
                       Bone::Head,
                       role(WolfRole::Nose),
                       a.muzzle + QVector3D(0, .010F, .002F),
                       {.023F, .019F, .020F}));
  for (float const side : {-1.0F, 1.0F}) {
    QVector3D const eye = a.poll + QVector3D(side * .047F, .024F, .076F);
    nodes.push_back(
        bead("wolf.eye", Bone::Head, role(WolfRole::Eye), eye, {.017F, .015F, .017F}));
    nodes.push_back(bead("wolf.iris",
                         Bone::Head,
                         role(WolfRole::Iris),
                         eye + QVector3D(side * .006F, .001F, .008F),
                         {.012F, .0115F, .011F}));
    nodes.push_back(bead("wolf.pupil",
                         Bone::Head,
                         role(WolfRole::Eye),
                         eye + QVector3D(side * .010F, .001F, .0155F),
                         {.006F, .007F, .005F}));
    QVector3D const fang = a.muzzle + QVector3D(side * .019F, -.016F, -.026F);
    nodes.push_back(make_part("wolf.fang",
                              Bone::Head,
                              role(WolfRole::Cream),
                              Render::Creature::Quadruped::ConeNode{
                                  fang, fang - QVector3D(0, .028F, 0), .007F, 5U}));
  }
  nodes.push_back(bead("wolf.tongue",
                       Bone::Jaw,
                       role(WolfRole::Nose),
                       (a.jaw_hinge + a.jaw_tip) * .5F + QVector3D(0, .012F, .010F),
                       {.018F, .008F, .055F}));
}

} // namespace

auto grow_wolf(SkinDetail detail) -> MeshNodes {
  const Anatomy& a = k_wolf_anatomy;
  bool const full = detail == SkinDetail::Full;

  SkinRecipe body{.name = "wolf.hide",
                  .flesh = trunk(),
                  .cell = full ? 0.0205F : 0.040F,
                  .coat = &shag,
                  .paint = &markings};
  add_legs(body.flesh);
  MeshNodes nodes = grow_skin(body);

  append(nodes,
         grow_skin({.name = "wolf.jaw",
                    .flesh = {{a.jaw_hinge,
                               a.jaw_tip,
                               .036F,
                               .019F,
                               Bone::Jaw,
                               role(WolfRole::Pale),
                               .02F,
                               {.85F, .8F, 1}}},
                    .cell = full ? 0.013F : 0.030F}));
  for (float const side : {-1.0F, 1.0F}) {
    bool const left = side < 0.0F;
    auto place = [&](const QVector3D& p) {
      return left ? mirrored(p) : p;
    };
    append(nodes,
           grow_leaf({.name = "wolf.ear",
                      .bone = left ? Bone::EarL : Bone::EarR,
                      .outer_role = role(WolfRole::Saddle),
                      .inner_role = role(WolfRole::Pale),
                      .base = place(a.ear_base - QVector3D(0, .018F, 0)),
                      .tip = place(a.ear_tip),
                      .opening = {side * .35F, 0, 1},
                      .half_width = .046F}));
  }
  if (full) {
    add_face(nodes);
  }
  return nodes;
}

} // namespace Render::Wildlife
