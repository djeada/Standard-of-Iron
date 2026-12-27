#include <cmath>

#include "anatomy.h"

namespace Render::GL::IronDragon {
namespace {

void ribcage(Joint& body, Joint& heart, bool full) {
  Sculpt armour, bone, shadow, trim, core, coals;
  // Leave the belly open: the point of light between the ribs is the
  // brazier suspended from the old breastplate, not a solid orange trunk.
  shadow.loft({{-.84F, .055F, .135F, .13F},
               {-.58F, .03F, .30F, .26F},
               {-.34F, .17F, .141F, .112F},
               {.18F, .18F, .148F, .127F},
               {.56F, .13F, .285F, .28F}});
  core.bead({0, -.055F, -.01F}, {.205F, .212F, .244F}, full ? 16 : 8, full ? 10 : 5);
  for (float s : {-1.F, 1.F}) {
    for (int i = 0; i < 6; ++i) {
      float const r = .46F - .022F * i;
      float const z = .245F - .133F * i;
      V const spine{s * .062F, r * .87F, z};
      V const elbow{s * r, -.025F, z - .074F};
      V const keel{s * .044F, -.42F + .021F * i, z + .012F};
      bone.curve(spine,
                 {s * r, r * .85F, z - .15F},
                 elbow,
                 .055F,
                 .032F,
                 full ? 5 : 2,
                 full ? 8 : 5);
      // Two broken floating ribs frame the opening around the furnace.
      bool const broken = i == (s < 0 ? 4 : 5);
      bone.curve(elbow,
                 {s * r * .88F, -r * .87F, z - .095F},
                 broken ? V{s * .24F, -.26F, z - .06F} : keel,
                 .034F,
                 broken ? .011F : .021F,
                 full ? 5 : 2,
                 full ? 8 : 5);
      if (full) {
        if (i == 0 || i == 5) {
          trim.taper(elbow, elbow + V{0, .052F, 0}, .039F, .045F);
        }
        if (i < 3) {
          float const band = .11F * (i - 1);
          coals.curve({s * .095F, -.246F, band},
                      {s * .30F, -.093F, band + .06F},
                      {s * .105F, .136F, band},
                      .028F,
                      .013F,
                      5,
                      5);
        }
      }
    }
    // The high shoulder and low sternum form a protective yoke.
    armour.bead(
        {s * .265F, .117F, .327F}, {.237F, .34F, .22F}, full ? 12 : 6, full ? 8 : 4);
    armour.curve({s * .262F, .055F, .524F},
                 {s * .43F, .44F, .355F},
                 {s * .56F, .56F, .03F},
                 .17F,
                 .006F,
                 full ? 6 : 2);
    trim.curve({s * .09F, -.36F, .365F},
               {s * .55F, -.125F, .55F},
               {s * .455F, .221F, .383F},
               .026F,
               .023F,
               full ? 9 : 3,
               6);
    armour.curve({s * .30F, .13F, .40F},
                 {s * .45F, -.34F, .3F},
                 {0, -.48F, .245F},
                 .14F,
                 .035F,
                 full ? 5 : 2);
    if (full) {
      for (int i = 0; i < 4; ++i) {
        float const a = .45F * i;
        trim.bead({s * (.24F + .18F * std::cos(a)), .22F - .38F * std::sin(a), .496F},
                  {.026F, .026F, .026F},
                  6,
                  4);
      }
      bone.curve({s * .15F, .185F, -.51F},
                 {s * .38F, .26F, -.74F},
                 {s * .36F, .20F, -.92F},
                 .09F,
                 .006F);
    }
  }
  armour.taper({0, -.374F, -.34F}, {0, -.37F, .29F}, .034F, .093F);
  trim.taper({0, -.38F, .23F}, {0, -.38F, .32F}, .10F, .10F);
  for (int i = 0; i < 8; i++) {
    float const z = .37F - i * .149F;
    float const h = .375F - .017F * i;
    armour.bead({0, h - .08F, z}, {.164F, .153F, .159F}, full ? 9 : 5, full ? 5 : 3);
    float const height = .41F - .031F * i;
    bone.curve({0, h, z},
               {0, h + height * .74F, z - .053F},
               {0, h + height, z - .286F},
               .073F,
               .003F,
               full ? 4 : 2,
               6);
  }
  shadow.attach(body, k_grave_leather_dark, k_material_leather);
  armour.attach(body, k_patina);
  trim.attach(body, k_bronze);
  bone.attach(body, k_ivory);
  core.attach(heart, k_cinder);
  coals.attach(heart, k_ember);
}

auto vertebra(std::size_t i, bool full) -> Joint {
  Joint joint;
  V const p = k_neck[i], q = k_neck[i + 1];
  V const centre = (p + q) * .5F;
  float const r = .245F - .026F * i;
  Sculpt scales, ivory, gilt;
  scales.taper(p, q, r * .69F, r * .56F, full ? 12 : 6);
  scales.bead(q, {r * .76F, r * .71F, r * .70F}, full ? 10 : 6, full ? 6 : 4);
  for (float s : {-1.F, 1.F}) {
    V const edge = centre + V{s * r, .01F, -.024F};
    ivory.curve(centre + V{0, r, 0},
                centre + V{s * r * 1.52F, r, -.12F},
                edge,
                .061F,
                .046F,
                full ? 5 : 2,
                6);
    ivory.curve(edge,
                centre + V{s * r, -r, .04F},
                centre + V{0, -r, .082F},
                .046F,
                .029F,
                full ? 4 : 2,
                6);
    ivory.curve(edge,
                edge + V{s * .147F, -.042F, -.077F},
                edge + V{s * .198F, -.128F, -.254F},
                .064F,
                .003F,
                full ? 4 : 2,
                6);
  }
  V const crest = centre + V{0, r, 0};
  ivory.curve(crest - V{0, .09F, 0},
              crest + V{0, .22F, -.05F},
              crest + V{0, .36F, -.33F},
              .097F,
              .004F,
              full ? 5 : 2,
              6);
  if (i == 0) {
    gilt.taper(p + (q - p) * .08F, p + (q - p) * .24F, .27F, .266F, full ? 16 : 8);
  }
  scales.attach(joint, k_patina);
  ivory.attach(joint, k_ivory);
  gilt.attach(joint, k_bronze);
  return joint;
}

auto talons(const Leg& leg, bool hind, bool full) -> LegSkin {
  LegSkin result;
  V const root = leg.socket, knee = leg.knee, ankle = leg.ankle;
  float const s = root.x() < 0 ? -1.F : 1.F;
  Sculpt thigh, shin, cuff, claws, knuckles;
  int const sides = full ? 8 : 5;
  thigh.taper(root, knee, hind ? .193F : .131F, .093F, sides);
  thigh.bead(root, {.163F, .166F, .185F}, full ? 10 : 6, full ? 6 : 3);
  thigh.bead(knee, {.116F, .129F, .131F}, full ? 10 : 6, full ? 6 : 3);
  thigh.taper(
      knee, knee + V{s * .071F, .063F, hind ? .171F : -.17F}, .078F, .003F, sides);
  thigh.attach(result.thigh, k_patina);
  shin.taper(knee, ankle, .079F, .056F, sides);
  if (full) {
    shin.taper(knee + V{s * .063F, 0, 0}, ankle + V{s * .052F, 0, 0}, .041F, .029F);
  }
  shin.attach(result.shank, k_ivory);
  V const d = knee - ankle;
  cuff.taper(ankle, ankle + d * .51F, .085F, .117F, sides);
  cuff.attach(result.shank, k_patina);
  if (full) {
    Sculpt rim;
    rim.taper(ankle + d * .445F, ankle + d * .52F, .118F, .121F);
    rim.taper(ankle, ankle + d * .075F, .089F, .094F);
    rim.attach(result.shank, k_bronze);
  }
  for (int i = -1; i <= 1; ++i) {
    V const pad = ankle + V{.089F * i, -.063F, .138F - .045F * std::abs(i)};
    knuckles.taper(ankle, pad, .066F, .047F, full ? 6 : 4);
    claws.curve(pad,
                pad + V{.034F * i, -.107F, .086F},
                pad + V{.039F * i, -.197F, -.041F},
                .047F,
                .003F,
                full ? 5 : 2,
                full ? 6 : 4);
    if (full) {
      knuckles.bead(pad, {.053F, .049F, .055F}, 7, 4);
    }
  }
  claws.curve(ankle,
              ankle + V{0, -.093F, -.20F},
              ankle + V{0, -.2F, -.083F},
              .051F,
              .004F,
              full ? 5 : 2,
              full ? 6 : 4);
  knuckles.attach(result.foot, k_bone_shadow);
  claws.attach(result.foot, k_ivory);
  return result;
}

auto tail_link(std::size_t i, bool full) -> Joint {
  Joint link;
  float const r = .186F - .019F * i;
  Sculpt iron, bone;
  // Interlocking vertebrae leave a sliver of dark iron between the flared ends.
  iron.taper({0, 0, .03F}, {0, 0, -k_link - .02F}, r * .66F, r * .55F, full ? 10 : 6);
  bone.taper({0, 0, .029F}, {0, 0, -.19F}, r + .018F, r * .53F, full ? 10 : 6);
  bone.curve({0, r * .64F, -.08F},
             {0, r * 1.93F, -.16F},
             {0, r * 2.03F, -.30F},
             r * .50F,
             .004F,
             full ? 4 : 2,
             6);
  for (float s : {-1.F, 1.F}) {
    if (i + 1 < k_tail_count) {
      bone.taper(
          {s * r * .57F, 0, -.056F}, {s * r * 1.85F, 0, -.273F}, .36F * r, .004F, 5);
    }
    if (i + 1 == k_tail_count) {
      V const spur{s * .22F, 0, -.21F};
      V const point{0, -.052F, -.78F};
      V const ridge{0, .09F, -.24F};
      iron.sheet({0, 0, -.325F}, spur, point);
      iron.sheet(ridge, spur, point);
      bone.curve(spur,
                 {s * .10F, .01F, -.31F},
                 point,
                 .041F,
                 .004F,
                 full ? 5 : 2,
                 full ? 8 : 5);
      bone.taper({0, 0, -.24F}, spur, .045F, .026F);
    }
  }
  iron.attach(link, k_patina);
  bone.attach(link, k_ivory);
  return link;
}
} // namespace

Skin::Skin(bool full)
    : head(skull(full))
    , mandible(jaw(full)) {
  ribcage(body, heart, full);
  for (std::size_t i = 0; i < neck.size(); ++i) {
    neck[i] = vertebra(i, full);
  }
  for (std::size_t i = 0; i < legs.size(); ++i) {
    legs[i] = talons(k_legs[i], i >= 2, full);
  }
  for (std::size_t i = 0; i < wings.size(); ++i) {
    wings[i] = wing_skin(k_wings[i], full);
  }
  for (std::size_t i = 0; i < tail.size(); ++i) {
    tail[i] = tail_link(i, full);
  }
}

auto skin(bool full) -> const Skin& {
  if (full) {
    static const Skin close(true);
    return close;
  }
  static const Skin distant(false);
  return distant;
}
} // namespace Render::GL::IronDragon
